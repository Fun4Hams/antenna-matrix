// SPDX-License-Identifier: GPL-3.0-or-later
// How the controller itself is doing, for the web page, MQTT and the serial
// port: they all show the same list.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "modbus.h"

namespace matrix {

struct Item {
  std::string key, value;
  bool number;
};

struct Info {
  std::string network;   // "connected", "joining", "setup"
  std::string ssid;      // Empty with Ethernet.
  int signal = 0;        // dBm, 0: none
  int channel = 0;
  std::string ip, mac;
  std::string mqtt;      // "off", "connected", or what is wrong
  int programs = 0;      // Connected over the Antenna Genius protocol.
  uint32_t uptime = 0;   // Seconds
  uint32_t memory = 0;   // Free bytes
  std::string start;     // Why it started the last time.
  std::string built;

  std::vector<Item> items(const Traffic& t) const {
    std::vector<Item> out;
    auto text = [&](const char* key, const std::string& v) { out.push_back({key, v, false}); };
    auto number = [&](const char* key, long long v) { out.push_back({key, std::to_string(v), true}); };
    text("network", network);
    if (!ssid.empty()) text("wifi_name", ssid);
    if (signal) number("wifi_signal", signal), number("wifi_channel", channel);
    text("ip", ip);
    text("mac", mac);
    text("mqtt", mqtt);
    number("modbus_requests", t.asked);
    number("modbus_failed", t.failed);
    text("modbus_error", t.error);
    number("programs", programs);
    number("uptime", uptime);
    number("free_memory", memory);
    text("last_start", start);
    text("built", built);
    return out;
  }
};

}  // namespace matrix
