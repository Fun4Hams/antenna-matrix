// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>

#include <random>
#include <string>

#include "../../sim/board.h"
#include "console.h"
#include "controller.h"
#include "genius.h"
#include "homeassistant.h"
#include "join.h"
#include "mqtt.h"
#include "web.h"

using namespace matrix;

static const Layout L(4, 4);
static Relays path(int p, int a) { return L.path(p, a); }
static Relays only(int relay) { return Relays().set(relay - 1); }

struct Rig {
  Board board;
  ModbusRelays modbus;
  Controller c;
  Settings s;
  uint32_t now = 0xFFFFFF00;  // The clock wraps on the way.
  bool ptt[MOST_PORTS] = {};
  Rig(Relays relays = 0, Layout l = L, std::vector<Module> m = {{1, 32}}) : modbus(board, m), c(modbus, l) {
    board.modules = m;
    board.relays = relays;
    run(10);
  }
  void run(uint32_t ms) {
    for (; ms; ms--, now++) {
      for (int i = 0; i < c.ports(); i++) c.ptt(i + 1, ptt[i], now);
      c.tick(now);
    }
  }
  Result set(int port, int antenna, uint32_t ms = 200) {
    Result r = c.request(port, antenna, now);
    run(ms);
    return r;
  }
};
#define IS(want, got) TEST_ASSERT_EQUAL_INT(int(want), int(got))

void setUp() {}
void tearDown() {}

void frames_as_in_the_manual() {
  struct : Line {
    std::string sent;
    void send(const uint8_t* d, size_t n) override { sent.assign((const char*)d, n); }
    size_t receive(uint8_t*, size_t) override { return 0; }
  } line;
  ModbusRelays m(line, {{1, 32}});
  Relays r;
  m.read(r);
  TEST_ASSERT_TRUE(line.sent == std::string("\x01\x01\x00\x00\x00\x20\x3D\xD2", 8));
  m.write(Relays(0xFFFFFFFF));
  TEST_ASSERT_TRUE(line.sent == std::string("\x01\x0F\x00\x00\x00\x20\x04\xFF\xFF\xFF\xFF\xC5\x1C", 13));
  m.write(0);
  TEST_ASSERT_TRUE(line.sent == std::string("\x01\x0F\x00\x00\x00\x20\x04\x00\x00\x00\x00\xC4\x88", 13));
}

void relay_numbers_as_in_the_guide() {
  TEST_ASSERT_TRUE(path(2, 3) == (only(10) | only(23)));
  Relays all;
  for (int p = 1; p <= 4; p++)
    for (int a = 1; a <= 4; a++) all |= path(p, a), IS(a, L.antennaOf(path(p, a), p));
  IS(32, all.count());
  IS(-1, L.antennaOf(only(L.antennaRelay(1, 1)), 1));
  IS(-1, L.antennaOf(path(1, 1) | path(1, 2), 1));
  IS(-1, L.antennaOf(path(1, 1) | path(2, 1), 1));
}

void other_wirings() {
  Layout l(1, 1);
  std::vector<Module> m;
  auto check = [&](int ports, int antennas, const char* modules, const char* first) {
    Wiring w;
    w.ports = ports, w.antennas = antennas, w.modules = modules, w.first = first;
    return understand(w, l, m);
  };
  auto same = [](const char* want, const std::string& got) { TEST_ASSERT_EQUAL_STRING(want, got.c_str()); };
  same("", check(4, 6, "1:32, 2:16", ""));
  IS(2, m.size());
  IS(24 + 3 * 6 + 6, l.radioRelay(4, 6));
  same("relay 33 is needed, there are 32", check(4, 6, "1:32", ""));
  same("", check(2, 2, "7:8", "7,5,3,1"));
  IS(8, l.antennaRelay(2, 1));
  IS(2, l.radioRelay(2, 2));
  same("relay 5 is used twice", check(2, 2, "1:8", "4,5,1,7"));
  same("first relays: 4 numbers are needed, one per switch", check(2, 2, "1:8", "1,3"));
  same("first relays: numbers, such as 1, 5, 9", check(2, 2, "1:8", "a"));
  same("modules: address:relays, such as 1:32, 2:16", check(4, 4, "1:32x", ""));
  same("modules: address:relays, such as 1:32, 2:16", check(4, 4, "0:32", ""));
  same("modules: address 1 is there twice", check(4, 4, "1:16,1:16", ""));
  same("1 to 8 radios and 1 to 8 antennas are possible", check(9, 4, "1:64,2:64", ""));
  same("", check(8, 8, "1:64,2:64", ""));
}

void switches_and_opens_first() {
  Rig r;
  IS(Result::Ok, r.set(1, 1));
  TEST_ASSERT_TRUE(r.board.relays == (path(1, 1)));
  IS(Result::Ok, r.set(1, 2, 20));
  TEST_ASSERT_TRUE(r.board.relays == Relays());
  IS(0, r.c.antenna(1));
  TEST_ASSERT_TRUE(r.c.inhibit(1));
  r.run(200);
  IS(2, r.c.antenna(1));
  TEST_ASSERT_FALSE(r.c.inhibit(1));
}

void one_radio_per_antenna() {
  Rig r;
  r.set(1, 1);
  IS(Result::InUse, r.set(2, 1));
  // Free as soon as the other one was told to leave, connected once it has.
  IS(Result::Ok, r.c.request(1, 0, r.now));
  IS(Result::Ok, r.set(2, 1));
  TEST_ASSERT_TRUE(r.board.relays == (path(2, 1)));
  IS(Result::Invalid, r.set(5, 1));
  IS(Result::Invalid, r.set(1, 5));
}

void not_under_power() {
  Rig r;
  r.set(1, 1);
  r.set(2, 2);
  r.ptt[0] = true;
  r.run(5);
  IS(Result::Transmitting, r.set(1, 3));
  IS(Result::Transmitting, r.set(1, 0));
  IS(Result::Ok, r.set(2, 3));  // Another radio may.
  TEST_ASSERT_TRUE(r.board.relays == (path(1, 1) | path(2, 3)));
  r.ptt[0] = false;
  r.run(50);
  IS(Result::Transmitting, r.set(1, 4, 100));
  IS(Result::Ok, r.set(1, 4));
}

void ptt_in_the_middle() {
  Rig r;
  r.set(1, 1);
  r.set(1, 2, 20);  // Open, not closed yet.
  r.ptt[0] = true;
  r.run(500);
  TEST_ASSERT_TRUE(r.board.relays == Relays());
  TEST_ASSERT_TRUE(r.c.inhibit(1));
  r.ptt[0] = false;
  r.run(300);
  IS(2, r.c.antenna(1));
}

void receiver_stays_off_while_any_radio_transmits() {
  Rig r;
  r.c.receivers(0b1000);
  r.set(4, 1);
  r.ptt[0] = true;
  r.run(5);
  IS(Result::Transmitting, r.set(4, 2));
  IS(Result::Ok, r.set(4, 0));  // Off is always allowed.
  TEST_ASSERT_TRUE(r.board.relays.none());
}

void restart_leaves_the_relays_alone() {
  Rig r(path(1, 3) | path(2, 1));
  int switched = 0;
  r.board.changed = [&] { switched++; };
  r.run(3000);
  IS(3, r.c.antenna(1));
  IS(1, r.c.antenna(2));
  IS(0, switched);
}

void cleans_up_what_is_no_path() {
  Rig r(path(1, 3) | path(2, 1) | path(3, 1) | only(L.antennaRelay(4, 2)));
  TEST_ASSERT_TRUE(r.board.relays == (path(1, 3)));
}

void board_goes_away_and_comes_back() {
  Rig r;
  r.set(1, 1);
  r.board.dead = true;
  r.run(5000);
  TEST_ASSERT_FALSE(r.c.online());
  IS(1, r.c.antenna(1));  // Not "none": nobody knows.
  TEST_ASSERT_TRUE(r.c.inhibit(1));
  IS(Result::Offline, r.set(1, 2));
  r.board.dead = false;
  r.board.relays = 0;  // It lost its power.
  r.run(2000);
  TEST_ASSERT_TRUE(r.c.online());
  IS(0, r.c.antenna(1));
  TEST_ASSERT_TRUE(r.board.relays.none());  // Nothing is switched later by surprise.
}

void lost_answers() {
  Rig r;
  r.board.garble = 2;
  r.set(1, 1);
  IS(1, r.c.antenna(1));
  // The relays do it, but nobody hears of it: better assume it is connected.
  r.c.request(2, 2, r.now);
  r.run(5);
  r.board.deafAnswer = true;
  r.run(70);
  IS(2, r.c.antenna(2));
  TEST_ASSERT_FALSE(r.c.online());
}

// Random requests, PTT and failures: never two inputs of a switch on, never a
// change on a port that transmits.
void never_wrong(const Layout& l, std::vector<Module> m) {
  Rig r(0, l, m);
  std::mt19937 rnd(1);
  Relays before;
  int wrong = 0, changes = 0;
  r.board.changed = [&] {
    const Relays& is = r.board.relays;
    for (int p = 1; p <= l.ports; p++) {
      int on = 0;
      for (int a = 1; a <= l.antennas; a++) on += is[l.radioRelay(p, a) - 1];
      if (on > 1) wrong++;
      if (r.ptt[p - 1] && ((is ^ before) & l.allOf(p)).any()) wrong++;
    }
    for (int a = 1; a <= l.antennas; a++) {
      int on = 0;
      for (int p = 1; p <= l.ports; p++) on += is[l.antennaRelay(p, a) - 1];
      if (on > 1) wrong++;
    }
    changes += is != before;
    before = is;
  };
  for (int i = 0; i < 10000; i++) {
    if (rnd() % 3 == 0) r.ptt[rnd() % l.ports] ^= 1;
    if (rnd() % 50 == 0) r.board.garble = rnd() % 8;
    r.set(rnd() % l.ports + 1, rnd() % (l.antennas + 1), rnd() % 150);
  }
  IS(0, wrong);
  TEST_ASSERT_GREATER_THAN(500, changes);
}
void never_wrong_4x4() { never_wrong(L, {{1, 32}}); }
void never_wrong_4x6() { never_wrong(Layout(4, 6), {{1, 32}, {2, 16}}); }

void speaks_antenna_genius() {
  Rig r;
  r.s.antenna[1] = "Yagi 20-10";
  Genius g(r.c, r.s, "24:0A:C4:9A:3A:DC");
  auto ask = [&](const std::string& l) { return g.receive(l.data(), l.size(), r.now); };
  auto same = [](const char* want, const std::string& got) { TEST_ASSERT_EQUAL_STRING(want, got.c_str()); };
  same("R1|0|port 3 auto=0 source=MANUAL band=0 rxant=0 txant=0 tx=0 inhibit=1 name=Radio_3\n", ask("C1|port get 3\r"));
  same("R2|0|\n", ask("C2|sub port all\r"));
  g.changes();
  same("", ask("C3|port set 3 rxa"));  // In two parts.
  same("R3|0|\n", ask("nt=2 txant=2\r"));
  r.run(200);
  same("S0|port 3 auto=0 source=MANUAL band=0 rxant=2 txant=2 tx=0 inhibit=0 name=Radio_3\n", g.changes());
  same("", g.changes());
  same("R4|40|antenna in use on another port\n", ask("C4|port set 1 rxant=2 txant=2\r"));
  same("R5|20|no such port or antenna\n", ask("C5|port get 5\r"));
  same("R6|20|receive and transmit antenna have to be the same\n", ask("C6|port set 1 rxant=1 txant=3\r"));
  same("R7|20|this switch has no bands, only rxant and txant\n", ask("C7|port set 1 auto=1\r"));
  same("R8|10|unknown command\n", ask("C8|reboot\r"));
  same("", ask("nonsense\r"));
  TEST_ASSERT_TRUE(ask("C9|antenna list\r").find("R9|0|antenna 2 name=Yagi_20-10 tx=FFFF") != std::string::npos);
  same("R9|0|\n", ask("C9|band list\r"));

  // Who is it, and is it still there?
  same("AG ip=10.0.0.5 port=9007 v=1.0.0 serial=9A-3A-DC name=Antenna_Matrix ports=4 antennas=4 mode=master uptime=77",
       announcement(r.c, "10.0.0.5", "24:0A:C4:9A:3A:DC", 77));
  std::string info = ask("C1|info get\r");
  TEST_ASSERT_TRUE(info.find("R1|0|info v=1.0.0 date=20") == 0 && info.find(" serial=9A-3A-DC name=Antenna_Matrix ports=4 ") != std::string::npos);
  same("R2|0|\n", ask("C2|sub antenna\r"));
  same("", g.changes());
  r.s.antenna[0] = "Loop";
  same("S0|antenna reload\n", g.changes());
  same("", g.changes());
  same("R3|0|\n", ask("C3|sub relay\r"));
  same("R4|30|unknown subscription\n", ask("C4|sub weather\r"));
  TEST_ASSERT_FALSE(g.gone(r.now + 60000));
  ask("C5|keepalive enable\r");
  TEST_ASSERT_FALSE(g.gone(r.now + 5000));
  TEST_ASSERT_TRUE(g.gone(r.now + 5001));
}

void speaks_mqtt() {
  Rig r;
  r.s.mqttTopic = "shack/ant";
  Mqtt m(r.c, r.s);
  auto said = [&] {
    std::string all;
    for (const Message& x : m.changes()) all += x.topic.substr(10) + "=" + x.payload + (x.retain ? " " : "! ");
    return all;
  };
  auto same = [](const char* want, const std::string& got) { TEST_ASSERT_EQUAL_STRING(want, got.c_str()); };
  same("shack/ant/+/set", m.commands());
  const char* all = "online=1 relays=1 1/state=0 1/ptt=0 1/inhibit=1 2/state=0 2/ptt=0 2/inhibit=1 "
                    "3/state=0 3/ptt=0 3/inhibit=1 4/state=0 4/ptt=0 4/inhibit=1 ";
  same(all, said());
  same("", said());
  m.connected();
  same(all, said());
  m.receive("shack/ant/2/set", "3", false, r.now);
  r.run(200);
  same("2/state=3 2/inhibit=0 ", said());
  // Refused: the reason, and the position again.
  m.receive("shack/ant/1/set", "3", false, r.now);
  same("error=port 1: antenna in use on another port! 1/state=0 ", said());
  m.receive("shack/ant/9/set", "1", false, r.now);
  m.receive("shack/ant/1/set", "", false, r.now);
  m.receive("shack/ant/1/set", "12", false, r.now);
  r.run(200);
  same("error=port 9: no such port or antenna! error=port 1: no such port or antenna! "
       "error=port 1: no such port or antenna! 1/state=0 ", said());
  // A stored command, and topics that are none of its own.
  m.receive("shack/ant/1/set", "1", true, r.now);
  m.receive("shack/ant/1/state", "1", false, r.now);
  m.receive("other/ant/1/set", "1", false, r.now);
  r.run(200);
  same("", said());
  r.ptt[1] = true;
  r.run(2);
  same("2/ptt=1 ", said());
}

void before_the_relays_answer() {
  Board board;
  board.dead = true;
  ModbusRelays modbus(board, board.modules);
  Controller c(modbus, L);
  Settings settings;
  Mqtt m(c, settings);
  c.tick(0);
  for (const Message& x : m.changes()) TEST_ASSERT_TRUE(x.topic.find("state") == std::string::npos);
  // Antenna Genius programs can connect, and learn the positions later.
  Genius g(c, settings, "");
  auto ask = [&](const std::string& l) { return g.receive(l.data(), l.size(), 0); };
  TEST_ASSERT_EQUAL_STRING("R1|42|the relay board does not answer\n", ask("C1|port get 1\r").c_str());
  TEST_ASSERT_EQUAL_STRING("R2|42|the relay board does not answer\n", ask("C2|port set 1 rxant=1\r").c_str());
  ask("C3|sub port 1\r");
  TEST_ASSERT_EQUAL_STRING("S0|port 1 auto=0 source=MANUAL band=0 tx=0 inhibit=1 name=Radio_1\n", g.changes().c_str());
  board.dead = false;
  for (int t = 1; t < 5000; t++) c.tick(t);
  TEST_ASSERT_EQUAL_STRING("S0|port 1 auto=0 source=MANUAL band=0 rxant=0 txant=0 tx=0 inhibit=1 name=Radio_1\n", g.changes().c_str());
}

void wifi_and_setup_network() {
  using Do = Join::Do;
  auto count = [](Join& j, bool up, bool guests, uint32_t& now, uint32_t ms, Do what) {
    int n = 0;
    for (; ms; ms -= 100, now += 100) n += j.tick(up, guests, now) == what;
    return n;
  };
  uint32_t now = 0xFFFFF000;
  Join wrong;  // A wrong password: the setup network opens once, tries go on.
  IS(2, count(wrong, false, false, now, 39900, Do::Try));
  IS(1, count(wrong, false, false, now, 1000, Do::OpenSetup));
  IS(0, count(wrong, false, false, now, 60000, Do::OpenSetup));
  IS(4, count(wrong, false, false, now, 60000, Do::Try));
  IS(0, count(wrong, false, true, now, 280000, Do::Try));  // Not while somebody types.
  IS(1, count(wrong, true, false, now, 10000, Do::CloseSetup));
  Join good;  // Joined once, then the router is away for an hour.
  IS(0, count(good, true, false, now, 60000, Do::OpenSetup));
  IS(1, count(good, false, false, now, 16000, Do::Try));
  IS(0, count(good, false, false, now, 3600000, Do::OpenSetup));
}

void tells_how_it_is() {
  Rig r;
  Info i;
  i.network = "connected";
  i.ssid = "A \"home\"";
  i.signal = -61;
  i.mqtt = "connected";
  r.board.dead = true;
  r.run(1);
  r.modbus.write(0);
  TEST_ASSERT_EQUAL_STRING("module 1: no answer", r.modbus.traffic().error.c_str());
  r.board.dead = false;
  r.board.garble = 1;
  r.modbus.write(0);
  TEST_ASSERT_EQUAL_STRING("module 1: wrong answer", r.modbus.traffic().error.c_str());
  IS(2, r.modbus.traffic().failed);
  r.modbus.write(0);
  TEST_ASSERT_EQUAL_STRING("", r.modbus.traffic().error.c_str());
  IS(2, r.modbus.traffic().failed);

  Web w(r.c, r.s, [](bool) {});
  w.info = [&] { return i.items(r.modbus.traffic()); };
  std::string s = w.answer("GET /status HTTP/1.1\r\n\r\n", r.now);
  TEST_ASSERT_TRUE(s.find("\"wifi_name\":\"A \\\"home\\\"\",\"wifi_signal\":-61") != std::string::npos);

  r.s.mqttTopic = "ant";
  Mqtt m(r.c, r.s);
  auto count = [&] {
    int n = 0;
    for (const Message& x : m.changes()) n += x.topic.compare(0, 9, "ant/info/") == 0 && x.retain;
    return n;
  };
  TEST_ASSERT_TRUE(m.due(r.now));
  m.inform(w.info(), r.now);
  IS(int(w.info().size()) - 1, count());  // Without the state of MQTT itself.
  TEST_ASSERT_FALSE(m.due(r.now + 29999));
  TEST_ASSERT_TRUE(m.due(r.now + 30000));
  i.signal = -70;
  m.inform(w.info(), r.now);
  IS(1, count());  // Only what changed.
  m.connected();
  TEST_ASSERT_TRUE(m.due(r.now));

  // The JSON comes with every change, and is the same as over HTTP.
  std::string json;
  auto jsons = [&] {
    int n = 0;
    for (const Message& x : m.changes())
      if (x.topic == "ant/json" && x.retain) n++, json = x.payload;
    return n;
  };
  m.json = [&] { return w.status(); };
  IS(1, jsons());
  IS(0, jsons());
  r.c.request(2, 3, r.now);
  for (int t = 0; t < 200; t++) r.run(1), jsons();
  TEST_ASSERT_EQUAL_STRING(w.status().c_str(), json.c_str());
  TEST_ASSERT_TRUE(json.find("\"2\":3") != std::string::npos);
  // The largest one fits into the buffer of the MQTT client.
  Rig big(0, Layout(8, 8), {{1, 64}, {2, 64}});
  for (auto& n : big.s.radio) n = std::string(24, '"');
  for (auto& n : big.s.antenna) n = std::string(24, '"');
  Web wide(big.c, big.s, [](bool) {});
  wide.info = w.info;
  TEST_ASSERT_LESS_THAN(2500, wide.status().size());
}

void shows_up_in_home_assistant() {
  Rig r;
  r.s.mqttTopic = "shack/ant";
  r.s.antenna[0] = "20m \"Yagi\" ";
  std::vector<Item> info = {{"mac", "24:0A:C4:9A:3A:DC", false}, {"ip", "10.0.0.5", false}, {"wifi_name", "x", false}};
  Mqtt m(r.c, r.s);
  auto sent = [&](bool empty) {
    m.refresh();
    m.inform(info, r.now);
    int n = 0;
    for (const Message& x : m.changes()) n += x.topic.compare(0, 14, "homeassistant/") == 0 && x.retain && x.payload.empty() == empty;
    return n;
  };
  IS(0, sent(false));  // Only if it is wanted.
  r.s.homeAssistant = true;
  IS(12, sent(false));  // 4 radios with PTT, and 4 about the controller.
  IS(0, sent(false));
  r.s.radio[1] = "FTX-1";
  IS(2, sent(false));
  r.s.homeAssistant = false;
  IS(12, sent(true));
  IS(0, sent(true));
  auto all = homeAssistant(r.c, r.s, "shack/ant", info);
  std::string one = all["homeassistant/select/antenna_matrix_240AC49A3ADC/port2/config"];
  TEST_ASSERT_TRUE(one.find("\"command_topic\":\"shack/ant/2/set\",\"options\":[\"0: none\",\"1: 20m \\\"Yagi\\\"\",") != std::string::npos);
  Rig big(0, Layout(8, 8), {{1, 64}, {2, 64}});
  for (auto& n : big.s.antenna) n = std::string(24, '"');
  for (auto& [topic, payload] : homeAssistant(big.c, big.s, std::string(60, 't'), info)) TEST_ASSERT_LESS_THAN(3000, payload.size() + topic.size());
}

void serial_commands() {
  Console c;
  std::string echo;
  auto type = [&](const std::string& s) {
    int lines = 0;
    echo.clear();
    for (char x : s) lines += c.feed(x, echo);
    return lines;
  };
  Settings s;
  IS(1, type("wifi \"My home\" \"pass \\\"word\"\r\n"));
  TEST_ASSERT_EQUAL_STRING("wifi \"My home\" ***** *******\r\n", echo.c_str());
  TEST_ASSERT_EQUAL_STRING("", setWifi(words(c.line), s).c_str());
  TEST_ASSERT_EQUAL_STRING("My home", s.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("pass \"word", s.wifiPassword.c_str());
  // Correcting, and an open network.
  IS(1, type("wifi \xC3\xA4\x7Fgust\b \n"));
  TEST_ASSERT_EQUAL_STRING("", setWifi(words(c.line), s).c_str());
  TEST_ASSERT_EQUAL_STRING("gus", s.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", s.wifiPassword.c_str());
  for (const char* wrong : {"wifi", "wifi My home password", "wifi home short", "wifi \"\" password"})
    TEST_ASSERT_FALSE(setWifi(words(wrong), s).empty());
  TEST_ASSERT_EQUAL_STRING("gus", s.ssid.c_str());
  IS(2, type("\n\n"));
  IS(0, words(c.line).size());
  type(std::string(1000, 'x'));
  IS(250, c.line.size());
}

void web_api() {
  Rig r;
  int saved = 0;
  Web w(r.c, r.s, [&](bool restart) { saved += restart ? 10 : 1; });
  auto ask = [&](const std::string& q) { return w.answer(q, r.now); };
  auto post = [&](const char* path, const std::string& form, const char* more = "") {
    return ask(std::string("POST ") + path + " HTTP/1.1\r\nHost: sw\r\nContent-Length: " + std::to_string(form.size()) +
               "\r\n" + more + "\r\n" + form);
  };
  auto has = [](const char* what, const std::string& in) {
    TEST_ASSERT_TRUE_MESSAGE(in.find(what) != std::string::npos, in.c_str());
  };
  TEST_ASSERT_TRUE(ask("GET / HTTP/1.1\r\nHos").empty());
  TEST_ASSERT_TRUE(ask("POST /set HTTP/1.1\r\nContent-Length: 9\r\n\r\nport").empty());
  has("202", post("/set", "port=2&antenna=3"));
  r.run(200);
  has("\"ports\":{\"1\":0,\"2\":3,\"3\":0,\"4\":0},\"ptt\":[false", ask("GET /status HTTP/1.1\r\n\r\n"));
  has("409", post("/set", "port=1&antenna=3"));
  has("400", post("/set", "port=1"));
  has("403", post("/set", "port=1&antenna=1", "Origin: http://evil.example\r\n"));
  has("403", post("/set", "port=1&antenna=1", "Origin: null\r\nSec-Fetch-Site: cross-site\r\n"));
  has("202", post("/set", "port=1&antenna=1", "Origin: http://sw\r\n"));
  // Behind a proxy.
  has("202", post("/set", "port=1&antenna=1", "Origin: https://sw\r\n"));
  has("202", post("/set", "port=1&antenna=1", "Origin: https://ham.example\r\nX-Forwarded-Host: ham.example\r\n"));
  has("202", post("/set", "port=1&antenna=1", "Origin: https://ham.example\r\nSec-Fetch-Site: same-origin\r\n"));
  has("relay 33 is needed", post("/settings", "antenna_count=6"));
  IS(0, saved);
  has("MQTT broker", post("/settings", "mqtt=192.168.1.10"));
  has("Wi-Fi password: 8", post("/settings", "wifi_password=kurz"));
  has("Wi-Fi name", post("/settings", "ssid=" + std::string(33, 'x')));
  has("MQTT topic", post("/settings", "mqtt_topic=a/%23"));
  IS(0, saved);
  has("200", post("/settings", "inhibit_low=1&mqtt=mqtt://x:1883&mqtt_password=auchgeheim&radio1=FT%22X%2B&receivers=8&wifi_password=ganzgeheim&password=abc"));
  IS(1, saved);
  has("401", ask("GET /status HTTP/1.1\r\n\r\n"));
  has("\"FT\\\"X+\"", ask("GET /status HTTP/1.1\r\nAuthorization: Basic YWRtaW46YWJj\r\n\r\n"));
  std::string s = ask("GET /settings HTTP/1.1\r\nauthorization: Basic YWRtaW46YWJj\r\n\r\n");
  has("\"receivers\":8", s);
  has("\"inhibit_low\":1", s);
  has("\"mqtt\":\"mqtt://x:1883\"", s);
  TEST_ASSERT_TRUE(s.find("geheim") == std::string::npos);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(frames_as_in_the_manual);
  RUN_TEST(relay_numbers_as_in_the_guide);
  RUN_TEST(other_wirings);
  RUN_TEST(switches_and_opens_first);
  RUN_TEST(one_radio_per_antenna);
  RUN_TEST(not_under_power);
  RUN_TEST(ptt_in_the_middle);
  RUN_TEST(receiver_stays_off_while_any_radio_transmits);
  RUN_TEST(restart_leaves_the_relays_alone);
  RUN_TEST(cleans_up_what_is_no_path);
  RUN_TEST(board_goes_away_and_comes_back);
  RUN_TEST(lost_answers);
  RUN_TEST(never_wrong_4x4);
  RUN_TEST(never_wrong_4x6);
  RUN_TEST(speaks_antenna_genius);
  RUN_TEST(speaks_mqtt);
  RUN_TEST(before_the_relays_answer);
  RUN_TEST(wifi_and_setup_network);
  RUN_TEST(tells_how_it_is);
  RUN_TEST(shows_up_in_home_assistant);
  RUN_TEST(serial_commands);
  RUN_TEST(web_api);
  return UNITY_END();
}
