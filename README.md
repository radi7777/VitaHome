# VitaHome

**English** · [Deutsch](README.de.md)

Home Assistant dashboards for the PS Vita: lights, covers, outlets, heating and
sensors, controlled by touch or buttons.

![Living room](docs/en-livingroom.png)

| | |
|---|---|
| ![Bedroom](docs/en-bedroom.png) | ![Solar](docs/en-solar.png) |

*Screenshots from the test environment with made-up devices and values.*

## Features
- One dashboard per room, change by swiping or with L/R
- Reads devices and areas from Home Assistant and builds dashboards from them
- Edit dashboards and tiles on the Vita, reorder dashboards by dragging
- Gauges with colour ranges for sensors such as solar power and consumption
- Enter login details on the on-screen keyboard or in a browser on your phone/PC
- Optional confirmation before switching, per tile
- On battery, puts the Vita into standby after a set time without input (default
  5 minutes, can be turned off); it stays awake while charging
- English and German; device names come from Home Assistant

## Requirements
- PS Vita with HENkaku/Ensō and VitaShell (tested on firmware 3.65)
- Home Assistant reachable on your Wi-Fi, and a long-lived access token
  (Home Assistant → Profile → Security)

## Install
Copy `VitaHome.vpk` to the Vita and install it with VitaShell. On first start the
app guides you through the setup; later everything is behind the gear icon.
Settings are stored in `ux0:data/VitaHome/` (`config.txt`, `dashboards.txt`).

## Status
Early version. So far only tested against the included test server, not yet
against a real Home Assistant; HTTPS is untested.

**Security:** the token is stored unencrypted on the memory card, and entering it
by browser uses plain HTTP. Only use it on your own Wi-Fi.

## Build
Needs [VitaSDK](https://vitasdk.org) and CMake.

    export VITASDK=$HOME/vitasdk PATH=$HOME/vitasdk/bin:$PATH
    cmake -S . -B build && cmake --build build      # build/VitaHome.vpk

`host/run.sh` tests the UI and networking on a Mac and writes pictures to
`host/out/`. Code comments are in German.

## Test server
    python3 host/mock_ha.py 18123 <IP of this computer>     # in the app: token = test

Matching dashboards: `examples/dashboards.en.txt`.

## License
MIT, see [LICENSE](LICENSE). Third-party parts: [Inter](https://rsms.me/inter/) font
(SIL OFL 1.1, see `fonts/LICENSE-Inter.txt`),
[Material Design Icons](https://pictogrammers.com) (Apache 2.0).
Not affiliated with Home Assistant or Sony.
