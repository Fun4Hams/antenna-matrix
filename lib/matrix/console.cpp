// SPDX-License-Identifier: GPL-3.0-or-later
#include "console.h"

namespace matrix {

constexpr size_t LONGEST = 250;

std::vector<std::string> words(const std::string& line) {
  std::vector<std::string> out;
  bool in = false, quoted = false;
  for (size_t i = 0; i < line.size(); i++) {
    char c = line[i];
    if (!quoted && c == ' ') {
      in = false;
      continue;
    }
    if (!in) {
      out.emplace_back();
      in = true;
      // A quote inside of a word is a part of it.
      if (c == '"') {
        quoted = true;
        continue;
      }
    }
    if (quoted && c == '"') {
      quoted = in = false;
      continue;
    }
    if (quoted && c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) c = line[++i];
    out.back() += c;
  }
  return out;
}

std::string setWifi(const std::vector<std::string>& w, Settings& s) {
  if (w.size() < 2 || w.size() > 3 || w[1].empty())
    return "wifi <name> [password], names and passwords with spaces in quotes";
  std::string password = w.size() > 2 ? w[2] : "", wrong = wrongWifi(w[1], password);
  if (!wrong.empty()) return wrong;
  s.ssid = w[1];
  s.wifiPassword = password;
  return "";
}

bool Console::feed(char c, std::string& echo) {
  bool half = cr_ && c == '\n';  // The second half of a CR LF.
  cr_ = c == '\r';
  if (half) return false;
  if (done_) line.clear();
  if (c == '\r' || c == '\n') {
    echo += "\r\n";
    done_ = true;
    return true;
  }
  done_ = false;
  if (c == 8 || c == 127) {
    if (line.empty()) return false;
    // All bytes of a character.
    while (line.size() > 1 && (line.back() & 0xC0) == 0x80) line.pop_back();
    line.pop_back();
    echo += "\b \b";
    return false;
  }
  if ((unsigned char)c < 0x20 || line.size() >= LONGEST) return false;
  line += c;
  std::vector<std::string> w = words(line);
  bool secret = w.size() > 2 && w[0] == "wifi" && c != ' ';
  if (!secret) echo += c;
  else if ((c & 0xC0) != 0x80) echo += '*';
  return false;
}

}  // namespace matrix
