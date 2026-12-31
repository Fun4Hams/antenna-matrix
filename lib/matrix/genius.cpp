// SPDX-License-Identifier: GPL-3.0-or-later
#include "genius.h"

#include <cstdlib>
#include <sstream>
#include <vector>

namespace matrix {

constexpr size_t LONGEST = 200;

static std::vector<std::string> words(const std::string& s) {
  std::istringstream in(s);
  std::vector<std::string> out;
  for (std::string w; in >> w;) out.push_back(w);
  return out;
}

// A number of one or two digits, else -1.
static int number(const std::string& s) {
  if (s.empty() || s.size() > 2 || s.find_first_not_of("0123456789") != std::string::npos) return -1;
  return atoi(s.c_str());
}

static const char* code(Result r) {
  switch (r) {
    case Result::Ok: return "0";
    case Result::Invalid: return "10";
    case Result::InUse: return "40";
    case Result::Transmitting: return "41";
    case Result::Offline: return "42";
  }
  return "10";
}

std::string Genius::port(int port) const {
  std::string a = std::to_string(c_.antenna(port));
  return "port " + std::to_string(port) + " auto=0 source=MANUAL band=0 rxant=" + a + " txant=" + a +
         " tx=" + (c_.transmitting(port) ? "1" : "0") + " inhibit=" + (c_.inhibit(port) ? "1" : "0");
}

std::string Genius::changes() {
  std::string out;
  for (int i = 1; i <= c_.ports(); i++) {
    if (!subscribed_[i - 1]) continue;
    std::string now = port(i);
    if (now == last_[i - 1]) continue;
    last_[i - 1] = now;
    out += "S0|" + now + "\n";
  }
  return out;
}

std::string Genius::receive(const char* data, size_t n, uint32_t now) {
  std::string out;
  for (; n; n--, data++) {
    if (*data != '\r' && *data != '\n') {
      // A line that is too long is cut, and then refused.
      if (buffer_.size() < LONGEST) buffer_ += *data;
      continue;
    }
    if (!buffer_.empty()) out += answer(buffer_, now);
    buffer_.clear();
  }
  return out;
}

std::string Genius::answer(const std::string& line, uint32_t now) {
  size_t bar = line.find('|');
  if (line[0] != 'C' || bar == std::string::npos || bar < 2 || bar > 11 ||
      line.substr(1, bar - 1).find_first_not_of("0123456789") != std::string::npos)
    return "";
  std::string r = "R" + line.substr(1, bar - 1) + "|";
  std::vector<std::string> w = words(line.substr(bar + 1));
  auto refuse = [&](Result why) { return r + code(why) + "|" + text(why) + "\n"; };
  auto is = [&](size_t i, const char* s) { return i < w.size() && w[i] == s; };

  if (is(0, "ping") || (is(0, "band") && is(1, "list"))) return r + "0|\n";  // There are no bands.
  if (is(0, "antenna") && is(1, "list")) {
    std::string out;
    for (int i = 0; i < c_.antennas(); i++) {
      std::string name = s_.antenna[i];
      for (char& c : name)
        if (c == ' ') c = '_';
      out += r + "0|antenna " + std::to_string(i + 1) + " name=" + name + " tx=FFFF rx=FFFF inband=0000\n";
    }
    return out + r + "0|\n";
  }
  if ((is(0, "sub") || is(0, "unsub")) && is(1, "port") && w.size() == 3) {
    int p = number(w[2]);
    if (w[2] != "all" && (p < 1 || p > c_.ports())) return refuse(Result::Invalid);
    for (int i = 1; i <= c_.ports(); i++) {
      if (w[2] != "all" && i != p) continue;
      subscribed_[i - 1] = w[0] == "sub";
      last_[i - 1].clear();
    }
    return r + "0|\n";
  }
  if (is(0, "port") && w.size() >= 3) {
    int p = number(w[2]);
    if (p < 1 || p > c_.ports()) return refuse(Result::Invalid);
    if (w[1] == "get" && w.size() == 3) return r + "0|" + port(p) + "\n";
    if (w[1] == "set" && w.size() > 3) {
      int antenna = -1;
      for (size_t i = 3; i < w.size(); i++) {
        size_t eq = w[i].find('=');
        if (eq == std::string::npos) return refuse(Result::Invalid);
        std::string key = w[i].substr(0, eq), value = w[i].substr(eq + 1);
        if (key == "rxant" || key == "txant") {
          int a = number(value);
          // One path for both directions.
          if (a < 0 || (antenna >= 0 && a != antenna))
            return r + "10|receive and transmit antenna have to be the same\n";
          antenna = a;
        } else if (!(key == "source" && value == "MANUAL") && !((key == "auto" || key == "band") && value == "0")) {
          return r + "10|this switch has no bands, only rxant and txant\n";
        }
      }
      if (antenna < 0) return r + "0|\n";
      Result res = c_.request(p, antenna, now);
      return res == Result::Ok ? r + "0|\n" : refuse(res);
    }
  }
  return r + "31|unknown command\n";
}

}  // namespace matrix
