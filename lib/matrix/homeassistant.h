// SPDX-License-Identifier: GPL-3.0-or-later
// Tells Home Assistant over MQTT what there is, so that it shows the switch
// without any configuration.
// https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery
#pragma once
#include <map>
#include <string>
#include <vector>

#include "controller.h"
#include "info.h"
#include "settings.h"

namespace matrix {

// Topics and what to send there, retained. Empty: there is no such thing (any
// more). `base` is the topic of the controller.
std::map<std::string, std::string> homeAssistant(const Controller& c, const Settings& s, const std::string& base,
                                                 const std::vector<Item>& info);

}  // namespace matrix
