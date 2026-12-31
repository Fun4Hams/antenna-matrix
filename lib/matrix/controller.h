// SPDX-License-Identifier: GPL-3.0-or-later
// Switches the paths. The rules:
//  - An antenna goes to one radio at a time.
//  - Nothing is switched while the radio of that port transmits. A receiver
//    gets no antenna while any radio transmits.
//  - The old path opens before the new one closes.
//  - What is reported comes from the relay board, not from what was asked.
//  - Nothing is switched at the start: the board keeps its relays when the
//    ESP32 restarts, and a radio may be transmitting.
#pragma once
#include <cstdint>

#include "modbus.h"
#include "relays.h"

namespace matrix {

enum class Result { Ok, Invalid, InUse, Transmitting, Offline };
const char* text(Result r);

class Controller {
 public:
  Controller(RelayBoard& board, const Layout& layout) : board_(board), layout_(layout) {}

  int ports() const { return layout_.ports; }
  int antennas() const { return layout_.antennas; }
  // Ports with a receiver that a transmitter would destroy: bit 0 is port 1.
  void receivers(uint8_t mask) { receivers_ = mask; }
  // The PTT line of a port. Call it before `tick`.
  void ptt(int port, bool on, uint32_t now);
  // Asks for an antenna. `tick` does the switching.
  Result request(int port, int antenna, uint32_t now);
  // Call it all the time. Milliseconds, may wrap.
  void tick(uint32_t now);

  // The relay board has answered at least once, positions are known.
  bool known() const { return known_; }
  // It answers now.
  bool online() const { return online_; }
  int antenna(int port) const { return p_[port - 1].at; }
  bool moving(int port) const { return p_[port - 1].step != Step::Idle; }
  bool transmitting(int port) const { return p_[port - 1].ptt; }
  // This radio must not transmit now: it has no antenna.
  bool inhibit(int port) const { return !online_ || moving(port) || !antenna(port); }

 private:
  enum class Step { Idle, Open, Close };
  struct Port {
    int at = 0;
    int want = 0;
    Step step = Step::Idle;
    uint32_t since = 0;
    bool ptt = false;
    // PTT was released just now, there may still be power.
    bool tail = false;
    uint32_t released = 0;
  };

  bool hot(int port, uint32_t now) const;
  bool anyHot(uint32_t now) const;
  bool blocked(int port, uint32_t now) const;
  bool apply(const Relays& relays);
  void look(uint32_t now);
  void advance(int port, uint32_t now);
  void lost();

  RelayBoard& board_;
  const Layout layout_;
  Port p_[MOST_PORTS];
  Relays relays_;
  uint32_t looked_ = 0;
  uint8_t receivers_ = 0;
  int missed_ = 0;
  bool started_ = false;
  bool known_ = false;
  bool online_ = false;
};

}  // namespace matrix
