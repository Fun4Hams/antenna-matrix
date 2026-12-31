// SPDX-License-Identifier: GPL-3.0-or-later
// The controller on a computer, with a simulated relay board, to try it with
// ShackHub: `g++ -std=c++17 -Ilib/matrix sim/main.cpp lib/matrix/*.cpp -o sim/matrix-sim`,
// then `sim/matrix-sim [genius port] [web port] [radios] [antennas] [modules]`.
// With `-DWITH_MQTT -lmosquitto` also over MQTT: MQTT_HOST=localhost, topic
// `antenna-matrix`, and with HOME_ASSISTANT=1 also for Home Assistant.
// On stdin: `ptt 1 on`, `ptt 1 off`, `board off`, `board on`.
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>

#include "board.h"
#include "genius.h"
#include "mqtt.h"
#include "web.h"
#ifdef WITH_MQTT
#include <mosquitto.h>
#endif

using namespace matrix;

static int serve(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 8)) {
    perror("listen");
    exit(1);
  }
  fcntl(s, F_SETFL, O_NONBLOCK);
  return s;
}

int main(int argc, char** argv) {
  signal(SIGPIPE, SIG_IGN);
  int genius = serve(argc > 1 ? atoi(argv[1]) : GENIUS_PORT), http = serve(argc > 2 ? atoi(argv[2]) : 8080);
  auto start = std::chrono::steady_clock::now();
  auto now = [&] {
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
  };
  Settings settings;
  if (argc > 5) {
    settings.wiring.ports = atoi(argv[3]);
    settings.wiring.antennas = atoi(argv[4]);
    settings.wiring.modules = argv[5];
  }
  Layout layout(1, 1);
  Board board;
  std::string wrong = understand(settings.wiring, layout, board.modules);
  if (!wrong.empty()) {
    puts(wrong.c_str());
    return 1;
  }
  Relays before;
  board.changed = [&] {
    if (board.relays == before) return;
    printf("%6u relays:", now());
    for (int i = 0; i < MOST_RELAYS; i++)
      if (board.relays[i]) printf(" %d", i + 1);
    puts(board.relays.any() ? "" : " none");
    fflush(stdout);
    before = board.relays;
  };
  ModbusRelays relays(board, board.modules);
  Controller controller(relays, layout);
  Mqtt* informs = nullptr;
  Web web(controller, settings, [&](bool) {
    puts("settings saved");
    if (informs) informs->refresh();
  });
  std::map<int, std::unique_ptr<Genius>> radios;
  // What a computer doesn't have is made up.
  Info info;
  info.network = "connected";
  info.ssid = "Shack";
  info.channel = 6;
  info.ip = "192.168.1.60";
  info.mac = "24:0A:C4:00:00:01";
  info.mqtt = "off";
  info.start = "power on";
  info.built = __DATE__ " " __TIME__;
  web.info = [&] {
    info.signal = -58 - int(now() / 1000 % 5);
    info.programs = radios.size();
    info.uptime = now() / 1000;
    info.memory = 182000;
    return info.items(relays.traffic());
  };
#ifdef WITH_MQTT
  settings.homeAssistant = getenv("HOME_ASSISTANT") != nullptr;
  Mqtt mqtt(controller, settings);
  informs = &mqtt;
  mqtt.json = [&] { return web.status(); };
  struct Context {
    Mqtt& mqtt;
    decltype(now)& clock;
    bool up = false;
  } context{mqtt, now};
  mosquitto_lib_init();
  mosquitto* mq = mosquitto_new(nullptr, true, &context);
  mosquitto_will_set(mq, mqtt.will().c_str(), 1, "0", 1, true);
  mosquitto_connect_callback_set(mq, [](mosquitto* mq, void* p, int rc) {
    Context& c = *static_cast<Context*>(p);
    if (rc) return;
    mosquitto_subscribe(mq, nullptr, c.mqtt.commands().c_str(), 1);
    c.mqtt.connected();
    c.up = true;
  });
  mosquitto_disconnect_callback_set(mq, [](mosquitto*, void* p, int) { static_cast<Context*>(p)->up = false; });
  mosquitto_message_callback_set(mq, [](mosquitto*, void* p, const mosquitto_message* m) {
    Context& c = *static_cast<Context*>(p);
    c.mqtt.receive(m->topic, std::string((const char*)m->payload, m->payloadlen), m->retain, c.clock());
  });
  const char* host = getenv("MQTT_HOST");
  const char* port = getenv("MQTT_PORT");
  if (host && mosquitto_connect(mq, host, port ? atoi(port) : 1883, 15)) puts("cannot connect to the MQTT broker");
#endif
  std::map<int, std::string> pages;
  bool ptt[MOST_PORTS] = {}, input = true;
  auto send = [](int fd, const std::string& s) { return s.empty() || write(fd, s.data(), s.size()) == ssize_t(s.size()); };
  for (;;) {
    for (int i = 0; i < controller.ports(); i++) controller.ptt(i + 1, ptt[i], now());
    controller.tick(now());
#ifdef WITH_MQTT
    if (host && mosquitto_loop(mq, 0, 1) == MOSQ_ERR_CONN_LOST) mosquitto_reconnect(mq);
    if (host) info.mqtt = context.up ? "connected" : "broker not reachable";
    if (context.up && mqtt.due(now())) mqtt.inform(web.info(), now());
    if (context.up)
      for (const Message& m : mqtt.changes())
        mosquitto_publish(mq, nullptr, m.topic.c_str(), m.payload.size(), m.payload.data(), 1, m.retain);
#endif
    int fd = accept(genius, nullptr, nullptr);
    if (fd >= 0) {
      radios[fd] = std::make_unique<Genius>(controller, settings, "24:0A:C4:00:00:01");
      send(fd, Genius::hello());
    }
    if ((fd = accept(http, nullptr, nullptr)) >= 0) pages[fd];
    char data[512];
    for (auto it = radios.begin(); it != radios.end();) {
      ssize_t n = recv(it->first, data, sizeof data, MSG_DONTWAIT);
      bool ok = n != 0 && !it->second->gone(now());
      if (n > 0) ok = send(it->first, it->second->receive(data, n, now()));
      ok = ok && send(it->first, it->second->changes());
      if (!ok) close(it->first);
      it = ok ? std::next(it) : radios.erase(it);
    }
    for (auto it = pages.begin(); it != pages.end();) {
      ssize_t n = recv(it->first, data, sizeof data, MSG_DONTWAIT);
      if (n > 0) it->second.append(data, n);
      std::string a = n > 0 ? web.answer(it->second, now()) : "";
      send(it->first, a);
      bool done = n == 0 || !a.empty();
      if (done) close(it->first);
      it = done ? pages.erase(it) : std::next(it);
    }
    pollfd in{0, POLLIN, 0};
    if (input && poll(&in, 1, 0) > 0) {
      char what[8], which[8], state[8] = "";
      if (!fgets(data, sizeof data, stdin)) input = false;
      else if (sscanf(data, "%7s %7s %7s", what, which, state) >= 2) {
        int port = atoi(which);
        if (!strcmp(what, "ptt") && port >= 1 && port <= MOST_PORTS) ptt[port - 1] = !strcmp(state, "on");
        if (!strcmp(what, "board")) board.dead = !strcmp(which, "off");
      }
    }
    usleep(1000);
  }
}
