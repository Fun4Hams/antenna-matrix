// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "modbus.h"
#include "relays.h"

namespace matrix {

// How many radios and antennas, and on which relays.
struct Wiring {
  int ports = 4;
  int antennas = 4;
  // The relay modules, `<address>:<relays>`, separated by commas.
  std::string modules = "1:32";
  // The first relay of each switch, antennas first, then radios. Empty: one
  // after the other.
  std::string first;
};

// Reads a wiring. The text says what is wrong with it, empty: nothing.
std::string understand(const Wiring& w, Layout& layout, std::vector<Module>& modules);

// What is wrong with a name and a password of a Wi-Fi, empty: nothing.
std::string wrongWifi(const std::string& ssid, const std::string& password);

struct Settings {
  // Used from the next start on.
  Wiring wiring;
  std::string radio[MOST_PORTS], antenna[MOST_ANTENNAS];
  // Bit 0 is port 1.
  uint8_t receivers = 0;  // Ports without a transmitter of their own.
  uint8_t pttOpen = 0;    // PTT inputs that are active without current.
  bool inhibitLow = false;  // The TX inhibit outputs are low when active.
  std::string ssid, wifiPassword;
  std::string password;  // Of the web page, user "admin". Empty: none.
  std::string mqtt;      // mqtt://host:1883, empty: none.
  std::string mqttUser, mqttPassword;
  std::string mqttTopic = "antenna-matrix";
  bool homeAssistant = false;  // Tell it over MQTT what there is.

  Settings() {
    for (int i = 0; i < MOST_PORTS; i++) radio[i] = "Radio " + std::to_string(i + 1);
    for (int i = 0; i < MOST_ANTENNAS; i++) antenna[i] = "Antenna " + std::to_string(i + 1);
  }
};

}  // namespace matrix
