// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"

#include <cstdio>
#include <cstdlib>

#include "json.h"
#include "page.h"

namespace matrix {

constexpr size_t LARGEST = 8192;  // Behind a proxy, cookies of its other pages come along.

static std::string reply(const char* status, const std::string& body, const char* type = "text/plain",
                         const char* more = "") {
  return std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "; charset=utf-8\r\nContent-Length: " +
         std::to_string(body.size()) + "\r\nCache-Control: no-store\r\nConnection: close\r\n" + more + "\r\n" + body;
}

static std::string decoded(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%' && i + 2 < s.size()) {
      out += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += s[i] == '+' ? ' ' : s[i];
    }
  }
  return out;
}

// A field of a form. False: not in it.
static bool field(const std::string& form, const std::string& name, std::string& value) {
  for (size_t at = 0; at < form.size();) {
    size_t end = form.find('&', at);
    if (end == std::string::npos) end = form.size();
    std::string one = form.substr(at, end - at);
    size_t eq = one.find('=');
    if (eq != std::string::npos && one.substr(0, eq) == name) {
      value = decoded(one.substr(eq + 1));
      return true;
    }
    at = end + 1;
  }
  return false;
}

// A header, name in lower case.
static std::string header(const std::string& head, const std::string& name) {
  for (size_t at = head.find("\r\n"); at != std::string::npos; at = head.find("\r\n", at)) {
    at += 2;
    size_t i = 0;
    while (i < name.size() && at + i < head.size() && tolower((unsigned char)head[at + i]) == name[i]) i++;
    if (i < name.size() || head[at + i] != ':') continue;
    size_t from = head.find_first_not_of(' ', at + i + 1), to = head.find("\r\n", at);
    return from < to ? head.substr(from, to - from) : "";
  }
  return "";
}

// The request comes from the page of another web site. Behind a proxy, `Host` may
// be the name inside. No web site can set the other two headers by itself.
static bool foreign(const std::string& head) {
  std::string origin = header(head, "origin");
  if (origin.empty() || header(head, "sec-fetch-site") == "same-origin") return false;
  size_t name = origin.find("://");
  if (name == std::string::npos) return true;
  origin = origin.substr(name + 3);
  return origin != header(head, "host") && origin != header(head, "x-forwarded-host");
}

static std::string base64(const std::string& s) {
  static const char* abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < s.size(); i += 3) {
    uint32_t v = 0;
    for (size_t k = 0; k < 3; k++) v = v << 8 | (i + k < s.size() ? (unsigned char)s[i + k] : 0);
    for (size_t k = 0; k < 4; k++) out += i + k <= s.size() ? abc[v >> (18 - 6 * k) & 63] : '=';
  }
  return out;
}

std::string Web::status() const {
  std::string s = std::string("{\"online\":") + (c_.online() ? "true" : "false") + ",\"ports\":{";
  // ShackHub reads null as "no antenna", so unknown positions are left out.
  for (int i = 1; c_.known() && i <= c_.ports(); i++)
    s += (i > 1 ? ",\"" : "\"") + std::to_string(i) + "\":" + std::to_string(c_.antenna(i));
  auto list = [&](const char* name, int count, auto one) {
    s += std::string(",\"") + name + "\":[";
    for (int i = 1; i <= count; i++) s += (i > 1 ? "," : "") + one(i);
    s += "]";
  };
  auto flag = [](bool b) { return std::string(b ? "true" : "false"); };
  s += "}";
  list("ptt", c_.ports(), [&](int i) { return flag(c_.transmitting(i)); });
  list("moving", c_.ports(), [&](int i) { return flag(c_.moving(i)); });
  list("radios", c_.ports(), [&](int i) { return quoted(s_.radio[i - 1]); });
  list("antennas", c_.antennas(), [&](int i) { return quoted(s_.antenna[i - 1]); });
  s += ",\"info\":{";
  if (info) {
    bool first = true;
    for (const Item& i : info()) {
      s += (first ? "" : ",") + quoted(i.key) + ":" + (i.number ? i.value : quoted(i.value));
      first = false;
    }
  }
  return s + "}}";
}

std::string Web::settings() const {
  const Wiring& w = s_.wiring;
  std::string around;
  for (const std::string& n : networks) around += (around.empty() ? "" : ",") + quoted(n);
  return "{\"network\":" + quoted(network) + ",\"networks\":[" + around + "],\"mqtt\":" + quoted(s_.mqtt) + ",\"mqtt_user\":" + quoted(s_.mqttUser) +
         ",\"mqtt_topic\":" + quoted(s_.mqttTopic) + ",\"port_count\":" + std::to_string(w.ports) + ",\"antenna_count\":" + std::to_string(w.antennas) +
         ",\"modules\":" + quoted(w.modules) + ",\"first\":" + quoted(w.first) +
         ",\"receivers\":" + std::to_string(s_.receivers) + ",\"ptt_open\":" + std::to_string(s_.pttOpen) +
         ",\"inhibit_low\":" + (s_.inhibitLow ? "1" : "0") +
         ",\"home_assistant\":" + (s_.homeAssistant ? "1" : "0") +
         ",\"ssid\":" + quoted(s_.ssid) + ",\"password_set\":" + (s_.password.empty() ? "false" : "true") + "}";
}

std::string Web::change(const std::string& form) {
  std::string v;
  Wiring w = s_.wiring;
  if (field(form, "port_count", v)) w.ports = atoi(v.c_str());
  if (field(form, "antenna_count", v)) w.antennas = atoi(v.c_str());
  if (field(form, "modules", v)) w.modules = v;
  if (field(form, "first", v)) w.first = v;
  Layout layout(1, 1);
  std::vector<Module> modules;
  std::string wrong = understand(w, layout, modules);
  if (!wrong.empty()) return reply("400 Bad Request", wrong);
  std::string broker = s_.mqtt, topic = s_.mqttTopic;
  if (field(form, "mqtt", v)) broker = v;
  if (field(form, "mqtt_topic", v)) topic = v;
  if (!broker.empty() && (broker.compare(0, 7, "mqtt://") || broker.size() < 8 || broker.size() > 100))
    return reply("400 Bad Request", "MQTT broker: an address such as mqtt://192.168.1.10:1883");
  if (topic.empty() || topic.size() > 60 || topic.back() == '/' || topic.find_first_of("+#") != std::string::npos)
    return reply("400 Bad Request", "MQTT topic: a name such as shack/antenna, without + and # and no / at the end");
  std::string ssid = s_.ssid, wifiPassword = s_.wifiPassword;
  if (field(form, "ssid", v)) ssid = v;
  if (field(form, "wifi_password", v) && !v.empty()) wifiPassword = v;
  wrong = wrongWifi(ssid, wifiPassword);
  if (!wrong.empty()) return reply("400 Bad Request", wrong);
  s_.mqtt = broker;
  s_.mqttTopic = topic;
  if (field(form, "mqtt_user", v) && v.size() <= 63) s_.mqttUser = v;
  if (field(form, "mqtt_password", v) && !v.empty() && v.size() <= 63) s_.mqttPassword = v;
  s_.wiring = w;
  if (field(form, "home_assistant", v)) s_.homeAssistant = v == "1";
  auto name = [&](const std::string& key, std::string& to) {
    if (field(form, key, v) && !v.empty() && v.size() <= 24) to = v;
  };
  for (int i = 0; i < c_.ports(); i++) name("radio" + std::to_string(i + 1), s_.radio[i]);
  for (int i = 0; i < c_.antennas(); i++) name("antenna" + std::to_string(i + 1), s_.antenna[i]);
  if (field(form, "receivers", v)) s_.receivers = atoi(v.c_str()) & 0xFF;
  if (field(form, "inhibit_low", v)) s_.inhibitLow = v == "1";
  if (field(form, "ptt_open", v)) s_.pttOpen = atoi(v.c_str()) & 0xFF;
  // Passwords are never shown, an empty field leaves them as they are.
  s_.ssid = ssid;
  s_.wifiPassword = wifiPassword;
  if (field(form, "password", v) && !v.empty() && v.size() <= 63) s_.password = v;
  c_.receivers(s_.receivers);
  save_(field(form, "restart", v) && v == "1");
  return reply("200 OK", "saved");
}

std::string Web::answer(const std::string& got, uint32_t now) {
  size_t end = got.find("\r\n\r\n");
  if (got.size() > LARGEST) return reply("413 Content Too Large", "too large");
  if (end == std::string::npos) return "";
  std::string head = got.substr(0, end + 2), body = got.substr(end + 4);
  size_t length = strtoul(header(head, "content-length").c_str(), nullptr, 10);
  if (length > LARGEST) return reply("413 Content Too Large", "too large");
  if (body.size() < length) return "";
  body.resize(length);

  size_t a = head.find(' '), b = head.find(' ', a + 1);
  if (b == std::string::npos) return reply("400 Bad Request", "bad request");
  std::string method = head.substr(0, a), path = head.substr(a + 1, b - a - 1);
  if (!s_.password.empty() && header(head, "authorization") != "Basic " + base64("admin:" + s_.password))
    return reply("401 Unauthorized", "password needed", "text/plain",
                 "WWW-Authenticate: Basic realm=\"Antenna matrix\"\r\n");

  if (method == "GET") {
    if (path == "/") return reply("200 OK", PAGE, "text/html");
    if (path == "/status") return reply("200 OK", status(), "application/json");
    if (path == "/settings") return reply("200 OK", settings(), "application/json");
    return reply("404 Not Found", "not found");
  }
  if (method != "POST") return reply("405 Method Not Allowed", "not allowed");
  // Another web site, open in the same browser, must not switch antennas.
  if (foreign(head)) return reply("403 Forbidden", "other origin, behind a proxy see the guide");
  if (path == "/settings") return change(body);
  if (path == "/set") {
    std::string port, antenna;
    if (!field(body, "port", port) || !field(body, "antenna", antenna) || port.size() != 1 || antenna.size() != 1)
      return reply("400 Bad Request", "port and antenna needed");
    Result r = c_.request(port[0] - '0', antenna[0] - '0', now);
    const char* status = r == Result::Ok        ? "202 Accepted"
                         : r == Result::Invalid ? "400 Bad Request"
                         : r == Result::Offline ? "503 Service Unavailable"
                                                : "409 Conflict";
    return reply(status, text(r));
  }
  return reply("404 Not Found", "not found");
}

}  // namespace matrix
