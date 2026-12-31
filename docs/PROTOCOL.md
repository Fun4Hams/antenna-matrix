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
| `sub antenna` | `S0\|antenna reload` after a change of the names |
| `band list`, `group list`, `output list` | empty: this switch has none |
| `info get` | version, serial number, how many radios and antennas |
| `ping`, `keepalive enable\|disable` | with keepalive, who is silent for five seconds is disconnected |

```
> C1|port set 2 rxant=3 txant=3
< R1|0|
< S0|port 2 auto=0 source=MANUAL band=0 rxant=3 txant=3 tx=0 inhibit=0 name=FTX-1
```

`rxant` and `txant` are where the relays are, `tx` is the PTT input, `inhibit`
is 1 while the radio must not transmit, `name` is our addition. Error codes: 10 unknown command, 20
wrong value, 30 unknown subscription, as in the original, and of our own: 40
antenna in use, 41 the radio transmits, 42 the relay module does not answer.
While the relay modules are silent, `port get` answers with 42 too. In status
messages, `inhibit` is 1 then, and until they have answered once, `rxant` and
`txant` are left out.

Every second the controller announces itself like the original, by UDP to
everyone in the network on port 9007:

```
AG ip=192.168.1.60 port=9007 v=1.0.0 serial=9A-3A-DC name=Antenna_Matrix ports=4 antennas=4 mode=master uptime=3034
```

Automatic selection by band is not there. Let ShackHub choose the antenna for
the band.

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

### Home Assistant

Tick **Settings → MQTT → Show up in Home Assistant**. With its
[MQTT integration](https://www.home-assistant.io/integrations/mqtt/) and the
same broker, Home Assistant then shows a device "Antenna matrix": the antenna
of each radio as a selection, the PTT inputs, and whether the relay modules
answer. The rules stay the same, an antenna in use is refused there too.

This is off by default. Untick it while the broker is connected, and the device
goes away again. Home Assistant has to use its default prefix,
`homeassistant`.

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

### Behind a reverse proxy

The page also works at a sub path. The proxy has to take the path away and to
pass on the name that the browser uses. For nginx:

```nginx
location = /antenna { return 301 /antenna/; }
location /antenna/ {
    proxy_pass http://192.168.1.60/;       # with / at the end
    proxy_set_header Host $http_host;
}
```

Other proxies can send the name as `X-Forwarded-Host`. Without either,
switching is refused with "other origin", at least with plain http: this keeps
other web sites from switching your antennas. If the page can be reached from the internet, put a
login and https in front of it.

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
