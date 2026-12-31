// SPDX-License-Identifier: GPL-3.0-or-later
// When to try the Wi-Fi again, and when to open the setup network, so that a
// wrong name or password locks nobody out.
#pragma once
#include <cstdint>

namespace matrix {

class Join {
 public:
  enum class Do { Nothing, Try, OpenSetup, CloseSetup };

  // Call it all the time after the first try. `guests`: somebody is in the
  // setup network.
  Do tick(bool connected, bool guests, uint32_t now) {
    if (!started_) {
      started_ = true;
      begun_ = tried_ = now;
    }
    if (connected) {
      tried_ = now;
      ever_ = true;
      if (!open_) return Do::Nothing;
      open_ = false;
      return Do::CloseSetup;
    }
    // Only if it never worked since the start: a router that restarts is no
    // reason to open a network.
    if (!open_ && !ever_ && now - begun_ >= SETUP_MS) {
      open_ = true;
      tried_ = now;
      return Do::OpenSetup;
    }
    // A try changes the channel, which throws guests out.
    if (now - tried_ < (guests ? GUESTS_MS : AGAIN_MS)) return Do::Nothing;
    tried_ = now;
    return Do::Try;
  }

  static constexpr uint32_t SETUP_MS = 40000, AGAIN_MS = 15000, GUESTS_MS = 300000;

 private:
  bool started_ = false, ever_ = false, open_ = false;
  uint32_t begun_ = 0, tried_ = 0;
};

}  // namespace matrix
