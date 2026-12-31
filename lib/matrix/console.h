// SPDX-License-Identifier: GPL-3.0-or-later
// Commands on the serial port.
#pragma once
#include <string>
#include <vector>

#include "settings.h"

namespace matrix {

// The words of a line. Quotes keep spaces: wifi "My home" "my password".
std::vector<std::string> words(const std::string& line);

// `wifi <name> [password]`. The text says what is wrong, empty: it is set.
std::string setWifi(const std::vector<std::string>& command, Settings& s);

class Console {
 public:
  // Takes a character. True: a line is complete, in `line`. `echo` is what to
  // send back, a Wi-Fi password as stars.
  bool feed(char c, std::string& echo);
  std::string line;

 private:
  bool done_ = false, cr_ = false;
};

constexpr const char* HELP =
    "wifi <name> [password]   join this Wi-Fi, and restart\n"
    "                         with spaces: wifi \"My home\" \"my password\"\n"
    "scan                     show the Wi-Fi networks around\n"
    "status                   show how it is doing\n"
    "forget                   forget the Wi-Fi and the password of the page, and restart\n"
    "restart                  restart, the relays stay as they are\n";

}  // namespace matrix
