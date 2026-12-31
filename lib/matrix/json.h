// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <string>

namespace matrix {

// A string for JSON.
inline std::string quoted(const std::string& s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    char hex[8];
    if (c == '"' || c == '\\') (out += '\\') += c;
    else if (c < 0x20) snprintf(hex, sizeof hex, "\\u%04x", c), out += hex;
    else out += c;
  }
  return out + "\"";
}

}  // namespace matrix
