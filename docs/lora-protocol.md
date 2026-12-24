# FUTT LoRa protocol

Firmware 1.11.0, protocol version `0xA3`. Defined in `firmware/FUTT/src/protocol.h`.

## Radio

868.0 MHz, 125 kHz bandwidth, spreading factor 7, coding rate 4/7, sync word `0x12`, explicit header, radio CRC on. These are fixed in `hw_config.h` and must be identical on all units.

## Frames

Every frame is a 10-byte header, a body whose size is fixed per frame type, and a 4-byte check over header and body. There are exactly two frame sizes:

| Size | Body | Airtime (SF7) |
|---|---|---|
| 22 bytes (short) | 8 bytes | ~92 ms |
| 33 bytes (long) | 19 bytes | ~121 ms |

The exact airtimes are printed at boot (`[RADIO] LoRa ready ...`). A frame whose length does not match its type is rejected.

All multi-byte fields are little endian.

### Check and system password

The check is the first 4 bytes of HMAC-SHA256 over header and body, keyed with the **system password** (set in each unit's setup portal; `FUTT` when none is set). Units only accept frames whose check matches their own password, so two FUTT systems in the same place do not see each other, and frames cannot be forged without the password. A repeated old frame is caught by the sequence numbers. The radio's own CRC-16 still catches damaged frames, so a failing check almost always means another system or a unit with a different password: the receiver counts these and logs a warning at most every 30 s.

Every unit shows a 4-digit **system key** at boot (OLED and USB log) and on the setup page, derived from the password: units with the same key work together.

### Header

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | protocol version, `0xA3` |
| 1 | 1 | frame type |
| 2 | 6 | sender MAC (WiFi station MAC) |
| 8 | 2 | sequence number (0 for fire-and-forget frames) |

A frame from firmware before 1.5 (first byte 2–9) is reported as `sender runs firmware older than 1.5`; any other unknown first byte as `different protocol version`. Such frames are ignored. All units must run the same firmware.

### Frame types

| Type | Name | Size | Direction | Reliable |
|---|---|---|---|---|
| 1 | Ack | short | any → any | |
| 2 | TimeSync | short | master → all | |
| 3 | SyncRequest | short | client → master | |
| 4 | SyncReply | short | client → master | |
| 5 | Crossing | long | client → master | yes |
| 6 | ConfigValues | long | master → all | |
| 7 | DumpRequest | short | master → one client | |
| 8 | LogChunk | long | client → master | yes |

### Bodies

**Ack** — `target[6]` (who sent the acknowledged frame), `ackedSeq u16`.

**TimeSync** — `masterMillis u32` (master clock just before sending), `configHash u16` (client settings the master wants), 2 reserved.

**SyncRequest** — 8 reserved bytes.

**SyncReply** — `configHash u16` (client settings this client runs), `role u8` (0 START, 1 SPLIT), `fwMajor u8`, `fwMinor u8`, `fwPatch u8`, `batteryMv u16` (the client's battery voltage, 0 = not measured or no battery; older firmware sends 0 here).

**Crossing** — `syncedTime u32` (trigger time in master clock), `major u16`, `minor u16`, `rssi i8`, `candidates u8` (tags present), `lane u8` (GPIO, 0 = PRG button), `margin i8` (dB to the runner-up, 127 = none), `flags u8` (`0x01` has tag, `0x02` uncertain), `role u8`, 5 reserved.

**ConfigValues** — `configHash u16`, `total u8` (values in the full set), `count u8` (entries in this frame, 1–3), then 3 × (`wireId u8`, `value u32`). Float settings are sent as their IEEE-754 bits. Wire ids are listed in `settings_table.cpp` and are never reused.

**DumpRequest** — `target[6]`, 2 reserved.

**LogChunk** — `len u8`, `flags u8` (`0x01` last chunk), `text[17]`.

## Reliable delivery

Crossing and LogChunk frames carry a sequence number from a per-unit counter that starts at a random value at boot and skips 0. The sender keeps one such frame in flight and resends it after `ACKTIMEOUT` + random 0..`ACKJITTER` ms until an Ack with that number arrives or `MAXRETRIES` resends have failed. Crossings are queued ahead of log chunks.

The master acknowledges every Crossing and LogChunk, including repeats. A repeat (same number as the last one from that unit) is not handled again. A number further ahead means frames were lost; a number behind means the unit restarted. A unit's tracking is reset when it goes offline.

Only the master acknowledges, and the master itself never sends reliable frames.

## Time sync

The master's `millis()` is the race clock. The master sends TimeSync 3 s after boot, every `SYNCINTERVAL`, and within 5 s of a SyncRequest. A client sets

`offset = masterMillis + airtime(22-byte frame) − local millis at the receive interrupt`

and from then on converts its trigger times with it. The airtime term accounts for the time the frame spends on air after the master read its clock.

Each client answers each TimeSync with a SyncReply: START at once, SPLIT after `SPLITACKDELAY` so the two answers never overlap. A client sends SyncRequest every 15 s until it is synced, and again when it has heard no TimeSync for `PEERTIMEOUT`. A client that is not synced does not send crossings.

## Client settings

Settings flagged as synced in `settings_table.cpp` are used by START/SPLIT. Their hash (CRC-32 over wire id and value of each, folded to 16 bits) is in every TimeSync and SyncReply.

The master broadcasts all synced values (ConfigValues, three per frame, 250 ms apart, not within 400 ms after a TimeSync) 2 s after one of them changes, and when a SyncReply shows a different hash (at most every 10 s). A client collects the values of one hash and applies them only when the set is complete, every value is valid and the set hashes to the announced value. If part of a broadcast is missing after 3 s, the client sends a SyncRequest, which leads to a new SyncReply and a resend.

## SUPERDEBUG transfer

The master sends DumpRequest to one client at a time. The client sends its buffer as LogChunk frames, the last one flagged. Text is newline-separated lines. The master asks again after `SUPERDEBUGPEERWAIT` without progress (up to `MAXRETRIES` times) and then moves on.

## Airtime budget

The 868.0–868.6 MHz band allows 1% duty cycle (36 s per hour per unit). Normal operation stays far below: per `SYNCINTERVAL` the master sends one TimeSync and each client one SyncReply (~92 ms each), and per crossing one Crossing (~121 ms) plus one Ack (~92 ms). A config broadcast is 8 long frames (~1 s), and only happens on changes. A SUPERDEBUG fetch is the exception and can use minutes of airtime.
