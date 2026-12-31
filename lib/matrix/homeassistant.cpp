// SPDX-License-Identifier: GPL-3.0-or-later
#include "homeassistant.h"

#include "json.h"

namespace matrix {

std::map<std::string, std::string> homeAssistant(const Controller& c, const Settings& s, const std::string& base,
                                                 const std::vector<Item>& info) {
  auto known = [&](const std::string& key) {
    for (const Item& i : info)
      if (i.key == key) return i.value;
    return std::string();
  };
  std::string id = "antenna_matrix_";
  for (char x : known("mac"))
    if (x != ':') id += x;
  std::string size = std::to_string(c.ports()) + "x" + std::to_string(c.antennas());
  std::string device = ",\"device\":{\"identifiers\":[" + quoted(id) + "],\"name\":\"Antenna matrix\",\"manufacturer\":\"Fun4Hams\",\"model\":" +
                       quoted(size) + ",\"sw_version\":" + quoted(known("built")) + ",\"configuration_url\":" +
                       quoted("http://" + known("ip")) +
                       "},\"origin\":{\"name\":\"antenna-matrix\",\"support_url\":\"https://github.com/Fun4Hams/antenna-matrix\"}}";

  std::map<std::string, std::string> out;
  auto add = [&](const char* kind, const std::string& what, const std::string& name, const std::string& topic,
                 const std::string& more, bool needsRelays) {
    auto up = [&](const char* t) {
      return "{\"topic\":" + quoted(base + "/" + t) + ",\"payload_available\":\"1\",\"payload_not_available\":\"0\"}";
    };
    out[std::string("homeassistant/") + kind + "/" + id + "/" + what + "/config"] =
        "{\"name\":" + quoted(name) + ",\"unique_id\":" + quoted(id + "_" + what) + ",\"state_topic\":" +
        quoted(base + "/" + topic) + ",\"availability_mode\":\"all\",\"availability\":[" + up("online") +
        (needsRelays ? "," + up("relays") : "") + "]" + more + device;
  };

  // The number in front keeps antennas with the same name apart, and is what
  // the switch wants to have.
  std::string options = "\"0: none\"";
  for (int a = 1; a <= c.antennas(); a++) {
    std::string option = std::to_string(a) + ": " + s.antenna[a - 1];
    while (option.back() == ' ') option.pop_back();
    options += "," + quoted(option);
  }
  const std::string onOff = ",\"payload_on\":\"1\",\"payload_off\":\"0\"";
  for (int p = 1; p <= MOST_PORTS; p++) {
    std::string port = std::to_string(p);
    if (p > c.ports()) {
      out["homeassistant/select/" + id + "/port" + port + "/config"] = "";
      out["homeassistant/binary_sensor/" + id + "/ptt" + port + "/config"] = "";
      continue;
    }
    add("select", "port" + port, s.radio[p - 1], port + "/state",
        ",\"icon\":\"mdi:antenna\",\"command_topic\":" + quoted(base + "/" + port + "/set") + ",\"options\":[" + options +
            "],\"value_template\":" + quoted("{{ [" + options + "][value | int] }}") +
            ",\"command_template\":" + quoted("{{ value.split(\":\")[0] }}"),
        true);
    add("binary_sensor", "ptt" + port, s.radio[p - 1] + " PTT", port + "/ptt", onOff + ",\"icon\":\"mdi:broadcast\"", false);
  }
  const std::string side = ",\"entity_category\":\"diagnostic\"";
  add("binary_sensor", "relays", "Relay modules", "relays", onOff + side + ",\"device_class\":\"connectivity\"", false);
  if (!known("wifi_name").empty())
    add("sensor", "wifi_signal", "Wi-Fi signal", "info/wifi_signal",
        side + ",\"device_class\":\"signal_strength\",\"state_class\":\"measurement\",\"unit_of_measurement\":\"dBm\"", false);
  add("sensor", "modbus_failed", "Failed Modbus requests", "info/modbus_failed",
      side + ",\"state_class\":\"total_increasing\"", false);
  add("sensor", "last_start", "Last start", "info/last_start", side, false);
  return out;
}

}  // namespace matrix
