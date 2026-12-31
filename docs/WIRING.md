# Wiring

This describes 4 radios on 4 antennas. Nothing of it has been built yet, so
please check everything against your parts.

## Parts

| Part | Number | Notes |
|---|---|---|
| AT-14 remote coax switch, 1x4 | 8 | one per antenna, one per radio |
| [Waveshare Modbus RTU Relay 32CH](https://www.waveshare.com/wiki/Modbus_RTU_Relay_32CH) | 1 | address 1, 9600 baud |
| [Waveshare ESP32-S3-ETH-8DI-8DO](https://www.waveshare.com/wiki/ESP32-S3-POE-ETH-8DI-8DO), with or without PoE | 1 | with a Wi-Fi antenna |
| Relay with a normally closed contact | 1 per receiver | see [Receivers](#receivers) |
| Short coax cables | 16 | between the switches |
| Power supply for the switches and both boards | 1 | both boards take 7 to 36 V; check what your switches need |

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

- **Inputs DI1 to DI8:** the PTT output of radios 1 to 8. A radio transmits
  while current flows through its input. If yours is the other way round, tick
  **PTT input inverted**. Follow the board's wiki for the wiring.
- **Outputs DO1 to DO8:** conduct while a radio must not transmit, because it
  has no antenna or is being switched. Connect them to the TX inhibit input of
  the radio or amplifier, if it has one.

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
