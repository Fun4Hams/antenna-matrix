// SPDX-License-Identifier: GPL-3.0-or-later
// The pins of the Waveshare ESP32-S3-ETH-8DI-8DO and what connects them to
// lib/matrix, where the switching is done.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#ifdef USE_ETHERNET
#include <ETH.h>
#include <SPI.h>
#endif

#include "controller.h"
#include "genius.h"
#include "web.h"

using namespace matrix;

constexpr int PTT_PIN[MOST_PORTS] = {4, 5, 6, 7, 8, 9, 10, 11};  // DI1..DI8, one per radio
constexpr int RS485_TX = 17, RS485_RX = 18, RS485_RTS = 21;
constexpr int I2C_SDA = 42, I2C_SCL = 41;
constexpr uint8_t EXPANDER = 0x20;  // TCA9554, DO1..DO8
constexpr int BOOT_BUTTON = 0;
constexpr const char* HOST = "antenna-matrix";

struct Rs485 : Line {
  void begin() {
    Serial1.begin(9600, SERIAL_8N1, RS485_RX, RS485_TX);
    Serial1.setPins(RS485_RX, RS485_TX, -1, RS485_RTS);
    Serial1.setMode(UART_MODE_RS485_HALF_DUPLEX);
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
  flash.putString("ssid", settings.ssid.c_str());
  flash.putString("wifi", settings.wifiPassword.c_str());
  flash.putString("password", settings.password.c_str());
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
  text("ssid", settings.ssid);
  text("wifi", settings.wifiPassword);
  text("password", settings.password);
  flash.end();
}

// DO1..DO8 conduct while a radio must not transmit.
void inhibitOutputs() {
  static int last = -1;
  uint8_t out = 0xFF;  // An output conducts when its bit is 0.
  for (int i = 0; i < controller->ports(); i++)
    if (controller->inhibit(i + 1)) out &= ~(1 << i);
  if (out == last) return;
  Wire.beginTransmission(EXPANDER);
  Wire.write(1);
  Wire.write(out);
  bool ok = Wire.endTransmission() == 0;
  Wire.beginTransmission(EXPANDER);  // All pins are outputs.
  Wire.write(3);
  Wire.write(0);
  if (Wire.endTransmission() == 0 && ok) last = out;
}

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

void startNetwork() {
#ifdef USE_ETHERNET
  ETH.begin(ETH_PHY_W5500, 1, 16, 12, 39, SPI2_HOST, 15, 14, 13);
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
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  Wire.begin(I2C_SDA, I2C_SCL);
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
  enableLoopWDT();  // A hang ends in a restart, which leaves the relays alone.
}

void loop() {
  uint32_t now = millis();
  // An input is low while current flows.
  for (int i = 0; i < controller->ports(); i++)
    controller->ptt(i + 1, (digitalRead(PTT_PIN[i]) == LOW) != bool(settings.pttOpen >> i & 1), now);
  controller->tick(now);
  inhibitOutputs();
  serveGenius();
  serveWeb();
  bootButton();
  // Leaves the relays as they are.
  if (restartAt && int32_t(now - restartAt) > 0) ESP.restart();
  delay(1);
}
