# FUTT master ↔ display serial API

Firmware 1.12.0. Reference for the external display's firmware: the physical link, the line format, every message in both directions and all settings.

**Contents**
1. [Physical link](#1-physical-link)
2. [Line format](#2-line-format)
3. [Master → display](#3-master--display)
4. [Display → master](#4-display--master)
5. [Settings](#5-settings)
6. [How a result is decided](#6-how-a-result-is-decided)
7. [Split stations](#7-split-stations)
8. [Paraslalom](#8-paraslalom)
9. [Speed](#9-speed)
10. [Firmware update over WiFi (OTA)](#10-firmware-update-over-wifi-ota)
11. [SUPERDEBUG](#11-superdebug)
12. [Example flows](#12-example-flows)
13. [Menu](#13-menu)

---

## 1. Physical link

- Dedicated hardware UART (UART1), separate from the USB log.
- **TX (master → display): GPIO48**, **RX (display → master): GPIO47**. Workaround in the current firmware: RX is on **GPIO45**, because GPIO47 does not work as an input on the first timing PCB (see `hw_config.h`).
- 115200 baud, 8N1.
- Lines end with `\n`; a `\r` before it is ignored.
- Plain comma-separated text. No checksum (short dedicated cable); every `SET` is acknowledged with its sequence number instead.

On the timing PCB these are terminal U3 pin 1 (GPIO48) and pin 2 (GPIO47). On START/SPLIT units GPIO47 is the role jumper; the master is chosen by its MAC and never reads it. The board's own OLED is on GPIO17/18 and works alongside this UART.

---

## 2. Line format

Every line is `<TYPE>,<field>,<field>,...`.

Commands from the display carry a sequence number `<seq>` (any number 0-65535 you choose) which the master echoes in its reply, so replies can be matched to requests.

`RDY`, `EVT`, `DBG`, `QUE` and `CLI` are pushed by the master on its own and carry no sequence number.

Incoming lines are queued (40 lines) and handled five per main-loop pass, so a burst such as replaying all saved settings after `RDY,MASTER` is never dropped. The UART receive buffer is 1024 bytes. Lines longer than 120 characters are discarded (and logged). If the queue overflows, the oldest command is dropped and `DBG,[DISPLAY] Command queue full - oldest command dropped` is sent.

---

## 3. Master → display

### `RDY,MASTER`
Sent once at the end of start-up, when everything can answer commands. The master keeps its settings in flash (see [5](#5-settings)), so a display does not have to send settings after `RDY`. Doing so is harmless and keeps the display the source of truth, which is what the FUTT display does (it sends only values that differ).

### `EVT,<text>`
A line to **show**. Sent for finishes, split times, paraslalom and speed results, and the OTA notice. Never for a finish without a matching start (`NOSTART`).

Standard timing, in the order sent for one finish (the display puts the newest line on top, so the time ends up on top):

| Line | When | Example |
|---|---|---|
| `S <split><tag>` | racer has a split time | `S 22.85 20` |
| `+<diff>` / `-<diff>` | `SHOWDIFF=1`, result is `OK` and the racer has a personal best | `+01.67` |
| `<time><tag>` | always | `38.09 20` |

- Times are `SS.hh` below one minute, otherwise `MM:SS.hh`, rounded to hundredths.
- `<tag>` is a space and the tag's minor number (` 20`), `*` before it when the identity is not confirmed (` *20`, status `UNCERTAIN` or `ESTIMATED`), or nothing when there is no identity (`NOCHIP`).
- Flagged results:
  - A flagged result (`*`) never gets a `+`/`-` line: an unconfirmed identity is not compared with anyone's personal best.
  - The split recap line carries the same `*` as the finish line, so a display that hides `*` results can hide both.
  - With `CONSENSUSLABEL=1`, a flagged result may show a different number than START reported, when split and finish agreed on it (see [6](#6-how-a-result-is-decided)).

Live split lines (`SPLITLIVE=1`) are described in [7](#7-split-stations), paraslalom in [8](#8-paraslalom), speed in [9](#9-speed).

### `DBG,<line>`
A copy of every log line of the master, for logging or a debug view. Never content to show as a result. Each log call is exactly one line. Lines start with a category tag:

`[SYSTEM] [DIAG] [BEACON] [CROSSING] [QUEUE] [SPLIT] [RESULT] [TIMESYNC] [RADIO] [ACK] [PEER] [CONFIG] [DISPLAY] [PARA] [SPEED] [SUPERDEBUG]`

Tags are written as `0001:0016 (#22)`: major:minor in hex, as beacon tools show them, and the minor in decimal as shown on the display.

```
DBG,[QUEUE] 0001:0016 (#22) left start - added to queue (now 1 on course)
```

### `STA,<seq>,...` — reply to `GET,<seq>,STATUS,...`
```
STA,<seq>,COUNT=<n>
STA,<seq>,MAC=<mac>;ONLINE=<0|1>;LASTSEEN=<ms>
```
`MAC` is 12 hex characters, `LASTSEEN` the milliseconds since anything was last received from that unit (0 if never). No matching unit: only `COUNT=0`.

### `CFG,<seq>,...` — reply to `GET,<seq>,SETTINGS`
One line per setting in the order of [section 5](#5-settings), then `END`:
```
CFG,<seq>,<NAME>=<value>
CFG,<seq>,END
```

### `RES,<seq>,...` — reply to `GET,<seq>,RESULTS`
See [4](#4-display--master).

### `VER,<seq>,...` — reply to `GET,<seq>,VERSION`
```
VER,<seq>,FW=1.12.0;PROTO=A3;ROLE=MASTER
```
`PROTO` is the LoRa protocol version (hex). All units must run firmware with the same value.

### `PEER,<seq>,...` — reply to `GET,<seq>,PEERS`
```
PEER,<seq>,COUNT=<n>
PEER,<seq>,MAC=<mac>;ROLE=<START|SPLIT|?>;ONLINE=<0|1>;LASTSEEN=<ms>;FW=<x.y.z|?>;CONFIG=<OK|PENDING>;BATT=<mV>
```
`ROLE` and `FW` come from the unit's answers to the time sync and are `?` until the first one arrives. `CONFIG=OK` means the unit runs exactly the master's client settings ([5](#5-settings)); `PENDING` means it does not yet (it is being updated, or has not answered yet).

### `CLOCK,<seq>,<time>,VALID=<0|1>` — reply to `GET,<seq>,CLOCK`
```
CLOCK,<seq>,2026-12-05T17:28:00Z,VALID=1
```
The master's DS3231 real-time clock, read when the request arrives, always UTC. `VALID=0` means the clock's oscillator has stopped since it was last set (it lost all power, or was never set): the time is meaningless until a `SET,<seq>,CLOCK,...`. A master without an RTC answers `ACK,<seq>,ERR,no RTC`.

### `QUE,<n>`
Pushed whenever the number of racers on course changes (left start, finished, or struck with PRG, or removed after `EXPECTEDMAXAGE`). Standard timing only.

### `RUN,<ms>[,<number>]` / `RUN,-`
Pushed right after every `QUE`: the racer closest to the finish (the first in the queue) and how long they have been on course when the line is sent. `<number>` is the tag's minor number, with `*` before it when START was unsure, and left out without a tag. The display counts on by itself. `RUN,-` = nobody on course. Standard timing only.

### `CLI,<mac>,<0|1>,<mV>`
Pushed when a unit comes online (`1`) or goes offline (`0`, nothing heard for `PEERTIMEOUT`), and when its battery is first reported or crosses the low mark (3450 mV) either way. `<mV>` = the unit's battery voltage, `0` = none reported. The display shows a red status dot while an online unit's battery is low.

### `MENU,OPEN` / `MENU,CLOSE`
The master's buttons drive a menu on the display, see [13](#13-menu). `MENU,OPEN` after a long press (1 s) on PRG; `MENU,CLOSE` when the master closes it itself (a minute without a button press). Not sent when the display closed it.

### `BTN,<SEL|MINUS|PLUS>,<SHORT|LONG|REPEAT>`
While the menu is open: a button press. `SHORT` at release; `LONG` once the button has been held (SEL 1 s, MINUS/PLUS 0.5 s); then `REPEAT` every 150 ms while MINUS/PLUS is still held.

### `INP,<gpio>,<gpio>,...` / `INP,-`
While the menu is open: the inputs (not `OFF`) whose opto is conducting (GPIO low), sent when it changes (checked every 200 ms). `-` = none.

### `ACK,<seq>,OK` / `ACK,<seq>,ERR,<reason>`
Reply to every `SET`. Reasons are short English text, e.g.
- `unknown setting name`
- `expected a whole number`, `expected a number`, `expected 0 or 1`
- `must be between <min> and <max>` (every setting has a range, see [5](#5-settings))
- `expected STRICT|HYBRID|NOCHIP`, `expected STANDARD|PARASLALOM|SPEED`, `expected OFF|CELL|CELLRISE|BUTTON`
- `must be one of the wired photocell GPIOs`, `must differ from PARALANEB` (etc.), `must be 0 (LoRa) or one of the wired input GPIOs`
- `radio.setOutputPower failed, code=<n>`
- `expected a non-zero value to trigger a fetch`, `expected 1 to confirm`
- `expected YYYY-MM-DDTHH:MM:SSZ`, `no RTC`, `RTC write failed`, `RTC read failed`

`GET` with an unknown target is answered with `ACK,<seq>,ERR,unknown GET target`.

---

## 4. Display → master

### `GET,<seq>,STATUS,<mac|ALL>`
Online state of one unit (12 hex characters, any case) or all. Reply: `STA`.

### `GET,<seq>,SETTINGS`
All settings. Reply: `CFG`.

### `GET,<seq>,RESULTS[,<minor>,<minor>,...]`
Standard-timing results with a time (rows without a start are left out), optionally only for the listed tag numbers (up to 50). Paraslalom and speed results are not stored.
```
RES,<seq>,COUNT=<n>
RES,<seq>,<minor>,<time>,<status>
RES,<seq>,END
```
`<minor>` is 0 without identity; `<status>` is `OK`, `UNCERTAIN`, `ESTIMATED` or `NOCHIP`. The number is the one shown on the display, so it can be the consensus number ([6](#6-how-a-result-is-decided)).

### `GET,<seq>,VERSION`
Reply: `VER`.

### `GET,<seq>,PEERS`
Reply: `PEER`.

### `GET,<seq>,COURSE`
Who is on course now. Reply: one `QUE` and one `RUN` line (without `<seq>`). For a display that restarted while racers were on course.

### `GET,<seq>,CLOCK`
Reply: `CLOCK`, or `ACK,<seq>,ERR,no RTC`.

### `SET,<seq>,<NAME>,<value>`
Changes a setting. Reply: `ACK`. Values are checked strictly: `15s`, `1.5.2` or an empty value are rejected instead of being read as a number.

A change is saved to flash about 3 seconds after the last change, and client settings are sent to START/SPLIT about 2 seconds after the last change.

**Table sizes (`MAXPEERS`, `MAXEXPECTEDRACERS`, `MAXRESULTS`, `MAXPERSONALBESTS`):** growing, or shrinking to no less than what the table holds now, applies at once. Shrinking below what it holds is acknowledged with `ACK,<seq>,OK`, saved, and then the master restarts to apply it (you will see `RDY,MASTER` again). `MAXBEACONS` always applies at once.

### Action commands
These use the `SET` syntax but trigger an action. They are not settings and never appear in the `CFG` dump.

| Command | Effect |
|---|---|
| `SET,<seq>,OTAMODE,1` | Firmware update over WiFi, see [10](#10-firmware-update-over-wifi-ota). `0` does nothing. |
| `SET,<seq>,SUPERDEBUGFETCH,1` | Collect the SUPERDEBUG buffers, see [11](#11-superdebug). |
| `SET,<seq>,CLOCK,<YYYY-MM-DDTHH:MM:SSZ>` | Sets the master's RTC (UTC; the `Z` may be left out) and clears its oscillator-stop flag. `ACK,<seq>,ERR,no RTC` without one. |
| `SET,<seq>,MENU,0` | The display closed the menu; the buttons work in timing again. Other values: `ERR,expected 0 to close the menu`. |
| `SET,<seq>,FACTORYRESET,1` | Erases the master's saved settings and restarts with defaults. Clients keep theirs until the master sends its (default) client settings. |

---

## 5. Settings

Every setting is a row in one table in the firmware (`settings_table.cpp`): the same table drives `SET`, the `CFG` dump, flash storage and the sync to the clients.

- **Saved in flash.** All settings survive a restart (except `SUPERDEBUG`). A firmware with a different settings table starts from defaults.
- **Client settings are synced.** Settings marked *client* are also used by START and/or SPLIT. The master sends them over LoRa whenever they change or a client reports different values, and each client saves them. A client that has never heard the master runs on its own saved values (defaults the first time).
- **Ranges.** Values outside the range are rejected.

`CFG` order: the order of the tables below, top to bottom. New settings are only ever added at the end.

### Standard timing

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `MODE` | text | `HYBRID` | `STRICT` `HYBRID` `NOCHIP` | How a finish is matched to a racer, see [6](#6-how-a-result-is-decided). *Client* |
| `MINTIME` | ms | `10000` | 0–3600000 | A finish sooner than this after the start is a bounce and ignored (the racer stays on course) |
| `NORMTIME` | ms | `120000` | 1000–36000000 | Normal run time; only used with `RESULTMULT` |
| `RESULTMULT` | decimal | `5.00` | 1–100 | A time over `NORMTIME` × this never becomes a personal best |
| `GUESSMULT` | decimal | `3.00` | 1–100 | When guessing among several racers on course, prefer one whose time would be within personal best × this |
| `SPLITLIVE` | 0/1 | `1` | | Show a split time when it happens (it is always repeated with the finish) |
| `SHOWDIFF` | 0/1 | `1` | | Send the `+`/`-` comparison with the personal best |

### Radio and network

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `TXPOWER` | dBm | `17` | -9–22 | LoRa transmit power. *Client* |
| `PEERTIMEOUT` | ms | `90000` | 1000–3600000 | A unit is offline after this long without contact. *Client* |
| `ACKTIMEOUT` | ms | `2000` | 100–60000 | Wait for an acknowledgement before resending. *Client* |
| `ACKJITTER` | ms | `500` | 0–10000 | Random 0..this added to each wait, so two units do not retry in step. *Client* |
| `MAXRETRIES` | count | `3` | 0–10 | Resends before a frame is given up. *Client* |
| `SYNCINTERVAL` | ms | `60000` | 10000–600000 | How often the master sends the time sync |
| `SPLITACKDELAY` | ms | `150` | 0–2000 | SPLIT answers a time sync this much later than START, so the answers do not collide. *Client* |

### Tags (BLE) and triggers

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `DEBOUNCE` | ms | `200` | 0–5000 | Photocell debounce. *Client* |
| `REARM` | ms | `500` | 0–10000 | An input must have been back at rest (beam restored, start gate closed) this long before it can trigger again. Stops the bounce of a start gate switch closing again, however long the gate stood open, and a beam broken twice by one racer. *Client* |
| `BEACONTIMEOUT` | ms | `5000` | 500–600000 | A tag unheard this long is logged as gone. *Client* |
| `CROSSWINDOW` | ms | `3000` | 100–60000 | Tags heard this recently count as present at a trigger. *Client* |
| `CONFMARGIN` | dB | `5` | 0–60 | START/SPLIT: the strongest tag must lead the next by this much to be confident. *Client* |
| `STARTRSSIMIN` | dBm | `-80` | -127–0 | START: a tag weaker than this is never confident. *Client* |
| `SPLITRSSIMIN` | dBm | `-70` | -127–0 | SPLIT: the same for the split station. *Client* |
| `FINISHRSSIMIN` | dBm | `-90` | -127–0 | Finish: the expected racer's tag must be at least this strong to confirm the result |
| `STARTBOUNCE` | ms | `2000` | 0–60000 | START/SPLIT: a second trigger on the same input this soon is a bounce. *Client* |
| `IDENTWAIT` | ms | `3000` | 0–30000 | START/SPLIT: when the tag is ambiguous, wait up to this long for a clearer reading before sending. The time itself is fixed at the trigger. *Client* |
| `STARTIN` | GPIO | `0` | `0` or an input pin | Where the start comes from. `0` = START over LoRa. A GPIO number = a start gate or photocell wired to the master (e.g. a wireless ALGE receiver): that input is the start instead of a finish, starts over LoRa are ignored, no tag is read at the start, so results are matched by queue order as in `NOCHIP` whatever `MODE` says. Also the heat start in paraslalom. Set the input's edge with `IN<gpio>` |
| `RSSIALPHA` | decimal | `0.30` | 0.01–1 | RSSI smoothing (1 = no smoothing). *Client* |
| `DNFSUSPECT` | ms | `180000` | 1000–86400000 | Finish: a queued racer whose tag has been silent this long is skipped when guessing |
| `ORPHANDEBOUNCE` | ms | `2000` | 0–60000 | Finish: a second finish without a matching start on the same input this soon is a bounce |
| `EXPECTEDMAXAGE` | ms | `600000` | 10000–86400000 | A racer on course longer than this is removed from the queue |

### Diagnostics

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `LOOPWARN` | ms | `500` | 10–60000 | Log a warning when one main-loop pass takes longer. *Client* |
| `HEAPLOG` | ms | `10000` | 1000–3600000 | Free-memory log interval. *Client* |
| `DISPLAYMIN` | ms | `1000` | 50–60000 | Minimum time between redraws of the board's own OLED. *Client* |
| `PRUNEBEACON` | ms | `300` | 50–60000 | How often tags are checked for having gone. *Client* |
| `PRUNEEXPECTED` | ms | `1000` | 100–60000 | How often the queue is checked against `EXPECTEDMAXAGE` |

### Table sizes

| Name | Default | Range | Description |
|---|---|---|---|
| `MAXBEACONS` | `20` | 1–100 | Tags tracked at once. *Client* |
| `MAXPEERS` | `8` | 1–32 | Other units tracked |
| `MAXEXPECTEDRACERS` | `5` | 1–50 | Racers on course at once (oldest is dropped when full) |
| `MAXRESULTS` | `40` | 1–500 | Stored results (oldest is dropped when full) |
| `MAXPERSONALBESTS` | `30` | 1–500 | Personal bests |

### Paraslalom and speed

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `TIMINGMODE` | text | `STANDARD` | `STANDARD` `PARASLALOM` `SPEED` | Timing engine. Setting it (even to the same value) ends any heat or measurement in progress and starts the cooldown |
| `PARADNFMS` | ms | `500` | 0–60000 | Largest gap shown; also how long to wait for the second lane |
| `PARACOOLDOWN` | ms | `10000` | 0–600000 | Nothing accepted this long after a heat ends |
| `PARALANEA` | GPIO | `5` | photocell pin | Lane A input. Must differ from `PARALANEB` |
| `PARALANEB` | GPIO | `7` | photocell pin | Lane B input |
| `SPEEDGATE1` | GPIO | `5` | photocell pin | First speed gate. Must differ from `SPEEDGATE2` |
| `SPEEDGATE2` | GPIO | `7` | photocell pin | Second speed gate |
| `SPEEDDIST` | dm | `20` | 1–10000 | Distance between the gates (20 dm = 2 m) |
| `SPEEDTIMEOUT` | ms | `10000` | 100–600000 | Discard a measurement when the second gate does not follow within this |
| `SPEEDCOOLDOWN` | ms | `2000` | 0–600000 | Nothing accepted this long after a measurement |

Photocell pins are `2, 3, 4, 5, 6, 7, 38, 39, 40`. Offer exactly these in a dropdown.

### Trigger inputs

What is wired to each input. *Client*: every unit uses the same table, so all units must be wired alike. A change takes effect at once, no restart. GPIO0 is not in the list: it is always the PRG button.

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `IN2` | text | `CELL` | `OFF` `CELL` `CELLRISE` `BUTTON` | GPIO2 (timing PCB: U6 OUT2) |
| `IN3` | text | `CELL` | same | GPIO3 (U6 OUT1) |
| `IN4` | text | `OFF` | same | GPIO4 (U1 OUT4) |
| `IN5` | text | `CELL` | same | GPIO5 (U1 OUT3) |
| `IN6` | text | `CELL` | same | GPIO6 (U1 OUT2) |
| `IN7` | text | `CELL` | same | GPIO7 (U1 OUT1) |
| `IN38` | text | `CELL` | same | GPIO38 (older units) |
| `IN39` | text | `BUTTON` | same | GPIO39 (U6 OUT3) |
| `IN40` | text | `BUTTON` | same | GPIO40 (U6 OUT4) |

- `OFF`: ignored.
- `CELL`: photocell, triggers on the falling edge (the opto board pulls the GPIO low when current flows through its input). `DEBOUNCE` applies.
- `CELLRISE`: photocell that triggers on the rising edge instead, for a sensor whose output switches the other way.
- `BUTTON`: a push button that works like the PRG button: a test photocell on START/SPLIT, the heat start in paraslalom on the master. Fixed 200 ms debounce.

`PARALANEA/B` and `SPEEDGATE1/2` only trigger on an input that is set to `CELL` or `CELLRISE`.

### SUPERDEBUG

| Name | Type | Default | Range | Description |
|---|---|---|---|---|
| `SUPERDEBUGTIMEOUT` | ms | `600000` | 1000–3600000 | Upper limit for a whole fetch |
| `SUPERDEBUGPEERWAIT` | ms | `5000` | 500–600000 | How long a silent unit is waited for before asking again (up to `MAXRETRIES` times) and then skipping it |

### Result labels

| Name | Type | Default | Description |
|---|---|---|---|
| `CONSENSUSLABEL` | 0/1 | `1` | Show the tag that split and finish agreed on for a flagged result, see [6](#6-how-a-result-is-decided) |

`SUPERDEBUG` (0/1/2, default 1) can be set but is not listed in the dump and is not saved: it is back to 1 after a restart. It is synced to the clients.

### Not settings
The LoRa radio parameters (868 MHz, SF7, 125 kHz, CR 4/7, sync word 0x12) must be identical on every unit and are fixed in the firmware.

---

## 6. How a result is decided

Racers **never overtake** on the course, so the order in which they leave the start is the order in which they finish. The queue of racers on course is the ground truth; tags are only used to confirm who is who.

1. **START** reports the tag it believes left (the strongest one nearby). That labels the racer in the queue.
2. **SPLIT** (optional) always stamps the oldest racer without a split time. If it saw a tag confidently and it is not the label, that is remembered as a contradiction. Queue order is never changed.
3. **Finish**, in `HYBRID`/`STRICT`: the first racer in queue order whose own tag is present at `FINISHRSSIMIN` or stronger is the finisher. In `HYBRID` (and `NOCHIP`), when no tag confirms anyone, the finisher is guessed from queue order (skipping racers whose tag has been silent for `DNFSUSPECT`, and preferring one whose time is plausible against their personal best). `STRICT` never guesses: such a finish becomes `NOSTART`.

| Status | Meaning | Display |
|---|---|---|
| `OK` | The finish confirmed the label and nothing contradicted it | `38.09 20` |
| `UNCERTAIN` | The finish confirmed the label, but the split saw someone else | `38.09 *20` |
| `ESTIMATED` | No tag confirmed the finisher; taken from queue order | `38.09 *20` |
| `NOCHIP` | `MODE=NOCHIP`: queue order only, no identities | `38.09` |
| `NOSTART` | A finish with nobody on course | not shown |

Only `OK` results are compared with (`+`/`-`) and can improve a personal best.

**Consensus label (`CONSENSUSLABEL=1`).** For an `UNCERTAIN` or `ESTIMATED` result, when the split confidently saw tag X (not START's label) and X is also the strongest tag at the finish (at `FINISHRSSIMIN` or stronger), X is shown instead of START's label — still with `*`, the status is unchanged. Example: START reported 99, split and finish both saw 22: the display shows `*22` instead of `*99`.

---

## 7. Split stations

A unit becomes a SPLIT station when GPIO47 is connected to GND at power-on (open = START). It reports a crossing exactly like START; the master stamps the oldest racer without a split time, see [6](#6-how-a-result-is-decided).

With `SPLITLIVE=1` the split is shown at once:
```
EVT,S 45.20 22
```
`S`, the time since that racer's start and the racer's tag (START's label). The number gets a `*` when the split saw a different tag than the label. The split is repeated just before the finish time (see [3](#3-master--display)), whatever `SPLITLIVE` is.

---

## 8. Paraslalom

`TIMINGMODE=PARASLALOM`. Two lanes finish on the master (`PARALANEA`, `PARALANEB`), one shared start: a crossing from START or a button on the master (PRG or an input set to `BUTTON`). Nothing is stored. Split crossings are ignored in this mode.

One line per heat:
```
EVT,A 14.00 B +0.34
EVT,B WIN A +0.50
```
Winner, the winner's time (or `WIN` when no start was recorded — the winner and gap are still right, they only depend on the two finishes), loser and gap `S.hh`. An exact tie goes to A with `+0.00`. A gap larger than `PARADNFMS` is shown as `PARADNFMS`. When only one lane finishes, the result is sent `PARADNFMS` after it with the gap at `PARADNFMS`. For `PARACOOLDOWN` after a heat nothing is accepted (bounce guard); a new start while a heat is running drops that heat.

---

## 9. Speed

`TIMINGMODE=SPEED`. Two gates on the master (`SPEEDGATE1`, `SPEEDGATE2`), `SPEEDDIST` decimeters apart, either direction. Nothing is stored.
```
EVT,36.0 km/h
```
When the second gate does not follow within `SPEEDTIMEOUT` the measurement is dropped silently. The same gate twice is ignored; for `SPEEDCOOLDOWN` after a measurement nothing is accepted.

---

## 10. Firmware update over WiFi (OTA)

`SET,<seq>,OTAMODE,1` is acknowledged, then the display receives
```
EVT,master
EVT,Flash
```
and the master stops timing, joins the saved WiFi network or opens the WiFi setup portal `FUTT-Update`, and waits for an upload from the Arduino IDE to the network port `futt-master`. After the upload it restarts by itself; otherwise only a power cycle ends this mode. The saved WiFi network is kept between updates. There is no password on the portal or the upload: use it only in a supervised setting.

---

## 11. SUPERDEBUG

Every unit keeps its latest 200 log lines in RAM, each prefixed with the synced time, so the logs of all units can be lined up. Normal logging is unaffected.

- Level 1 (default, from power-on): event lines only (`CROSSING`, `QUEUE`, `SPLIT`, `RESULT`, `TIMESYNC`, `ACK`, `PEER`, `PARA`, `SPEED`).
- Level 2: every line. Level 0: off. Set with `SET,<seq>,SUPERDEBUG,<0|1|2>`; it is sent to the clients with the other client settings.

`SET,<seq>,SUPERDEBUGFETCH,1` makes the master print (as `DBG` lines and on USB):
```
DBG,===== SUPERDEBUG DUMP START =====
DBG,--- MASTER (70AF09D43BC0) ---
DBG,<synced ms> <line>
DBG,--- AA0000000001 ---
DBG,<synced ms> <line>
DBG,--- AA0000000002 (INCOMPLETE) ---
DBG,===== SUPERDEBUG DUMP END =====
```
The master's own buffer comes first. Then each online client is asked in turn for its buffer, which it sends in acknowledged chunks; each block is printed when that client is done. A client that stops answering is asked again (`SUPERDEBUGPEERWAIT`, up to `MAXRETRIES` times) and then skipped and marked `(INCOMPLETE)`. Each buffer is cleared once sent and keeps collecting.

Transfer is slow: about 80 bytes per second, so a full level-1 buffer (around 15 kB) takes about three minutes per client and uses far more airtime than normal operation. Crossings always go before log chunks.

---

## 12. Example flows

**Start-up**
```
Master → RDY,MASTER
Display → GET,1,VERSION
Master → VER,1,FW=1.12.0;PROTO=A3;ROLE=MASTER
Display → GET,2,SETTINGS
Master → CFG,2,MODE=HYBRID
         ... one line per setting ...
         CFG,2,END
```

**A finish with a personal best**
```
Master → EVT,+01.67
Master → EVT,15.30 22
```

**A racer with a split, identity not confirmed**
```
Master → EVT,S 08.09 *22
Master → EVT,17.19 *22
```

**Checking the stations**
```
Display → GET,3,PEERS
Master → PEER,3,COUNT=2
         PEER,3,MAC=AA0000000001;ROLE=START;ONLINE=1;LASTSEEN=842;FW=1.12.0;CONFIG=OK
         PEER,3,MAC=AA0000000002;ROLE=SPLIT;ONLINE=1;LASTSEEN=12040;FW=1.12.0;CONFIG=PENDING
```

**Shrinking a table that holds more**
```
Display → SET,4,MAXRESULTS,5
Master → ACK,4,OK
         (restart)
Master → RDY,MASTER
```

---

## 13. Menu

The master has three buttons: **SEL** is the PRG button (GPIO0), **MINUS** and **PLUS** are the first and second input set to `BUTTON` (in the order 2, 3, 4, 5, 6, 7, 38, 39, 40 — GPIO39 and GPIO40 with the default settings). The menu itself runs on the display and is drawn on the panel over the result rows.

**Menu closed.** A long press (1 s) on SEL opens it (`MENU,OPEN`). In standard timing MINUS is a manual start (like `STARTIN`: no tag) and PLUS a manual finish; SEL strikes the racer closest to the finish, who did not finish: `EVT,DNF<tag>` is sent, nothing is stored, and the next finish goes to the next racer (ignored for 1.5 s after the menu closed). In paraslalom SEL and MINUS start a heat; otherwise a press is only logged. MINUS and PLUS are acted on as soon as they are pressed, SEL when it is released; the time is always when the button went down. So holding SEL to open the menu never starts a heat. An input that is `STARTIN` is always a start, never a menu button.

**Menu open.** Presses go to the display as `BTN` and do nothing in timing.

| Button | On a status page | On a setting |
|---|---|---|
| SEL short | next item | next item; an unsaved change is dropped |
| SEL long | close | save the changed value (`SET` as from the web page, the result is shown); with nothing changed: close |
| MINUS / PLUS | previous / next item | change the value (choices cycle). Held: repeats, 10× steps after 10 repeats |

Closing from the display sends `SET,<seq>,MENU,0`. The display closes after 30 s without a press; the master after a minute.

**Items** (only those for the current `TIMINGMODE`):
- Status: clients online, timing (mode, match mode, racers on course, start source), inputs (live, from `INP`), WiFi and the display's IP address, firmware versions.
- The display's own setting (standard): running time on the top row, on or off.
- Settings: `TIMINGMODE`; standard: `MODE`, `STARTIN`, `MINTIME`, `NORMTIME`, `EXPECTEDMAXAGE`; paraslalom: `STARTIN`, `PARALANEA`, `PARALANEB`, `PARADNFMS`, `PARACOOLDOWN`; speed: `SPEEDGATE1`, `SPEEDGATE2`, `SPEEDDIST`, `SPEEDTIMEOUT`, `SPEEDCOOLDOWN`. Times are shown and stepped in seconds, `SPEEDDIST` in meters.
- Inputs (`STARTIN`, lanes, gates) are shown by the socket they are wired to on the box and only those are offered: GPIO7/6/5 = ALGE 1/2/3, GPIO3/2 = Omron 1/2 (`STARTIN` also LoRa). The web page offers every input.
