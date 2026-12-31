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
#include "console.h"
#include "controller.h"
#include "genius.h"
#include "info.h"
#include "join.h"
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
std::unique_ptr<ModbusRelays> relays;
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
  flash.putBool("home_assistant", settings.homeAssistant);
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
  settings.homeAssistant = flash.getBool("home_assistant", false);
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

std::string macAddress() {
#ifdef USE_ETHERNET
  return ETH.macAddress().c_str();
#else
  return WiFi.macAddress().c_str();
#endif
}

// Programs that know the Antenna Genius find it by this.
void announceGenius() {
  static NetworkUDP udp;
  static uint32_t last = 0;
  if (millis() - last < 1000 || !controller->known()) return;
  last = millis();
#ifdef USE_ETHERNET
  if (!ETH.hasIP()) return;
  IPAddress own = ETH.localIP(), all = ETH.broadcastIP();
#else
  if (WiFi.status() != WL_CONNECTED) return;
  IPAddress own = WiFi.localIP(), all = WiFi.broadcastIP();
#endif
  std::string text = announcement(*controller, own.toString().c_str(), macAddress(), esp_timer_get_time() / 1000000);
  if (!udp.beginPacket(all, GENIUS_PORT)) return;
  udp.write((const uint8_t*)text.data(), text.size());
  udp.endPacket();
}

void serveGenius() {
  announceGenius();
  // Until the relay board has answered, there is nothing true to say.
  if (controller->known() && geniusServer.hasClient()) {
    NetworkClient c = geniusServer.accept();
    for (GeniusClient& g : geniusClients) {
      if (g.net.connected()) continue;
      g.net = c;
      g.net.setNoDelay(true);
      g.session = std::make_unique<Genius>(*controller, settings, macAddress());
      send(g.net, Genius::hello());
      break;
    }
  }
  for (GeniusClient& g : geniusClients) {
    if (!g.session) continue;
    if (!g.net.connected() || g.session->gone(millis())) {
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
std::atomic<const char*> mqttState{"off"};

std::vector<Item> infoItems();

void mqttEvent(void*, esp_event_base_t, int32_t id, void* data) {
  auto* e = static_cast<esp_mqtt_event_handle_t>(data);
  if (id == MQTT_EVENT_CONNECTED) {
    esp_mqtt_client_subscribe_single(mqttClient, mqttCommands.c_str(), 1);
    mqttNew = mqttUp = true;
    mqttState = "connected";
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    if (mqttUp.exchange(false)) mqttState = "connection lost";
  } else if (id == MQTT_EVENT_ERROR) {
    if (e->error_handle->error_type != MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
      mqttState = "broker not reachable";
    } else {
      int code = e->error_handle->connect_return_code;
      mqttState = code == MQTT_CONNECTION_REFUSE_BAD_USERNAME || code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED
                      ? "wrong user or password"
                      : "refused by the broker";
    }
  } else if (id == MQTT_EVENT_DATA && e->topic_len && e->data_len == e->total_data_len) {
    std::lock_guard<std::mutex> hold(mqttLock);
    if (mqttReceived.size() < 32)
      mqttReceived.push_back({std::string(e->topic, e->topic_len), std::string(e->data, e->data_len), bool(e->retain)});
  }
}

void startMqtt() {
  if (settings.mqtt.empty()) return;
  mqtt = std::make_unique<Mqtt>(*controller, settings);
  mqtt->json = [] { return web->status(); };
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
  c.buffer.out_size = 3500;  // For the JSON and for Home Assistant.
  mqttClient = esp_mqtt_client_init(&c);
  if (!mqttClient) {
    mqttState = "wrong address";
    mqtt.reset();
    return;
  }
  mqttState = "connecting";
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
  if (mqtt->due(millis())) mqtt->inform(infoItems(), millis());
  // Into the outbox of the client, the loop doesn't wait for the network.
  for (const Message& m : mqtt->changes())
    esp_mqtt_client_enqueue(mqttClient, m.topic.c_str(), m.payload.data(), m.payload.size(), 1, m.retain, true);
}

#ifndef USE_ETHERNET
Join joining;
bool scanAsked = false;
std::atomic<int> wifiReason{0};

// Runs in a task of its own.
void wifiEvent(WiFiEvent_t id, WiFiEventInfo_t info) {
  if (id == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    Serial.printf("In the Wi-Fi: http://%s or http://%s.local\n", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str(), HOST);
  } else if (id == ARDUINO_EVENT_WIFI_STA_DISCONNECTED && info.wifi_sta_disconnected.reason != WIFI_REASON_ASSOC_LEAVE) {
    int reason = info.wifi_sta_disconnected.reason;
    wifiReason = reason;
    Serial.printf("Not in the Wi-Fi: %s (%d)\n", WiFi.disconnectReasonName(wifi_err_reason_t(reason)), reason);
  }
}

void tryWifi() {
  Serial.printf("Joining the Wi-Fi '%s'\n", settings.ssid.c_str());
  WiFi.begin(settings.ssid.c_str(), settings.wifiPassword.c_str());
}

// A network of its own, to enter the real one.
void openSetup() {
  if (!settings.ssid.empty()) {
    WiFi.disconnect();
    int reason = wifiReason;
    web->network = "Could not join '" + settings.ssid + "'";
    if (reason == WIFI_REASON_NO_AP_FOUND) web->network += ": there is no such network here (only 2.4 GHz works)";
    else if (reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_HANDSHAKE_TIMEOUT ||
             reason == WIFI_REASON_AUTH_FAIL)
      web->network += ": the password is probably wrong";
    else if (reason) web->network += std::string(": ") + WiFi.disconnectReasonName(wifi_err_reason_t(reason));
  }
  WiFi.mode(WIFI_AP_STA);
  bool ok = WiFi.softAP(HOST, HOST);
  Serial.printf("Setup network %s: name and password %s, http://%s\n", ok ? "open" : "failed", HOST,
                WiFi.softAPIP().toString().c_str());
  WiFi.scanNetworks(true);
}

void serveWifi() {
  int found = WiFi.scanComplete();
  if (found >= 0) {
    web->networks.clear();
    for (int i = 0; scanAsked && i < found; i++)
      Serial.printf("%4d dBm  channel %2d  %s%s\n", int(WiFi.RSSI(i)), int(WiFi.channel(i)), WiFi.SSID(i).c_str(),
                    WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "  (open)" : "");
    if (scanAsked) Serial.printf("%d networks\n", found);
    scanAsked = false;
    for (int i = 0; i < found && i < 30; i++) web->networks.push_back(WiFi.SSID(i).c_str());
    WiFi.scanDelete();
  }
  if (settings.ssid.empty() || found == WIFI_SCAN_RUNNING) return;
  switch (joining.tick(WiFi.status() == WL_CONNECTED, WiFi.softAPgetStationNum() > 0, millis())) {
    case Join::Do::Nothing: break;
    case Join::Do::Try: tryWifi(); break;
    case Join::Do::OpenSetup: openSetup(); break;
    case Join::Do::CloseSetup:
      Serial.println("Setup network closed");
      web->network.clear();
      WiFi.softAPdisconnect(true);
      break;
  }
}
#endif

void startNetwork() {
#ifdef USE_ETHERNET
  ETH.begin(ETH_PHY_W5500, 1, ETH_CS, ETH_INT, ETH_RST, SPI2_HOST, ETH_SCK, ETH_MISO, ETH_MOSI);
  ETH.setHostname(HOST);
#else
  WiFi.setHostname(HOST);
  WiFi.persistent(false);  // It is in our own settings.
  WiFi.onEvent(wifiEvent);
  WiFi.setAutoReconnect(false);  // `serveWifi` does it, whatever the reason was.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);  // The strongest of several access points.
  WiFi.setSleep(false);
  if (settings.ssid.empty()) {
    openSetup();
  } else {
    WiFi.mode(WIFI_STA);
    tryWifi();
  }
#endif
  MDNS.begin(HOST);
  MDNS.addService("http", "tcp", 80);
  geniusServer.begin();
  webServer.begin();
}

const char* startReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "hang";
    case ESP_RST_BROWNOUT: return "supply voltage too low";
    default: return "reset";
  }
}

std::vector<Item> infoItems() {
  Info i;
#ifdef USE_ETHERNET
  i.network = ETH.hasIP() ? "connected" : ETH.linkUp() ? "no address" : "no cable";
  i.ip = ETH.localIP().toString().c_str();
#else
  bool up = WiFi.status() == WL_CONNECTED, setup = WiFi.getMode() & WIFI_AP;
  i.network = up ? "connected" : setup ? "setup" : "joining";
  i.ssid = settings.ssid;
  if (up) {
    i.signal = WiFi.RSSI();
    i.channel = WiFi.channel();
  }
  i.ip = (up || !setup ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str();
#endif
  i.mac = macAddress();
  i.mqtt = mqttState.load();
  for (const GeniusClient& g : geniusClients) i.programs += g.session != nullptr;
  i.uptime = esp_timer_get_time() / 1000000;
  i.memory = ESP.getFreeHeap();
  i.start = startReason();
  i.built = __DATE__ " " __TIME__;
  return i.items(relays->traffic());
}

[[noreturn]] void restart(const char* why) {
  Serial.println(why);
  Serial.flush();
  ESP.restart();
  for (;;) {}
}

void forget() {
  settings.ssid.clear();
  settings.wifiPassword.clear();
  settings.password.clear();
  save();
  restart("Wi-Fi and password forgotten, restarting");
}

void command(const std::string& line) {
  std::vector<std::string> w = words(line);
  if (w.empty()) return;
  if (w[0] == "status") {
    Serial.printf("%-16s %s\n", "relays", controller->online() ? "answering" : "not answering");
    for (const Item& i : infoItems()) Serial.printf("%-16s %s\n", i.key.c_str(), i.value.c_str());
    for (int p = 1; p <= controller->ports(); p++)
      Serial.printf("%-16s %s%s\n", settings.radio[p - 1].c_str(),
                    !controller->known()     ? "unknown"
                    : controller->antenna(p) ? settings.antenna[controller->antenna(p) - 1].c_str()
                                             : "no antenna",
                    controller->transmitting(p) ? ", transmitting" : "");
  } else if (w[0] == "restart") {
    restart("Restarting");
  } else if (w[0] == "forget") {
    forget();
#ifndef USE_ETHERNET
  } else if (w[0] == "scan") {
    scanAsked = WiFi.scanNetworks(true) != WIFI_SCAN_FAILED;
    Serial.println(scanAsked ? "Looking for networks" : "Not possible while joining, try again");
  } else if (w[0] == "wifi") {
    std::string wrong = setWifi(w, settings);
    if (!wrong.empty()) {
      Serial.println(wrong.c_str());
      return;
    }
    save();
    restart("Saved, restarting");
#else
  } else if (w[0] == "scan" || w[0] == "wifi") {
    Serial.println("This firmware uses Ethernet, there is one for Wi-Fi");
#endif
  } else {
    Serial.print(HELP);
  }
}

void serveSerial() {
  static Console console;
  std::string echo;
  bool complete = false;
  for (int i = 0; i < 64 && !complete && Serial.available(); i++) complete = console.feed(Serial.read(), echo);
  if (!echo.empty()) Serial.write((const uint8_t*)echo.data(), echo.size());
  if (complete) command(console.line);

  static int relaysUp = -1;
  static const char* mqttSaid = "off";
  if (controller->known() && relaysUp != controller->online()) {
    relaysUp = controller->online();
    Serial.println(relaysUp ? "The relay modules answer" : "The relay modules don't answer");
  }
  const char* state = mqttState;
  if (state != mqttSaid) Serial.printf("MQTT: %s\n", mqttSaid = state);
}

// BOOT forgets the Wi-Fi and the password of the page.
// Held for 5 to 15 seconds and let go. A pin that stays low is no finger: a
// serial monitor or a solder bridge can hold it, and must not erase anything.
void bootButton() {
  static bool down = false, told = false, released = false;
  static uint32_t since = 0;
  bool low = !digitalRead(BOOT_BUTTON);
  if (!low) {
    uint32_t held = millis() - since;
    if (down && held > 5000 && held < 15000) forget();
    down = told = false;
    released = true;
  } else if (released) {
    if (!down) since = millis();
    down = true;
    if (!told && millis() - since > 5000) {
      told = true;
      Serial.println("BOOT held: let go now to forget the Wi-Fi and the password");
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nAntenna matrix, built " __DATE__ " " __TIME__ ", %s revision %d, %u KB heap free\n", ESP.getChipModel(),
                ESP.getChipRevision(), unsigned(ESP.getFreeHeap() / 1024));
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
  Serial.printf("%d radios, %d antennas, relay modules %s\n", layout.ports, layout.antennas, settings.wiring.modules.c_str());
  relays = std::make_unique<ModbusRelays>(line, modules);
  controller = std::make_unique<Controller>(*relays, layout);
  web = std::make_unique<Web>(*controller, settings, [](bool restart) {
    save();
    if (mqtt) mqtt->refresh();
    if (restart) restartAt = millis() + 1000;
  });
  web->info = infoItems;
  controller->receivers(settings.receivers);
  inhibitOutputs();
  Serial.println("Starting the network");
  startNetwork();
  startMqtt();
  enableLoopWDT();  // A hang ends in a restart, which leaves the relays alone.
  Serial.println("Running, type help for commands");
}

void loop() {
  uint32_t now = millis();
  // An optocoupler pulls the input low while current flows.
  for (int i = 0; i < controller->ports(); i++)
    controller->ptt(i + 1, (digitalRead(PTT_PIN[i]) == LOW) != bool(settings.pttOpen >> i & 1), now);
  controller->tick(now);
  inhibitOutputs();
#ifndef USE_ETHERNET
  serveWifi();
#endif
  serveGenius();
  serveWeb();
  serveMqtt();
  serveSerial();
  bootButton();
  // Leaves the relays as they are.
  if (restartAt && int32_t(now - restartAt) > 0) ESP.restart();
  delay(1);
}
