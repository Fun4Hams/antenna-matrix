// SPDX-License-Identifier: GPL-3.0-or-later
// Simulated relay modules on the other end of the serial line.
#pragma once
#include <cstring>
#include <functional>
#include <vector>

#include "modbus.h"

struct Board : matrix::Line {
  std::vector<matrix::Module> modules = {{1, 32}};
  matrix::Relays relays;
  bool dead = false;        // Does not answer, does nothing.
  int garble = 0;           // So many answers arrive damaged.
  bool deafAnswer = false;  // Does what it is told, but the answer is lost.
  std::function<void()> changed = [] {};
  std::vector<uint8_t> out;

  void send(const uint8_t* d, size_t n) override {
    out.clear();
    uint16_t crc = matrix::crc16(d, n - 2);
    if (dead || d[n - 2] != (crc & 0xFF) || d[n - 1] != crc >> 8) return;
    int first = 0;
    for (const matrix::Module& m : modules) {
      if (m.address == d[0]) return answer(d, first, m.channels);
      first += m.channels;
    }
  }
  void answer(const uint8_t* d, int first, int channels) {
    if (d[5] != channels) return;
    if (d[1] == 0x0F) {
      for (int i = 0; i < channels; i++) relays[first + i] = d[7 + i / 8] >> i % 8 & 1;
      changed();
      out.assign(d, d + 6);
    } else if (d[1] == 0x01) {
      out = {d[0], 1, uint8_t((channels + 7) / 8)};
      out.resize(3 + out[2]);
      for (int i = 0; i < channels; i++) out[3 + i / 8] |= relays[first + i] << i % 8;
    }
    uint16_t crc = matrix::crc16(out.data(), out.size());
    out.push_back(crc & 0xFF);
    out.push_back(crc >> 8);
    if (garble > 0) garble--, out[2] ^= 1;
    if (deafAnswer) out.clear();
  }
  size_t receive(uint8_t* d, size_t n) override {
    n = n < out.size() ? n : out.size();
    if (n) memcpy(d, out.data(), n);
    return n;
  }
};
