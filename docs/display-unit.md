# FUTT display unit

Firmware in `firmware/FUTTDisplay`. It shows the master's results on a 64x32 LED panel, keeps every result in a file on the board, uploads results to a Google Sheet, and has a web page for the display's own settings and all of the master's settings.

## Hardware

- **Adafruit Matrix Portal S3** (ESP32-S3, 8 MB flash).
- **64x32 HUB75 panel**, FM6126A driver, 1/4 scan (`FOUR_SCAN_32PX_HIGH`). Another scan type is changed in `src/panel.cpp`.
- **Link to the master**: 3 wires, crossed over.

| Display (Matrix Portal S3) | Master (Heltec V3) |
|---|---|
| GPIO8 (RX) | GPIO48 (TX), terminal U3 pin 1 |
| GPIO18 (TX) | GPIO45 (RX), the DS3231's SDA pad (workaround, normally GPIO47 on terminal U3 pin 2) |
| GND | GND |

Both run 115200 baud (the display's baud rate can be changed on its web page). USB serial on the display is only for logging, and for typing test lines such as `EVT,38.09 22` as if they came from the master.

## Building

### Arduino IDE

1. Board package **esp32** by Espressif (3.x), board *Adafruit MatrixPortal ESP32-S3*.
2. **Partition scheme: "TinyUF2 8MB (2MB APP/3.7MB FATFS)"**. Results are stored on its FAT partition; with another scheme there is no place to store them (the display still works, but keeps no results).
3. Libraries: **ESP32 HUB75 LED MATRIX PANEL DMA Display** (mrcodetastic, 3.x; it includes the virtual panel), **Adafruit GFX Library** (for the boot font), **WiFiManager** (tzapu, 2.x).
4. Open `firmware/FUTTDisplay/FUTTDisplay.ino` and upload.

### PlatformIO

```
cd firmware/FUTTDisplay
pio run -t upload
```

## Network

- At boot the display joins the WiFi saved earlier. If none is reachable it opens the access point **FUTT-Display** (password `password` until changed) and keeps running meanwhile (panel and master link do not wait for WiFi).
- **Port 80**: the display's web page (`http://futt-display.local/` once WiFi is up, the IP address shown on the panel at boot, or `http://192.168.4.1/` on its own access point).
- **Port 8080**: WiFiManager's page for choosing the WiFi network.
- Arduino OTA upload as `futt-display` (password `password` until changed).
- **Change both passwords** under *Passwords* on the web page. They are kept in the display's flash and take effect after a restart (button on the same page). The access point password must be 8-63 characters. The default is `kDefaultPassword` in `display_config.h`.
- Result timestamps come from NTP (Swedish time). After each NTP sync, and when the master restarts, the display sets the master's DS3231 clock (`SET,<seq>,CLOCK`). Without internet it takes the time from the master's clock instead (`GET,<seq>,CLOCK`, retried every 5 minutes until the master has a valid time, then hourly). Only with neither are they written as time since boot (`boot+…`).

## Web page

| Section | What it does |
|---|---|
| Master | Firmware and protocol version of the master, the units it knows (role, online, last seen, firmware, config state), number of clients online and racers on course. Refreshed every 30 s. |
| Display | Brightness, rotation, baud rate to the master, and whether unconfirmed (`*`) results are shown on the panel (they are always stored). Running time of the racer closest to the finish on the top row, on or off (off by default). |
| Passwords | Passwords for the access point and for OTA uploads; restart the display. A note is shown while the default password is in use. |
| Master settings | All master settings ([display-api.md](display-api.md#5-settings)), grouped. Only changed values are sent. An `ACK,ERR` from the master is shown next to the setting. |
| Results | Download as CSV, Google Sheets settings, send everything again, clear. |
| SUPERDEBUG | Collection level 0/1/2 and fetching the combined dump from all units. |
| Maintenance | Put the master in WiFi update mode (`OTAMODE`), or reset its settings (`FACTORYRESET`). |
| Log | The last 500 lines: WiFi, OTA, traffic to and from the master, ACKs, warnings. Filter, copy, download. |

### Which settings win

The display keeps its own copy of the master's settings and is the source of truth:

- When the display starts, and when the master reports `RDY,MASTER`, the display reads the master's settings (`GET,SETTINGS`) and sends only the values that differ.
- So after a `FACTORYRESET`, or after replacing the master, the display's values are put back automatically.
- "Send all" on the web page sends every value anyway.

Lines to the master are paced (10 ms apart), so the master's 40-line command queue does not overflow.

## Results

Every result is written to `/results.jsonl` before anything else is done with it, one JSON object per line:

| Field | Meaning |
|---|---|
| `rid` | Number that counts up for every row and never repeats on that display (kept across restarts) |
| `ts` | Local time `YYYY-MM-DDTHH:MM:SS`; `boot+<uptime>` before NTP or the master has set the clock |
| `mode` | `STANDARD`, `SPLIT`, `PARASLALOM`, `SPEED` |
| `id`, `value` | Racer number and time; paraslalom: winner lane and time (or `WIN`); speed: empty and km/h |
| `id2`, `value2` | Standard: `split` and the split time when the run had one; paraslalom: loser lane and margin |
| `uncertain` | `1` when the master marked the identity with `*` |

### Splits

The master sends a split twice: live when the racer passes the split (only with `SPLITLIVE=1`), and again right before that racer's finish line. The display holds a split line for one second:

- the finish line with the same number follows → one `STANDARD` row with the split attached;
- nothing follows → it was a live split, stored as a `SPLIT` row.

This works whatever `SPLITLIVE` is set to, and when the consensus label shows another number at the finish than at the split.

Comparison lines (`+01.20`), OTA notices and other text are shown on the panel but not stored.

## Google Sheets

1. Open the sheet, **Extensions → Apps Script**, paste `tools/sheets/Code.gs`.
2. Set `EXPECTED_SECRET` in the script.
3. **Deploy → New deployment → Web app**, execute as *Me*, access *Anyone*.
4. On the display's web page: turn upload on, paste the web app URL and the same secret.

The display uploads one row at a time. A row counts as delivered when the script answers (HTTP 200 or the usual 302 redirect). On errors it waits 3 s, then longer up to 60 s, and tries again. The upload runs in a background task, so the panel and the buttons are not held up while the script answers. The upload position is saved, so nothing is lost or sent twice across restarts; if a row is sent again after a timeout, the script ignores it because it already has that `rid`.

The script writes the columns `timestamp | mode | id | value | id2 | value2 | uncertain | rid` to the sheet `Results`. Times become real time values (`[mm]:ss.00`) that can be sorted and summed; speeds and numbers become numbers.

## Checking without hardware

`tools/check.sh` also builds the display firmware on the host and runs a scenario through it: settings sync, finishes, live and recapped splits, consensus relabel, paraslalom, speed, client status, peers, the web page, CSV, Sheets upload with retries, and a master restart. `test/test_display.cpp` unit tests the line parser and the split pairing.
