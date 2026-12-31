// SPDX-License-Identifier: GPL-3.0-or-later
#include "mqtt.h"

#include <cctype>

#include "homeassistant.h"

namespace matrix {

void Mqtt::receive(const std::string& topic, const std::string& payload, bool retained, uint32_t now) {
  // A stored command would switch at every connect, when nobody expects it.
  if (retained) return;
  if (topic.size() != base_.size() + 5 || topic.compare(0, base_.size(), base_) || topic.substr(base_.size() + 1) != "/set")
    return;
  std::string port = topic.substr(base_.size(), 1);
  // Not a digit is no port and no antenna, see `request`.
  auto digit = [](const std::string& s) { return s.size() == 1 && isdigit((unsigned char)s[0]) ? s[0] - '0' : -1; };
  Result r = c_.request(digit(port), digit(payload), now);
  if (r == Result::Ok) return;
  out_.push_back({base_ + "error", "port " + port + ": " + text(r), false});
  // Who asked may already show the new antenna.
  said_.erase(base_ + port + "/state");
}

void Mqtt::say(const std::string& topic, const std::string& payload) {
  auto last = said_.find(topic);
  if (last != said_.end() && last->second == payload) return;
  // Also an empty one: it clears what the broker kept from before a restart.
  said_[topic] = payload;
  out_.push_back({topic, payload, true});
}

void Mqtt::inform(const std::vector<Item>& items, uint32_t now) {
  informed_ = true;
  at_ = now;
  for (const Item& i : items)
    if (i.key != "mqtt") say(base_ + "info/" + i.key, i.value);  // That one is `online`.
  if (!s_.homeAssistant && !atHome_) return;
  for (const auto& [topic, payload] : homeAssistant(c_, s_, base_.substr(0, base_.size() - 1), items))
    say(topic, s_.homeAssistant ? payload : "");  // Switched off: takes everything back.
  atHome_ = s_.homeAssistant;
}

std::vector<Message> Mqtt::changes() {
  auto flag = [](bool b) { return b ? "1" : "0"; };
  unsigned moving = 0;
  say(will(), "1");
  say(base_ + "relays", flag(c_.online()));
  for (int i = 1; i <= c_.ports(); i++) {
    std::string port = base_ + std::to_string(i);
    if (c_.known()) say(port + "/state", std::to_string(c_.antenna(i)));
    say(port + "/ptt", flag(c_.transmitting(i)));
    say(port + "/inhibit", flag(c_.inhibit(i)));
    moving |= c_.moving(i) << i;
  }
  bool news = moving != moving_;
  moving_ = moving;
  for (const Message& m : out_) news |= m.retain;
  if (json && news) say(base_ + "json", json());
  std::vector<Message> out;
  out.swap(out_);
  return out;
}

}  // namespace matrix
