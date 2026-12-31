# Protocol

## Antenna Genius, TCP port 9007

The [protocol of the 4O3A Antenna Genius](https://github.com/4o3a/genius-api-docs/wiki/Antenna-Genius-API),
with these commands. Radios are ports 1 to 8, antenna 0 is none.

| Command | |
|---|---|
| `antenna list` | the names, with `_` for spaces |
| `port get <port>` | where a port is |
| `port set <port> rxant=<n> txant=<n>` | connects it; one of the two is enough, both have to be the same |
| `sub port <port\|all>`, `unsub port …` | a status message for every change |
| `band list` | empty: this switch knows no bands |
| `ping` | |

```
> C1|port set 2 rxant=3 txant=3
< R1|0|
< S0|port 2 auto=0 source=MANUAL band=0 rxant=3 txant=3 tx=0 inhibit=0
```

`rxant` and `txant` are where the relays are, `tx` is the PTT input, `inhibit`
is 1 while the radio must not transmit. Error codes: 10 wrong value, 31 unknown
command, 40 antenna in use, 41 the radio transmits, 42 the relay module does
not answer. These codes are our own.

Automatic selection by band and the search for devices in the network are not
there. Let ShackHub choose the antenna for the band.

## MQTT

Enter the broker under **Settings → MQTT**. The topic `antenna-matrix` can be
changed there.

| Topic | |
|---|---|
| `antenna-matrix/<port>/set` | send the number of an antenna, 0 for none; stored (retained) messages are ignored |
| `antenna-matrix/<port>/state` | where the port is, as the relays report it |
| `antenna-matrix/<port>/ptt` | 1 while the radio transmits |
| `antenna-matrix/<port>/inhibit` | 1 while the radio must not transmit |
| `antenna-matrix/relays` | 1 while the relay modules answer |
| `antenna-matrix/online` | 1, or 0 when the controller is gone |
| `antenna-matrix/json` | all of it in one message, the same as `GET /status` below; after every change, and every 30 seconds |
| `antenna-matrix/info/<name>` | how the controller is doing, see below |
| `antenna-matrix/error` | why something was not switched, such as `port 1: antenna in use on another port` |

All but `set` and `error` are retained. The MQTT connection is not encrypted.

These are below `info`, sent after each connect and then every 30 seconds if
they changed:

| Name | |
|---|---|
| `network` | `connected`, `joining` or `setup`; with Ethernet also `no cable`, `no address` |
| `wifi_name`, `wifi_signal`, `wifi_channel` | the signal in dBm, such as -63 |
| `ip`, `mac` | |
| `modbus_requests`, `modbus_failed` | since the start |
| `modbus_error` | of the last request, such as `module 1: no answer`; empty if it was answered |
| `programs` | connected over the Antenna Genius protocol |
| `uptime` | seconds |
| `free_memory` | bytes |
| `last_start` | `power on`, `restart`, `crash`, `hang`, `supply voltage too low` or `reset` |
| `built` | when the firmware was built |

## HTTP

The web page uses this API, and other programs can use it too:

- `GET /status`: `{"online": true, "ports": {"1": 0, "2": 3, …}, "ptt": […], …}`. In `info` are the values
  listed under MQTT, and `mqtt`: `connected`, `off`, or what is wrong.
- `POST /set` with `port=2&antenna=3`: 202, 400 wrong value, 409 not possible
  now, 503 the relay module does not answer. The text says why.

```sh
curl http://antenna-matrix.local/status
curl -d "port=2&antenna=3" http://antenna-matrix.local/set
```

With a password, both need it: `curl -u admin:<password> …`.

## ShackHub

Add a **4O3A Antenna Genius** in **Devices** with the address
`antenna-matrix.local:9007` or the IP address. More than two ports need a
ShackHub version newer than 1.4.0. In the profile:

```yaml
endpoints:
  matrix: { kind: antenna_genius, address: "192.168.1.60:9007" }
antenna_ports:             # no switching under power, no PTT while switching
  Radio 1: { radio: sdr, key: radio.matrix.port.a.ant }
  Radio 2: { radio: ftx1, key: radio.matrix.port.b.ant }
  Receiver: { radio: hackrf, key: radio.matrix.port.d.ant }
```

The ports are `a` to `h`. The panel control **Antenna switch** shows radios
against antennas.

With an older version, use the device type **Antenna switch**, over MQTT:

```yaml
endpoints:
  matrix:
    kind: antenna_switch
    url: "mqtt://192.168.1.10:1883"
    antennas: [Beam, Dipole, Vertical, Loop]
    ports: [sdr, ftx1, "", ""]
    set: "antenna-matrix/{port}/set"
    state: "antenna-matrix/{port}/state"
```

Or over HTTP:

```yaml
endpoints:
  matrix:
    kind: antenna_switch
    url: "http://192.168.1.60"
    antennas: [Beam, Dipole, Vertical, Loop]
    ports: [sdr, ftx1, "", ""]
    set: /set
    payload: "port={port}&antenna={antenna}"
    state: /status
    json: "/ports/{port}"
    poll_ms: 200
```
