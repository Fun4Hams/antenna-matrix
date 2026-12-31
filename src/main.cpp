// SPDX-License-Identifier: GPL-3.0-or-later
// Connects the pins and the network to lib/matrix, where the switching is done.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <mqtt_client.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>
#ifdef USE_ETHERNET
#include <ETH.h>
#include <SPI.h>
#endif

#include "board.h"
#ifdef INHIBIT_EXPANDER
#include <Wire.h>
#endif
#include "controller.h"
#include "genius.h"
#include "mqtt.h"
#include "web.h"

using namespace matrix;

constexpr const char* HOST = "antenna-matrix";

struct Rs485 : Line {
  void begin() {
    Serial1.begin(9600, SERIAL_8N1, RS485_RX, RS485_TX);
    // Converters without this pin find the direction by themselves.
    if (RS485_DE >= 0) {
      Serial1.setPins(RS485_RX, RS485_TX, -1, RS485_DE);
      Serial1.setMode(UART_MODE_RS485_HALF_DUPLEX);
    }
    Serial1.setTimeout(100);
  }
  void send(const uint8_t* data, size_t n) override {
    delay(4);  // The pause between frames.
    while (Serial1.available()) Serial1.read();
    Serial1.write(data, n);
    Serial1.flush();
  }
  size_t receive(uint8_t* data, size_t n) override { return Serial1.readBytes(data, n); }
};

Rs485 line;
Settings settings;
// Made in `setup`, when the wiring is known.
std::unique_ptr<RelayBoard> relays;
std::unique_ptr<Controller> controller;
std::unique_ptr<Web> web;
uint32_t restartAt = 0;
Preferences flash;

void save() {
  flash.begin("matrix");
  const Wiring& w = settings.wiring;
  flash.putUChar("ports", w.ports);
  flash.putUChar("antennas", w.antennas);
  flash.putString("modules", w.modules.c_str());
  flash.putString("first", w.first.c_str());
  for (int i = 0; i < MOST_PORTS; i++) flash.putString(("radio" + std::to_string(i + 1)).c_str(), settings.radio[i].c_str());
  for (int i = 0; i < MOST_ANTENNAS; i++)
    flash.putString(("antenna" + std::to_string(i + 1)).c_str(), settings.antenna[i].c_str());
  flash.putUChar("receivers", settings.receivers);
  flash.putUChar("ptt_open", settings.pttOpen);
  flash.putBool("inhibit_low", settings.inhibitLow);
  flash.putString("ssid", settings.ssid.c_str());
  flash.putString("wifi", settings.wifiPassword.c_str());
  flash.putString("password", settings.password.c_str());
  flash.putString("mqtt", settings.mqtt.c_str());
  flash.putString("mqtt_user", settings.mqttUser.c_str());
  flash.putString("mqtt_pass", settings.mqttPassword.c_str());
  flash.putString("mqtt_topic", settings.mqttTopic.c_str());
  flash.end();
}

void load() {
  flash.begin("matrix");
  auto text = [](const std::string& key, std::string& to) {
    if (flash.isKey(key.c_str())) to = flash.getString(key.c_str()).c_str();
  };
  for (int i = 0; i < MOST_PORTS; i++) text("radio" + std::to_string(i + 1), settings.radio[i]);
  for (int i = 0; i < MOST_ANTENNAS; i++) text("antenna" + std::to_string(i + 1), settings.antenna[i]);
  Wiring& w = settings.wiring;
  w.ports = flash.getUChar("ports", w.ports);
  w.antennas = flash.getUChar("antennas", w.antennas);
  text("modules", w.modules);
  text("first", w.first);
  settings.receivers = flash.getUChar("receivers", 0);
  settings.pttOpen = flash.getUChar("ptt_open", 0);
  settings.inhibitLow = flash.getBool("inhibit_low", false);
  text("ssid", settings.ssid);
  text("wifi", settings.wifiPassword);
  text("password", settings.password);
  text("mqtt", settings.mqtt);
  text("mqtt_user", settings.mqttUser);
  text("mqtt_pass", settings.mqttPassword);
  text("mqtt_topic", settings.mqttTopic);
  flash.end();
}

#ifdef INHIBIT_EXPANDER
void startInhibit() {
  Wire.begin(EXPANDER_SDA, EXPANDER_SCL);
  Wire.setTimeOut(10);
}

// An output is on while a radio must not transmit.
void inhibitOutputs() {
  static int last = -1;
  static uint32_t written = 0;
  uint8_t out = 0;
  for (int i = 0; i < 8; i++)
    if ((i < controller->ports() && controller->inhibit(i + 1)) != settings.inhibitLow) out |= 1 << i;
  // Again every second, in case the expander lost it.
  if (out == last && millis() - written < 1000) return;
  last = out;
  written = millis();
  for (auto [reg, value] : {std::pair<uint8_t, uint8_t>{1, out}, {3, 0}}) {  // The levels, then all pins as outputs.
    Wire.beginTransmission(EXPANDER_ADDRESS);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
  }
}
#else
void startInhibit() {
  for (int pin : INHIBIT_PIN) {
    if (pin < 0) continue;
    pinMode(pin, OUTPUT);
    digitalWrite(pin, !settings.inhibitLow);  // Until the relays are known.
  }
}

// High while a radio must not transmit, or low if the settings say so.
void inhibitOutputs() {
  for (int i = 0; i < controller->ports(); i++)
    if (INHIBIT_PIN[i] >= 0) digitalWrite(INHIBIT_PIN[i], controller->inhibit(i + 1) != settings.inhibitLow);
}
#endif

NetworkServer geniusServer(GENIUS_PORT);
NetworkServer webServer(80);

struct GeniusClient {
  NetworkClient net;
  std::unique_ptr<Genius> session;
} geniusClients[6];

struct WebClient {
  NetworkClient net;
  std::string got;
  uint32_t since;
} webClients[6];

void send(NetworkClient& c, const std::string& s) {
  // Who doesn't read is dropped, the switch must not wait.
  if (!s.empty() && c.write((const uint8_t*)s.data(), s.size()) != s.size()) c.stop();
}

void serveGenius() {
  // Until the relay board has answered, there is nothing true to say.
  if (controller->known() && geniusServer.hasClient()) {
    NetworkClient c = geniusServer.accept();
    for (GeniusClient& g : geniusClients) {
      if (g.net.connected()) continue;
      g.net = c;
      g.net.setNoDelay(true);
      g.session = std::make_unique<Genius>(*controller, settings);
      send(g.net, Genius::hello());
      break;
    }
  }
  for (GeniusClient& g : geniusClients) {
    if (!g.session) continue;
    if (!g.net.connected()) {
      g.net.stop();
      g.session.reset();
      continue;
    }
    char data[128];
    int n = g.net.available() ? g.net.read((uint8_t*)data, sizeof data) : 0;
    if (n > 0) send(g.net, g.session->receive(data, n, millis()));
    send(g.net, g.session->changes());
  }
}

void serveWeb() {
  if (webServer.hasClient()) {
    NetworkClient c = webServer.accept();
    for (WebClient& w : webClients) {
      if (w.net.connected()) continue;
      w.net = c;
      w.got.clear();
      w.since = millis();
      break;
    }
  }
  for (WebClient& w : webClients) {
    if (!w.net.connected()) continue;
    char data[256];
    int n = w.net.available() ? w.net.read((uint8_t*)data, sizeof data) : 0;
    if (n > 0) w.got.append(data, n);
    std::string answer = n > 0 ? web->answer(w.got, millis()) : "";
    send(w.net, answer);
    if (!answer.empty() || millis() - w.since > 3000) w.net.stop();
  }
}

// The MQTT client runs in a task of its own. What it receives waits here for
// the loop, so that only the loop switches.
struct Received {
  std::string topic, payload;
  bool retained;
};
std::unique_ptr<Mqtt> mqtt;
std::string mqttWill, mqttCommands;
esp_mqtt_client_handle_t mqttClient = nullptr;
std::mutex mqttLock;
std::vector<Received> mqttReceived;
std::atomic<bool> mqttUp{false}, mqttNew{false};

void mqttEvent(void*, esp_event_base_t, int32_t id, void* data) {
  auto* e = static_cast<esp_mqtt_event_handle_t>(data);
  if (id == MQTT_EVENT_CONNECTED) {
    esp_mqtt_client_subscribe_single(mqttClient, mqttCommands.c_str(), 1);
    mqttNew = mqttUp = true;
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    mqttUp = false;
  } else if (id == MQTT_EVENT_DATA && e->topic_len && e->data_len == e->total_data_len) {
    std::lock_guard<std::mutex> hold(mqttLock);
    if (mqttReceived.size() < 32)
      mqttReceived.push_back({std::string(e->topic, e->topic_len), std::string(e->data, e->data_len), bool(e->retain)});
  }
}

void startMqtt() {
  if (settings.mqtt.empty()) return;
  mqtt = std::make_unique<Mqtt>(*controller, settings.mqttTopic);
  mqttWill = mqtt->will();
  mqttCommands = mqtt->commands();
  esp_mqtt_client_config_t c = {};
  c.broker.address.uri = settings.mqtt.c_str();
  if (!settings.mqttUser.empty()) c.credentials.username = settings.mqttUser.c_str();
  if (!settings.mqttPassword.empty()) c.credentials.authentication.password = settings.mqttPassword.c_str();
  c.session.last_will.topic = mqttWill.c_str();
  c.session.last_will.msg = "0";
  c.session.last_will.retain = true;
  c.session.keepalive = 15;
  mqttClient = esp_mqtt_client_init(&c);
  if (!mqttClient) {
    mqtt.reset();
    return;
  }
  esp_mqtt_client_register_event(mqttClient, MQTT_EVENT_ANY, mqttEvent, nullptr);
  esp_mqtt_client_start(mqttClient);
}

void serveMqtt() {
  if (!mqtt) return;
  std::vector<Received> got;
  {
    std::lock_guard<std::mutex> hold(mqttLock);
    got.swap(mqttReceived);
  }
  for (const Received& r : got) mqtt->receive(r.topic, r.payload, r.retained, millis());
  if (!mqttUp) return;
  if (mqttNew.exchange(false)) mqtt->connected();
  // Into the outbox of the client, the loop doesn't wait for the network.
  for (const Message& m : mqtt->changes())
    esp_mqtt_client_enqueue(mqttClient, m.topic.c_str(), m.payload.data(), m.payload.size(), 1, m.retain, true);
}

void startNetwork() {
#ifdef USE_ETHERNET
  ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI2_HOST, ETH_SCK, ETH_MISO, ETH_MOSI);
  ETH.setHostname(HOST);
#else
  WiFi.setHostname(HOST);
  if (settings.ssid.empty()) {
    // First start: a network of its own, to enter the real one.
    WiFi.softAP(HOST, HOST);
    Serial.printf("Wi-Fi %s, password %s, http://%s\n", HOST, HOST, WiFi.softAPIP().toString().c_str());
  } else {
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.ssid.c_str(), settings.wifiPassword.c_str());
  }
#endif
  MDNS.begin(HOST);
  MDNS.addService("http", "tcp", 80);
  geniusServer.begin();
  webServer.begin();
}

// BOOT held for five seconds forgets the Wi-Fi and the password of the page.
void bootButton() {
  static uint32_t since = 0;
  if (digitalRead(BOOT_BUTTON)) {
    since = millis();
  } else if (millis() - since > 5000) {
    settings.ssid.clear();
    settings.wifiPassword.clear();
    settings.password.clear();
    save();
    ESP.restart();
  }
}

void setup() {
  Serial.begin(115200);
  load();
  for (int pin : PTT_PIN) pinMode(pin, INPUT_PULLUP);
  startInhibit();
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  line.begin();
  Layout layout(1, 1);
  std::vector<Module> modules;
  // A wrong wiring can't be saved, so this is only to be safe.
  if (!understand(settings.wiring, layout, modules).empty()) {
    settings.wiring = Wiring();
    understand(settings.wiring, layout, modules);
  }
  relays = std::make_unique<ModbusRelays>(line, modules);
  controller = std::make_unique<Controller>(*relays, layout);
  web = std::make_unique<Web>(*controller, settings, [](bool restart) {
    save();
    if (restart) restartAt = millis() + 500;
  });
  controller->receivers(settings.receivers);
  inhibitOutputs();
  startNetwork();
  startMqtt();
  enableLoopWDT();  // A hang ends in a restart, which leaves the relays alone.
}

void loop() {
  uint32_t now = millis();
  // An optocoupler pulls the input low while current flows.
  for (int i = 0; i < controller->ports(); i++)
    controller->ptt(i + 1, (digitalRead(PTT_PIN[i]) == LOW) != bool(settings.pttOpen >> i & 1), now);
  controller->tick(now);
  inhibitOutputs();
  serveGenius();
  serveWeb();
  serveMqtt();
  bootButton();
  // Leaves the relays as they are.
  if (restartAt && int32_t(now - restartAt) > 0) ESP.restart();
  delay(1);
}
