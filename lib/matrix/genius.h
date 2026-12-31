// SPDX-License-Identifier: GPL-3.0-or-later
// The network protocol of the 4O3A Antenna Genius, as far as it fits this
// switch, but with as many radio ports as there are.
// https://github.com/4o3a/genius-api-docs/wiki/Antenna-Genius-API
//
// Commands `C<seq>|<command>\r`, answers `R<seq>|<hex code>|<message>\n`,
// status `S0|<message>\n`.
#pragma once
#include <string>

#include "controller.h"
#include "settings.h"

namespace matrix {

constexpr int GENIUS_PORT = 9007;

// One connection.
class Genius {
 public:
  Genius(Controller& c, const Settings& s) : c_(c), s_(s) {}
  static std::string hello() { return "V1.0.0 AG\n"; }
  // Takes what arrived, returns the answers.
  std::string receive(const char* data, size_t n, uint32_t now);
  // Status messages for what changed since the last call.
  std::string changes();

 private:
  std::string answer(const std::string& line, uint32_t now);
  std::string port(int port) const;
  Controller& c_;
  const Settings& s_;
  std::string buffer_;
  bool subscribed_[MOST_PORTS] = {};
  std::string last_[MOST_PORTS];
};

}  // namespace matrix
