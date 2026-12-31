# Antenna matrix

An antenna switch for several radios and several antennas, built from
off-the-shelf parts: small remote coax switches, a Modbus relay module and an
ESP32. Every radio can go to every antenna, but an antenna never to two radios.

It speaks the network protocol of the 4O3A Antenna Genius as far as it fits, so
[ShackHub](https://github.com/Fun4Hams/ShackHub) can control it, and it has a
web page of its own.

![The web page: radios against antennas](docs/images/web-page.png)

> **Status:** the software is tested on a computer with a simulated relay
> module. It has not run on real hardware yet. Nothing here has been tested
> with RF.

- **[Wiring](docs/WIRING.md):** parts, relay numbers, the two protections that
  belong in hardware, and what to measure before you connect a radio.
- **[Protocol](docs/PROTOCOL.md):** Antenna Genius commands, HTTP, ShackHub.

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
project for the Waveshare ESP32-S3-ETH-8DI-8DO, with or without PoE.

```sh
pio run -e wifi -t upload        # Wi-Fi
pio run -e ethernet -t upload    # or Ethernet
```

1. Without a known Wi-Fi the controller opens its own: name and password are
   both `antenna-matrix`. Connect to it and open <http://192.168.4.1>.
2. Under **Settings**, enter your Wi-Fi, a password for the page, and the names
   of the radios and antennas. Then **Save and restart**.
3. Open <http://antenna-matrix.local>.

To start over, hold the BOOT button for five seconds while it runs. That
forgets the Wi-Fi and the password.

The password protects the web page only. As with an Antenna Genius, everyone
in your network can switch antennas on port 9007, so don't open it to the
internet.

## Other sizes and other relays

Radios, antennas and relay modules are set on the web page. For 4 radios on 6
antennas you need four 1x6 and six 1x4 switches, which is 48 relays: enter
`1:32, 2:16` for a module with 32 relays at address 1 and one with 16 at
address 2.

Modules that offer their relays as Modbus coils from 0, at 9600 baud, work
without changes. For any other kind, write a class with the two functions of
`RelayBoard` in [lib/matrix/modbus.h](lib/matrix/modbus.h) and create it in
`setup()`. The pins of another ESP32 board are at the top of
[src/main.cpp](src/main.cpp).

## Try it without hardware

```sh
pio test -e native
g++ -std=c++17 -Ilib/matrix sim/main.cpp lib/matrix/*.cpp -o matrix-sim
./matrix-sim                     # http://localhost:8080, port 9007 for ShackHub
```

## License

[GPL-3.0-or-later](LICENSE), like ShackHub. No warranty: a wrong connection
can destroy a radio or a receiver. Check yours before you transmit.
