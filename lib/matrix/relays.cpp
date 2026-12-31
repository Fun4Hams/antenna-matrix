// SPDX-License-Identifier: GPL-3.0-or-later
#include "relays.h"

namespace matrix {

Layout::Layout(int p, int a) : ports(p), antennas(a) {
  int next = 1;
  for (int i = 0; i < a && i < MOST_ANTENNAS; i++, next += p) antennaSwitch[i] = next;
  for (int i = 0; i < p && i < MOST_PORTS; i++, next += a) radioSwitch[i] = next;
}

std::string Layout::problem(int relays) const {
  if (ports < 1 || ports > MOST_PORTS || antennas < 1 || antennas > MOST_ANTENNAS)
    return "1 to 8 radios and 1 to 8 antennas are possible";
  if (relays > MOST_RELAYS) relays = MOST_RELAYS;
  Relays used;
  for (int p = 1; p <= ports; p++) {
    for (int a = 1; a <= antennas; a++) {
      for (int r : {antennaRelay(p, a), radioRelay(p, a)}) {
        if (r < 1 || r > relays)
          return "relay " + std::to_string(r) + " is needed, there are " + std::to_string(relays);
        if (used[r - 1]) return "relay " + std::to_string(r) + " is used twice";
        used.set(r - 1);
      }
    }
  }
  return "";
}

Relays Layout::path(int port, int antenna) const {
  Relays r;
  if (antenna) r.set(antennaRelay(port, antenna) - 1).set(radioRelay(port, antenna) - 1);
  return r;
}

Relays Layout::allOf(int port) const {
  Relays all;
  for (int a = 1; a <= antennas; a++) all |= path(port, a);
  return all;
}

int Layout::antennaOf(const Relays& relays, int port) const {
  Relays mine = relays & allOf(port);
  if (mine.none()) return 0;
  for (int a = 1; a <= antennas; a++) {
    if (mine != path(port, a)) continue;
    int on = 0;
    for (int p = 1; p <= ports; p++) on += relays[antennaRelay(p, a) - 1];
    return on == 1 ? a : -1;
  }
  return -1;
}

}  // namespace matrix
