// SPDX-License-Identifier: GPL-3.0-or-later
// Relay modules on Modbus RTU. Another kind of module needs another
// RelayBoard, nothing else has to know.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "relays.h"

namespace matrix {

// The serial line.
struct Line {
  virtual ~Line() = default;
  // Sends a frame. Drops what was received before.
  virtual void send(const uint8_t* data, size_t n) = 0;
  // Reads up to n bytes, returns how many arrived in time.
  virtual size_t receive(uint8_t* data, size_t n) = 0;
};

// What the controller needs of the relays.
struct RelayBoard {
  virtual ~RelayBoard() = default;
  virtual bool write(const Relays& relays) = 0;
  virtual bool read(Relays& relays) = 0;
};

uint16_t crc16(const uint8_t* data, size_t n);

// How the connection to the modules is doing since the start.
struct Traffic {
  uint32_t asked = 0, failed = 0;
  std::string error;  // Of the last request, empty: it was answered.
};

struct Module {
  int address;   // On the bus, 1 to 247.
  int channels;  // 1 to 64
};

// Modules whose relays are the coils from 0, as with those of Waveshare:
// https://www.waveshare.com/wiki/Modbus_RTU_Relay_32CH
// The relays of the second module follow those of the first one, and so on.
class ModbusRelays : public RelayBoard {
 public:
  ModbusRelays(Line& line, std::vector<Module> modules) : line_(line), modules_(std::move(modules)) {}
  bool write(const Relays& relays) override;
  bool read(Relays& relays) override;
  const Traffic& traffic() const { return traffic_; }

 private:
  bool ask(uint8_t* frame, size_t n, uint8_t* answer, size_t expected);
  Line& line_;
  std::vector<Module> modules_;
  Traffic traffic_;
};

}  // namespace matrix
