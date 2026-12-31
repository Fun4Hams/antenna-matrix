// SPDX-License-Identifier: GPL-3.0-or-later
// The network protocol of the 4O3A Antenna Genius, as far as it fits this
// switch, but with as many radio ports as there are.
// https://github.com/4o3a/genius-api-docs/wiki/Antenna-Genius-API
//
// Commands `C<seq>|<command>\r`, answers `R<seq>|<hex code>|<message>\n`,
// status `S0|<message>\n`. An announcement by UDP lets programs find the switch.
#pragma once
#include <string>

#include "controller.h"
#include "settings.h"

namespace matrix {

constexpr const char* GENIUS_VERSION = "1.0.0";
constexpr int GENIUS_PORT = 9007;

// To send to everyone in the network every second, port 9007.
std::string announcement(const Controller& c, const std::string& ip, const std::string& mac, uint32_t uptime);

// One connection.
class Genius {
 public:
  Genius(Controller& c, const Settings& s, std::string mac) : c_(c), s_(s), mac_(std::move(mac)) {}
  static std::string hello() { return std::string("V") + GENIUS_VERSION + " AG\n"; }
  // Takes what arrived, returns the answers.
  std::string receive(const char* data, size_t n, uint32_t now);
  // Status messages for what changed since the last call.
  std::string changes();
  // It asked to be watched, and is silent for five seconds: close it.
  bool gone(uint32_t now) const { return watched_ && now - heard_ > 5000; }

 private:
  std::string answer(const std::string& line, uint32_t now);
  std::string port(int port) const;
  std::string names() const;
  Controller& c_;
  const Settings& s_;
  std::string mac_, buffer_, names_;
  bool antennas_ = false, watched_ = false;
  uint32_t heard_ = 0;
  bool subscribed_[MOST_PORTS] = {};
  std::string last_[MOST_PORTS];
};

}  // namespace matrix
