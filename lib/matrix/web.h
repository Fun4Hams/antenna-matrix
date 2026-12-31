// SPDX-License-Identifier: GPL-3.0-or-later
// The web page and its small HTTP API: GET /status, POST /set, POST /settings.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "controller.h"
#include "info.h"
#include "settings.h"

namespace matrix {

class Web {
 public:
  Web(Controller& c, Settings& s, std::function<void(bool restart)> save) : c_(c), s_(s), save_(std::move(save)) {}
  // What to send back for what arrived so far. Empty: the request is not
  // complete yet. Close the connection after the answer.
  std::string answer(const std::string& received, uint32_t now);

  // Everything as JSON, also for MQTT.
  std::string status() const;

  // What went wrong with the Wi-Fi, and the names of those around.
  std::string network;
  std::vector<std::string> networks;
  // How the controller is doing.
  std::function<std::vector<Item>()> info;

 private:
  std::string settings() const;
  std::string change(const std::string& form);
  Controller& c_;
  Settings& s_;
  std::function<void(bool restart)> save_;
};

}  // namespace matrix
