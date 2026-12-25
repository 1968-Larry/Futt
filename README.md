# FUTT – Free Universal Training Timer

Photocell timing for training – built for alpine skiing, usable for any course where athletes start one after another and never overtake – with BLE tags to identify the athletes. Not meant for competitions. Units talk over LoRa (868 MHz); the finish unit drives an external results display over a serial link.

- **MASTER** (finish) – times the run, matches finishes to racers, keeps results and personal bests, talks to the display.
- **START** – reports each departure with the tag of the racer who left. Needed for standard timing; optional in paraslalom and not used in speed mode.
  - Alternatively the start can be wired to the master itself (`STARTIN=<gpio>`), e.g. a club's wireless ALGE start gate receiver. Then no START unit and no tags are used: runs are matched in queue order.
- **SPLIT** (optional) – reports intermediate times; its tag readings also check who is who.

One firmware runs on all units; the role is chosen at power-on.

## The finish unit

At the finish there is one box, the **finish unit**. It holds two separate parts: the **master** (Heltec WiFi LoRa 32 V3, `firmware/FUTT`) and the **results display** (Adafruit Matrix Portal S3 with a 64x32 HUB75 panel, `firmware/FUTTDisplay`). Each has its own board and its own firmware, and they talk over a serial cable inside the box. The photocell sockets (3 ALGE banana-jack pairs, 2 Omron) are on one side, the three buttons (PRG, minus, plus) on the other, and the 18 V Milwaukee battery mounts on the back.

![The finish unit: photocell sockets on one side, three buttons on the other, battery mount on the back](docs/images/enclosure.png)

The box is the rear cover of the outdoor HUB75 panel. Print files (one piece, or two halves for a 256 mm bed), the pole bracket, the PCB clamp bars and the scripts that generate them are in [hardware/enclosure/hub75/](hardware/enclosure/hub75/README.md).

A user manual in Swedish is in [docs/manual-sv.md](docs/manual-sv.md).

Besides standard timing the master has a **paraslalom** mode and a **speed** mode:

- **Paraslalom** – two lanes finishing on the master, one shared start. The start comes from START or a button on the master (PRG or an input set to `BUTTON`). Without a start the winner and the margin are still shown, only the winner's time is replaced by `WIN`.
- **Speed** – two photocells on the master a known distance apart. Only the master is needed.

## Hardware

- Heltec WiFi LoRa 32 V3 (ESP32-S3 + SX1262) per unit.
- Trigger inputs on GPIO 2, 3, 4, 5, 6, 7, 38, 39 and 40 (internal pull-up). Each one is set with the `IN<gpio>` setting to `OFF`, `CELL` (photocell, falling edge), `CELLRISE` (photocell, rising edge) or `BUTTON`. Defaults match the timing PCB: photocells on 2, 3, 5, 6, 7 (and 38 on older units), 4 off, buttons on 39 and 40. A button works like PRG: a test photocell on START/SPLIT, the heat start in paraslalom on the master.
- START/SPLIT measure their battery (Heltec V3 VBAT divider on GPIO1, switched by GPIO37): shown on the OLED, reported to the master in each SyncReply and on the display (menu Clients, web page, a red status dot when low, below 3.45 V). At 3.25 V for a minute the unit goes to deep sleep so an unprotected 18650 is not drained; wake it with RST or the power switch. The master's battery is not measured for now.
- MASTER only: the buttons (PRG = SEL, the first two `BUTTON` inputs = MINUS/PLUS) drive a menu on the display: hold PRG for 1 s to open it. With the menu closed, MINUS is a manual start and PLUS a manual finish in standard timing, and a short press on PRG strikes the racer closest to the finish (DNF). Status pages (clients, timing, live inputs, WiFi/IP, firmware) and the most used settings (timing mode, match mode, start input, run times, paraslalom lanes and times, speed gates and times). See docs/display-api.md, section 13.
- iBeacon tags with company ID `0xFFFF` (one per racer). The tag's minor number is the racer number shown on the display.
- MASTER only: external display on UART1, TX GPIO48 / RX GPIO47, 115200 baud (terminal U3 pins 1 and 2 on the timing PCB). GPIO47 is the SPLIT jumper only on the other units.
  - **Workaround (Dec 2026):** GPIO47 does not work as an input on the first timing PCB, so the master currently receives from the display on **GPIO45** (the DS3231's SDA position) instead. Wire the display's TX to the RTC's SDA pad and leave the DS3231 out; RTC SDA is moved to GPIO42. See `hw_config.h` for how to undo it.
- MASTER only, optional: DS3231 real-time clock, SDA GPIO45 / SCL GPIO46, powered from 3.3 V. It keeps UTC; the master logs the time every minute and shows the local time on its OLED. The display sets it from NTP, or reads it when it has no WiFi. Use a non-rechargeable CR2032 only after removing the module's charging diode or resistor. GPIO46 is a strapping pin: with the module plugged in the board cannot enter USB download mode, so unplug it to flash over USB (OTA works as usual).
- Results display (optional): Adafruit Matrix Portal S3 with a 64x32 HUB75 LED panel, running `firmware/FUTTDisplay` – see [docs/display-unit.md](docs/display-unit.md). It stores every result, uploads to Google Sheets and has a web page for all master settings. Any other device that speaks [docs/display-api.md](docs/display-api.md) works too.

### Choosing the role

Each unit is set up once over WiFi:

1. Power the unit on. While the OLED shows **Press PRG for setup** (about 1.5 s), press PRG. Do not hold PRG while power is applied: that starts the ESP32's USB download mode instead.
2. Join the WiFi **FUTT-Setup-xxxx** (the last four characters of the unit's ID) and open http://192.168.4.1, then **Setup**.
3. Fill in **Role** (`AUTO`, `MASTER`, `START` or `SPLIT`), on START/SPLIT optionally **Master ID**, and the **System password**, the same on every unit of your system. Save; the unit restarts with the new role. Without a save the portal closes after 10 minutes and the unit restarts unchanged.

The system password keys a check on every LoRa frame, so units ignore other FUTT systems nearby (see [docs/lora-protocol.md](docs/lora-protocol.md)). Each unit shows its **system key** (4 hex digits, derived from the password) at boot: all units of one system must show the same. Without a password set, the default is used and the key is marked `(default)`.

A START/SPLIT with an empty Master ID learns it from the first time sync it hears and keeps it; clearing the field in the portal makes it learn again. Time syncs, settings and dump requests from any other master are ignored. A master that hears another master's time sync warns on its OLED (`2nd MASTER …`) and in the log. The setup is kept by `FACTORYRESET`.

With role `AUTO` (the default until a role is saved) the old rules apply:

| Role | How |
|---|---|
| MASTER | The unit whose MAC equals `kMasterMacStr` in `firmware/FUTT/hw_config.h`. Every unit prints its MAC as `My ID:` at boot. |
| SPLIT | Any other unit with **GPIO47 connected to GND**. |
| START | Any other unit (GPIO47 open). |

## Building

### Arduino IDE

1. Board package **esp32** by Espressif (3.x), board *Heltec WiFi LoRa 32(V3)*.
2. Libraries: **RadioLib** (7.x), **ESP8266 and ESP32 OLED driver for SSD1306 displays** (ThingPulse, 4.x), **NimBLE-Arduino** (2.x), **WiFiManager** (tzapu, 2.x).
3. Set `kMasterMacStr` in `hw_config.h` to your finish unit's ID.
4. Open `firmware/FUTT/FUTT.ino` and upload to every unit.

### PlatformIO

```
pio run -t upload
pio device monitor
```
See `platformio.ini` for the library versions.

**All units must run the same firmware.** Units with different protocol versions ignore each other and log `frame ignored - different protocol version`.

## Checking without hardware

```
tools/check.sh
```
builds and runs, with an old (gnu++11) and a current (gnu++2b) C++ standard:

- `test/` – unit tests of the hardware-independent logic: frame format, sequence numbers, settings, queue, identification rules, paraslalom and speed.
- `test/` also covers the display's result-line parser and split pairing.
- `tools/hostsim/` – the **complete firmware** compiled against stand-ins for the Arduino and ESP32 libraries, running scenarios end to end: a master receiving starts, splits and finishes and talking to the display; START and SPLIT syncing, identifying tags, retrying and taking settings from the master; saving settings. The BLE signal tester is compiled there too, and the display firmware runs its own scenario (settings sync, results, Sheets upload, web page).

Only `g++` and `make` are needed. This checks logic and compilation, not the real radio, BLE or timing on the board.

## Repository layout

```
firmware/FUTT/             the timer firmware (one sketch, all roles)
  FUTT.ino                 sketch entry
  hw_config.h              master ID, pins, radio parameters
  src/                     all modules (compiled, but no IDE tabs)
firmware/FUTTDisplay/      results display (Matrix Portal S3 + HUB75 panel)
  FUTTDisplay.ino          sketch entry
  display_config.h         pins, network names, default password
  src/                     all modules
firmware/BleSignalTester/  stand-alone tool showing live tag RSSI
docs/display-api.md        serial protocol to the display, all settings
docs/display-unit.md       display: wiring, building, web page, results, Sheets
TODO.md                    planned changes
docs/lora-protocol.md      radio frames, reliability, time and settings sync
test/                      unit tests
tools/hostsim/             host build and end-to-end scenarios
tools/sheets/Code.gs       Google Apps Script receiving results from the display
tools/check.sh             runs all of the above
```

### Timer firmware modules

| Module | Purpose |
|---|---|
| `app` | Boot sequence, main loop, routing of received frames and triggers |
| `board`, `hw_config` | Board bring-up; fixed pins and radio parameters |
| `io` | Photocell and button interrupts, role detection |
| `radio_link`, `protocol`, `sha256`, `seq_tracker`, `crc32` | Frames, ACKs and the reliable send queue |
| `time_sync` | Shared race clock |
| `peers` | Other units: online state, sequence tracking, firmware and config state |
| `settings`, `settings_table`, `persist`, `config_sync` | Settings registry, flash storage, sync to START/SPLIT |
| `ble_scan` | BLE tag scan and RSSI smoothing |
| `start_station` | START/SPLIT: trigger → identified crossing |
| `finish_station`, `identity`, `race_data` | MASTER: queue, matching, results, personal bests |
| `special_modes`, `para_engine`, `speed_engine` | Paraslalom and speed |
| `display_link` | Serial protocol to the display |
| `unit_setup`, `unit_role` | Role and master ID kept in flash; the WiFi setup portal |
| `rtc`, `civil_time` | MASTER: optional DS3231 clock; UTC date and ISO text |
| `oled`, `logging`, `superdebug`, `ota` | Board OLED, logging, cross-unit debug buffer, WiFi update |

`identity`, `race_data`, `para_engine`, `speed_engine`, `settings`, `protocol`, `seq_tracker`, `civil_time`, `unit_role` and `sha256` have no hardware dependencies and are unit tested.

### Display firmware modules

| Module | Purpose |
|---|---|
| `master_link` | Serial link to the master: paced sending, settings sync, clock, status and results in |
| `master_settings` | The master's settings as kept by the display (names, groups, choices, saved values) |
| `evt_parse`, `split_pairer` | Classifying result lines; attaching the split to its finish |
| `results` | Result file, CSV, Google Sheets upload |
| `panel` | LED panel drawing |
| `web_ui`, `net` | Web page; WiFi, NTP and OTA |
| `local_settings`, `logbuf` | Display settings; log buffer |

## Testing on the slope

Things the host checks cannot cover, worth confirming with real units:

1. **Times against a known reference** (a hand-held stopwatch over many runs, or another timer). Time sync compensates for the LoRa airtime of the sync frame (~0.12 s); a systematic offset would show up here.
2. **Sync after power-on.** The master sends a time sync 3 s after boot and whenever a client asks; a client asks until it is synced.
3. **Settings reach START/SPLIT** (e.g. `CONFMARGIN`, `STARTRSSIMIN`, `IDENTWAIT`, `TXPOWER`). The OLED shows `cfg OK` / `cfg PENDING`; `GET,<seq>,PEERS` shows it per unit together with role and firmware.
4. **Settings survive a restart** on every unit. `SET,<seq>,FACTORYRESET,1` restores defaults.
5. **Several racers close together**: crossings on START/SPLIT are queued and sent in trigger order, also while one waits for `IDENTWAIT`.
6. **Identification**: `*` on unconfirmed results, and the consensus label (`CONSENSUSLABEL`) when START's tag is contradicted by the split and finish.
7. **Paraslalom and speed** with real photocells.

## Tools

`firmware/BleSignalTester` is a separate sketch for a spare board: it shows each tag's live and smoothed RSSI, with min/max (reset with PRG), on the OLED and USB serial. Use it to test tag range, antenna orientation and shielding.

## License

MIT – see [LICENSE](LICENSE). The libraries the firmware uses (RadioLib, ThingPulse SSD1306, WiFiManager, ESP32 HUB75 MatrixPanel DMA: MIT; Adafruit GFX: BSD; NimBLE-Arduino: Apache 2.0; ESP32 Arduino core: LGPL 2.1/Apache 2.0) are installed separately and keep their own licenses.
