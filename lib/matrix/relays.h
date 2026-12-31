// SPDX-License-Identifier: GPL-3.0-or-later
// Which relays make which path. Ports (radios), antennas and relays count
// from 1, antenna 0 is "none".
//
// Every antenna has a switch with one input per radio, every radio has a
// switch with one input per antenna. The inputs of a switch are on relays that
// follow each other.
#pragma once
#include <bitset>
#include <cstdint>
#include <string>

namespace matrix {

constexpr int MOST_PORTS = 8;
constexpr int MOST_ANTENNAS = 8;
constexpr int MOST_RELAYS = 2 * MOST_PORTS * MOST_ANTENNAS;

// Relay n is bit n-1.
using Relays = std::bitset<MOST_RELAYS>;

struct Layout {
  int ports;
  int antennas;
  // The first relay of each switch.
  int antennaSwitch[MOST_ANTENNAS] = {};
  int radioSwitch[MOST_PORTS] = {};

  // First the switches of the antennas, then those of the radios.
  Layout(int ports, int antennas);

  int antennaRelay(int port, int antenna) const { return antennaSwitch[antenna - 1] + port - 1; }
  int radioRelay(int port, int antenna) const { return radioSwitch[port - 1] + antenna - 1; }

  // What is wrong with it on boards with so many relays. Empty: nothing.
  std::string problem(int relays) const;

  // Both relays of a path, nothing for antenna 0.
  Relays path(int port, int antenna) const;
  // Every relay that has to do with a port.
  Relays allOf(int port) const;
  // The antenna of a port, 0 for none, -1 if the relays make no clean path:
  // only one end is set, or a switch has more than one input on.
  int antennaOf(const Relays& relays, int port) const;
};

}  // namespace matrix
