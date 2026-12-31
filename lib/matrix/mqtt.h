// SPDX-License-Identifier: GPL-3.0-or-later
// What the controller says and understands over MQTT. The connection itself is
// made elsewhere. Below the topic of the settings:
//   <port>/set       takes the number of an antenna, 0 = none
//   <port>/state     where the port is, from the relay board (retained)
//   <port>/ptt       1 while that radio transmits (retained)
//   <port>/inhibit   1 while it must not transmit (retained)
//   relays           1 while the relay board answers (retained)
//   online           1, and 0 when the controller is gone (retained, last will)
//   json             all of it in one message, see Web::status (retained)
//   info/<name>      how the controller is doing, see info.h (retained)
//   error            why something was not switched
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "controller.h"
#include "info.h"
#include "settings.h"

namespace matrix {

struct Message {
  std::string topic, payload;
  bool retain;
};

class Mqtt {
 public:
  Mqtt(Controller& c, const Settings& s) : c_(c), s_(s), base_(s.mqttTopic + "/") {}
  // Makes the JSON. Asked only when something changed.
  std::function<std::string()> json;
  // What to subscribe to, and the topic of the last will (payload "0").
  std::string commands() const { return base_ + "+/set"; }
  std::string will() const { return base_ + "online"; }
  // After every connect: everything is said again.
  void connected() {
    said_.clear();
    informed_ = false;
  }
  void receive(const std::string& topic, const std::string& payload, bool retained, uint32_t now);
  // Time for the next `inform`: every 30 seconds, and after a connect.
  bool due(uint32_t now) const { return !informed_ || now - at_ >= 30000; }
  // At the next chance, because the settings changed.
  void refresh() { informed_ = false; }
  void inform(const std::vector<Item>& items, uint32_t now);
  // What there is to send since the last call.
  std::vector<Message> changes();

 private:
  void say(const std::string& topic, const std::string& payload);
  Controller& c_;
  const Settings& s_;
  std::string base_;
  std::map<std::string, std::string> said_;
  std::vector<Message> out_;
  bool informed_ = false, atHome_ = false;
  uint32_t at_ = 0;
  unsigned moving_ = 0;
};

}  // namespace matrix
