# Antenna matrix

An antenna switch for several radios and several antennas, built from
off-the-shelf parts: small remote coax switches, a Modbus relay module and any
ESP32 or ESP32-S3 devkit with an RS485 converter. Every radio can go to every antenna, but an antenna never to two radios.

It speaks the network protocol of the 4O3A Antenna Genius as far as it fits, so
[ShackHub](https://github.com/Fun4Hams/ShackHub) can control it. It also speaks
MQTT, also for Home Assistant, and has a web page of its own.

![The web page: radios against antennas](docs/images/web-page.png)

> **Status:** the software is tested on a computer with a simulated relay
> module. On an ESP32 devkit the Wi-Fi and the web page have been tried, but no
> relay module yet. Nothing here has been tested with RF.

- **[Wiring](docs/WIRING.md):** parts, relay numbers, the two protections that
  belong in hardware, and what to measure before you connect a radio.
- **[Protocol](docs/PROTOCOL.md):** Antenna Genius commands, MQTT, HTTP, ShackHub.

## What it does

- Up to 8 radios and 8 antennas. 4 on 4 with AT-14 switches (1x4) is the
  default. With AT-16 (1x6) switches up to 6 on 6 is possible.
- One or more relay modules on one RS485 bus.
- The old path opens before the new one closes.
- Nothing is switched while that radio transmits (PTT input), and a port marked
  as a receiver gets no antenna while any radio transmits.
- An output for each radio can block its transmitter while it has no antenna.
- The relays are read back every second. If the relay module does not answer,
  nothing is switched and all transmit blocks are on.
- A restart of the ESP32 leaves the relays as they are.

## Install

You need [PlatformIO](https://platformio.org). The firmware is an Arduino
project and fits into 4 MB of flash.

```sh
pio run -e esp32 -t upload       # ESP32 devkit (WROOM)
pio run -e esp32s3 -t upload     # ESP32-S3 devkit
pio run -e waveshare-8di-8do -t upload   # Waveshare ESP32-S3-(POE-)ETH-8DI-8DO
```

`esp32-ethernet`, `esp32s3-ethernet` and `waveshare-8di-8do-ethernet` use
Ethernet (W5500) instead of Wi-Fi.

1. Without a known Wi-Fi the controller opens its own: name and password are
   both `antenna-matrix`. Connect to it and open <http://192.168.4.1>.
2. Under **Settings**, enter your Wi-Fi, a password for the page, and the names
   of the radios and antennas. Then **Save and restart**.
3. Open <http://antenna-matrix.local>.

If the controller can't join your Wi-Fi within 40 seconds after it starts, it
opens its own network `antenna-matrix` again, and its page says what went
wrong. The ESP32 only knows 2.4 GHz networks.

To start over, hold the BOOT button for five to fifteen seconds while it runs,
then let go. That forgets the Wi-Fi and the password.

The serial port (`pio device monitor`, 115200 baud) shows the start, each try
to join the Wi-Fi with the reason if it fails, and the address. It also takes
commands:

| Command | |
|---|---|
| `wifi "My home" "my password"` | joins this Wi-Fi after a restart; quotes are only needed for spaces |
| `scan` | the Wi-Fi networks around, with their signal |
| `status` | Wi-Fi signal, MQTT, Modbus and where the radios are |
| `forget` | forgets the Wi-Fi and the password of the page |
| `restart` | the relays stay as they are |

The password protects the web page only. As with an Antenna Genius, everyone
in your network can switch antennas on port 9007, and over MQTT everyone your
broker lets in. Don't open either to the internet.

## Other sizes and other relays

Radios, antennas and relay modules are set on the web page. For 4 radios on 6
antennas you need four 1x6 and six 1x4 switches, which is 48 relays: enter
`1:32, 2:16` for a module with 32 relays at address 1 and one with 16 at
address 2.

Modules that offer their relays as Modbus coils from 0, at 9600 baud, work
without changes. For any other kind, write a class with the two functions of
`RelayBoard` in [lib/matrix/modbus.h](lib/matrix/modbus.h) and create it in
`setup()`. The pins are in [src/board.h](src/board.h): change
them there for another board or a PCB of your own.

## Try it without hardware

```sh
pio test -e native
g++ -std=c++17 -Ilib/matrix sim/main.cpp lib/matrix/*.cpp -o matrix-sim
./matrix-sim                     # http://localhost:8080, port 9007 for ShackHub
```

[sim/main.cpp](sim/main.cpp) says how to build it with MQTT.

## License

[GPL-3.0-or-later](LICENSE), like ShackHub. No warranty: a wrong connection
can destroy a radio or a receiver. Check yours before you transmit.
