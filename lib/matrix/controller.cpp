// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.h"

namespace matrix {

// A transmitter needs a moment to go quiet after PTT is released.
constexpr uint32_t TAIL_MS = 100;
// For the relays of the old path to open, on the board and in the switches.
constexpr uint32_t OPEN_MS = 60;
// How often the relays are read back.
constexpr uint32_t LOOK_MS = 1000;
constexpr int TRIES = 3;

const char* text(Result r) {
  switch (r) {
    case Result::Ok: return "ok";
    case Result::Invalid: return "no such port or antenna";
    case Result::InUse: return "antenna in use on another port";
    case Result::Transmitting: return "not switched while transmitting";
    case Result::Offline: return "the relay board does not answer";
  }
  return "";
}

void Controller::ptt(int port, bool on, uint32_t now) {
  Port& p = p_[port - 1];
  if (p.ptt && !on) {
    p.tail = true;
    p.released = now;
  }
  p.ptt = on;
  if (p.tail && now - p.released >= TAIL_MS) p.tail = false;
}

bool Controller::hot(int port, uint32_t now) const {
  const Port& p = p_[port - 1];
  return p.ptt || (p.tail && now - p.released < TAIL_MS);
}

bool Controller::anyHot(uint32_t now) const {
  for (int i = 1; i <= ports(); i++)
    if (hot(i, now)) return true;
  return false;
}

bool Controller::blocked(int port, uint32_t now) const {
  bool receiver = receivers_ >> (port - 1) & 1;
  return hot(port, now) || (receiver && anyHot(now));
}

Result Controller::request(int port, int antenna, uint32_t now) {
  if (port < 1 || port > ports() || antenna < 0 || antenna > antennas()) return Result::Invalid;
  if (!online_) return Result::Offline;
  Port& p = p_[port - 1];
  if (p.want == antenna) return Result::Ok;
  for (int i = 1; antenna && i <= ports(); i++)
    if (i != port && p_[i - 1].want == antenna) return Result::InUse;
  // Taking a receiver off is always right.
  if (antenna ? blocked(port, now) : hot(port, now)) return Result::Transmitting;
  p.want = antenna;
  p.step = Step::Open;
  return Result::Ok;
}

// Write and read back.
bool Controller::apply(const Relays& relays) {
  for (int i = 0; i < TRIES; i++) {
    Relays is;
    if (board_.write(relays) && board_.read(is) && is == relays) {
      relays_ = relays;
      return true;
    }
  }
  lost();
  return false;
}

// Positions stay as last known: "no antenna" could be wrong and dangerous.
void Controller::lost() {
  online_ = false;
  for (Port& p : p_) {
    p.want = p.at;
    p.step = Step::Idle;
  }
}

void Controller::look(uint32_t now) {
  looked_ = now;
  started_ = true;
  Relays is;
  if (!board_.read(is)) {
    if (++missed_ >= TRIES) lost();
    return;
  }
  missed_ = 0;
  if (online_ && is == relays_) return;
  // First contact, or the board was switched off, or somebody else set it.
  Relays clean;
  for (int i = 1; i <= ports(); i++) {
    Port& p = p_[i - 1];
    int a = layout_.antennaOf(is, i);
    if (a > 0) clean |= layout_.path(i, a);
    if (a < 0) {
      // Not a clean path, but maybe a connection: say so rather than "none".
      a = 0;
      for (int k = antennas(); k; k--)
        if (is[layout_.radioRelay(i, k) - 1]) a = k;
    }
    p.at = p.want = a;
    p.step = Step::Idle;
  }
  relays_ = is;
  known_ = online_ = true;
  if (clean != is) {
    if (anyHot(now)) {
      online_ = false;  // Until it can be cleaned up.
      return;
    }
    if (!apply(clean)) return;
    for (int i = 1; i <= ports(); i++) p_[i - 1].at = p_[i - 1].want = layout_.antennaOf(clean, i);
  }
}

void Controller::advance(int port, uint32_t now) {
  Port& p = p_[port - 1];
  if (p.step == Step::Open) {
    // PTT may have come after the request.
    if (hot(port, now)) return;
    if (!apply(relays_ & ~layout_.allOf(port))) return;
    p.at = 0;
    p.since = now;
    p.step = Step::Close;
  } else if (p.step == Step::Close && now - p.since >= OPEN_MS) {
    if (p.want) {
      if (blocked(port, now)) return;
      for (int i = 1; i <= ports(); i++)
        if (i != port && p_[i - 1].at == p.want) return;
      int antenna = p.want;
      if (!apply(relays_ | layout_.path(port, antenna))) {
        // It may be connected all the same.
        p.at = p.want = antenna;
        return;
      }
    }
    p.at = p.want;
    p.step = Step::Idle;
  }
}

void Controller::tick(uint32_t now) {
  for (int i = 1; online_ && i <= ports(); i++) advance(i, now);
  if (!started_ || now - looked_ >= LOOK_MS) look(now);
}

}  // namespace matrix
