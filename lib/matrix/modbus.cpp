// SPDX-License-Identifier: GPL-3.0-or-later
#include "modbus.h"

#include <cstring>

namespace matrix {

uint16_t crc16(const uint8_t* data, size_t n) {
  uint16_t crc = 0xFFFF;
  while (n--) {
    crc ^= *data++;
    for (int i = 0; i < 8; i++) crc = crc & 1 ? crc >> 1 ^ 0xA001 : crc >> 1;
  }
  return crc;
}

// `frame` has room for the CRC behind its n bytes.
bool ModbusRelays::ask(uint8_t* frame, size_t n, uint8_t* answer, size_t expected) {
  uint16_t crc = crc16(frame, n);
  frame[n] = crc & 0xFF;
  frame[n + 1] = crc >> 8;
  line_.send(frame, n + 2);
  size_t got = line_.receive(answer, expected);
  bool ok = got == expected;
  if (ok) crc = crc16(answer, expected - 2);
  ok = ok && answer[0] == frame[0] && answer[1] == frame[1] && answer[expected - 2] == (crc & 0xFF) &&
         answer[expected - 1] == crc >> 8;
  traffic_.asked++;
  traffic_.error.clear();
  if (ok) return true;
  traffic_.failed++;
  traffic_.error = "module " + std::to_string(frame[0]) + (got ? ": wrong answer" : ": no answer");
  return false;
}

// All relays of a module in one command.
bool ModbusRelays::write(const Relays& relays) {
  int first = 0;
  for (const Module& m : modules_) {
    uint8_t bytes = (m.channels + 7) / 8;
    uint8_t frame[7 + 8 + 2] = {uint8_t(m.address), 0x0F, 0, 0, 0, uint8_t(m.channels), bytes};
    for (int i = 0; i < m.channels && first + i < MOST_RELAYS; i++)
      if (relays[first + i]) frame[7 + i / 8] |= 1 << i % 8;
    uint8_t answer[8];
    if (!ask(frame, 7 + bytes, answer, 8) || memcmp(answer, frame, 6) != 0) return false;
    first += m.channels;
  }
  return true;
}

bool ModbusRelays::read(Relays& relays) {
  Relays got;
  int first = 0;
  for (const Module& m : modules_) {
    uint8_t bytes = (m.channels + 7) / 8;
    uint8_t frame[8] = {uint8_t(m.address), 0x01, 0, 0, 0, uint8_t(m.channels)};
    uint8_t answer[3 + 8 + 2];
    if (!ask(frame, 6, answer, 5 + bytes) || answer[2] != bytes) return false;
    for (int i = 0; i < m.channels && first + i < MOST_RELAYS; i++) got[first + i] = answer[3 + i / 8] >> i % 8 & 1;
    first += m.channels;
  }
  relays = got;
  return true;
}

}  // namespace matrix
