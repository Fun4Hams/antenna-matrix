// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"

#include <cstdio>
#include <sstream>

namespace matrix {

std::string understand(const Wiring& w, Layout& layout, std::vector<Module>& modules) {
  Layout l(w.ports, w.antennas);
  std::vector<Module> found;
  int relays = 0;
  std::istringstream list(w.modules);
  for (std::string one; std::getline(list, one, ',');) {
    Module m;
    char rest;
    if (sscanf(one.c_str(), " %d : %d %c", &m.address, &m.channels, &rest) != 2 || m.address < 1 || m.address > 247 ||
        m.channels < 1 || m.channels > 64)
      return "modules: address:relays, such as 1:32, 2:16";
    for (const Module& other : found)
      if (other.address == m.address) return "modules: address " + std::to_string(m.address) + " is there twice";
    relays += m.channels;
    found.push_back(m);
  }
  std::vector<int> first;
  std::istringstream numbers(w.first);
  for (std::string one; std::getline(numbers, one, ',');) {
    int n;
    char rest;
    if (sscanf(one.c_str(), " %d %c", &n, &rest) != 1 || n < 1 || n > MOST_RELAYS)
      return "first relays: numbers, such as 1, 5, 9";
    first.push_back(n);
  }
  std::string wrong = Layout(w.ports, w.antennas).problem(MOST_RELAYS);
  if (!wrong.empty()) return wrong;
  if (!first.empty()) {
    if (int(first.size()) != w.ports + w.antennas)
      return "first relays: " + std::to_string(w.ports + w.antennas) + " numbers are needed, one per switch";
    for (int i = 0; i < w.antennas; i++) l.antennaSwitch[i] = first[i];
    for (int i = 0; i < w.ports; i++) l.radioSwitch[i] = first[w.antennas + i];
  }
  wrong = l.problem(relays);
  if (!wrong.empty()) return wrong;
  layout = l;
  modules = found;
  return "";
}

std::string wrongWifi(const std::string& ssid, const std::string& password) {
  if (ssid.size() > 32) return "Wi-Fi name: 32 characters at most";
  if (!password.empty() && (password.size() < 8 || password.size() > 64)) return "Wi-Fi password: 8 to 64 characters";
  return "";
}

}  // namespace matrix
