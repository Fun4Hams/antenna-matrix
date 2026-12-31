# Wiring

This describes 4 radios on 4 antennas. Nothing of it has been built yet, so
please check everything against your parts.

## Parts

| Part | Number | Notes |
|---|---|---|
| AT-14 remote coax switch, 1x4 | 8 | one per antenna, one per radio |
| [Waveshare Modbus RTU Relay 32CH](https://www.waveshare.com/wiki/Modbus_RTU_Relay_32CH) | 1 | address 1, 9600 baud |
| ESP32 (WROOM) or ESP32-S3 devkit | 1 | any with 4 MB flash or more. Or a [Waveshare ESP32-S3-ETH-8DI-8DO](#waveshare-esp32-s3-eth-8di-8do), which has the next three parts built in |
| RS485 converter for 3.3 V | 1 | such as a MAX3485 module; one with 5 V outputs damages the ESP32 |
| Optocoupler with resistor | 1 per transmitter | for its PTT line |
| Transistor or optocoupler | 1 per transmitter | only for a TX inhibit |
| Relay with a normally closed contact | 1 per receiver | see [Receivers](#receivers) |
| Short coax cables | 16 | between the switches |
| Power supply | 1 | the relay module takes 7 to 36 V; check what your switches need. The devkit needs 5 V, for example from a step-down converter |

Wi-Fi is the default because a network cable is one more way for a lightning
strike into the house. It does not replace lightning protection: the coax and
the power supply remain. Ground and disconnect as you would without this switch.

## Coax

```
Antenna 1 ── [switch A1] ──┬── [switch R1] ── Radio 1
                           ├── [switch R2] ── Radio 2
                           ├── [switch R3] ── Radio 3
                           └── [switch R4] ── Radio 4
(the same for antennas 2 to 4: 16 cables)
```

The common connector of each switch goes to the antenna or the radio. Input
*r* of antenna switch *a* goes to input *a* of radio switch *r*.

## ESP32

| | ESP32 devkit | ESP32-S3 devkit |
|---|---|---|
| RS485 converter: DI (data to send) | 17 | 17 |
| RS485 converter: RO (received data) | 16 | 18 |
| RS485 converter: DE and RE together | 22 | 21 |
| PTT of radio 1 to 8 | 32, 33, 25, 26, 27, 14, 13, 4 | 4, 5, 6, 7, 8, 9, 15, 16 |
| TX inhibit of radio 1 to 8 | 21, 19, 18, 23 (radio 1 to 4 only) | 1, 2, 39, 40, 41, 42, 47, 14 |
| W5500 (Ethernet builds): CS, MOSI, SCK, MISO, INT | 5, 23, 18, 19, 34 | 10, 11, 12, 13, 14 |

With Ethernet, the pins of the W5500 are not there for TX inhibit: only radio 1
has it on the ESP32, radios 1 to 7 on the ESP32-S3.

A converter without DE and RE finds the direction by itself; leave that pin
open. Connect A and B to A and B of the relay module, and the grounds as its
wiki says. More relay modules go on the same two wires, each with an address
of its own. All of them have to be set to 9600 baud.

The pins are in [src/board.h](../src/board.h).

### Waveshare ESP32-S3-ETH-8DI-8DO

[This board](https://www.waveshare.com/wiki/ESP32-S3-POE-ETH-8DI-8DO), with or
without PoE, already has the RS485 converter, optocouplers for PTT and outputs
for the TX inhibit. It runs on the 7 to 36 V of the relay module. It needs its
own build, `waveshare-8di-8do`, because the pins differ from a devkit.

| Terminal | Use |
|---|---|
| RS485 A, B | A and B of the relay module; if it doesn't answer, try the 120 Ω jumper |
| DI1 to DI8 | PTT of radio 1 to 8, wired as the board's wiki shows |
| DO1 to DO8 | TX inhibit of radio 1 to 8, they switch to ground |
| Ethernet | leave it empty with the Wi-Fi build |

Sources disagree on whether its outputs are on with a high or a low level. Check
it before you use them: DO1 has to conduct while radio 1 has no antenna, and to
let go when it gets one. If it is the other way round, tick **TX inhibit outputs
inverted**.

## Relays

| | input 1 | input 2 | input 3 | input 4 |
|---|---|---|---|---|
| Switch of antenna 1 | 1 | 2 | 3 | 4 |
| Switch of antenna 2 | 5 | 6 | 7 | 8 |
| Switch of antenna 3 | 9 | 10 | 11 | 12 |
| Switch of antenna 4 | 13 | 14 | 15 | 16 |
| Switch of radio 1 | 17 | 18 | 19 | 20 |
| Switch of radio 2 | 21 | 22 | 23 | 24 |
| Switch of radio 3 | 25 | 26 | 27 | 28 |
| Switch of radio 4 | 29 | 30 | 31 | 32 |

Radio 2 on antenna 3 is relays 10 and 23. With other sizes the order is the
same: all antenna switches with one relay per radio, then all radio switches
with one relay per antenna. If you wire it in another order, enter the first
relay of each switch in the settings.

## One input per switch

Don't connect the relays of a switch side by side. Chain them, so that only
one input can get power, whatever the software does:

```
+V ── COM 1   NO 1 ── input 1
      NC 1 ── COM 2   NO 2 ── input 2
              NC 2 ── COM 3   NO 3 ── input 3
                      NC 3 ── COM 4   NO 4 ── input 4
```

Two inputs of an antenna switch on at once would connect two radios.

## PTT

Never connect a radio directly to a pin of the ESP32: it takes 3.3 V at most.

- **PTT inputs:** the PTT output of the radio switches the LED of an
  optocoupler, whose transistor pulls the pin to ground. A pull-up is in the
  ESP32. Low means that the radio transmits; if yours is the other way round,
  tick **PTT input inverted**.
- **TX inhibit outputs** of a devkit: high (3.3 V, or low if **TX inhibit
  outputs inverted** is ticked) while a radio must not transmit, because
  it has no antenna or is being switched. A transistor or an optocoupler makes
  a contact of it for the TX inhibit input of the radio or amplifier, if it has
  one. While the ESP32 starts or has no power, there is no inhibit.

Without a PTT line the controller can't know that a radio transmits, and
switches under power. A broken PTT wire looks the same as "not transmitting".

## Receivers

More than about -5 dBm destroys a HackRF, and 100 W are +50 dBm. Software is
too slow and not safe enough here. So run the power of the receiver's **radio
switch** (+V of its chain) through a normally closed contact of a relay that
the PTT lines of all transmitters open directly, without the ESP32. Use
diodes, so that the PTT lines don't key each other.

The relay needs some milliseconds. Set a transmit delay in the radio that is
longer, and check it.

Tick **receiver only** for that port too. This is a second safeguard, not a
replacement for the relay.

## Before you connect a radio

Datasheets for these switches are thin. Measure:

1. **Voltage and current** of an input. The relay contacts are rated for 10 A.
2. **Inputs that are off:** open or grounded? A
   [seller](https://www.ebay.com/itm/116466898034) says that they are grounded
   without power. Check it also while another input is on.
3. **Isolation** from every radio to every other one, on your highest band and
   in every position, with all cables. For a HackRF next to 100 W it has to be
   well over 55 dB.
4. **SWR** through both switches on all bands.
5. **Order:** press PTT with the receiver's port open and nothing connected to
   it, and check with an oscilloscope that its switch lets go before RF
   appears.

Two antennas close together can also couple more power into a receiver than it
survives, even if the switch is perfect.
