#pragma once
// Small shared enums and value types. No Arduino dependencies, so the
// race logic that uses them can be unit tested on a PC.

#include <stdint.h>

enum class Role : uint8_t {
  Start = 0,   // start station (client)
  Split = 1,   // intermediate-time station (client, jumper on kSplitRolePin)
  Finish = 2,  // finish station = master, the only unit with the display
};

// MODE setting: how a finish is matched to a racer in standard timing.
enum class MatchMode : uint8_t {
  Strict = 0,  // a result needs a BLE-confirmed match, never a guess
  Hybrid = 1,  // BLE match first, otherwise guess from queue order
  NoChip = 2,  // BLE is ignored, pure queue order, no identities
};

// TIMINGMODE setting: which timing engine the master runs.
enum class TimingMode : uint8_t {
  Standard = 0,
  Paraslalom = 1,
  Speed = 2,
};

// IN<gpio> settings: what is wired to each trigger input. The opto boards
// pull the GPIO low while current flows through their input.
enum class InputUse : uint8_t {
  Off = 0,       // ignored
  Cell = 1,      // photocell, triggers on the falling edge
  CellRise = 2,  // photocell, triggers on the rising edge
  Button = 3,    // push button, acts like the PRG button
};

enum class ResultStatus : uint8_t {
  Ok = 0,         // finish confirmed the expected tag and nothing contradicted it
  Uncertain = 1,  // finish confirmed the tag, but a split saw a different one
  Estimated = 2,  // no tag confirmed at finish, identity taken from queue order
  NoChip = 3,     // NOCHIP mode, no identity at all
  NoStart = 4,    // finish trigger with nobody in the queue
};

// One BLE tag seen around a trigger.
struct Candidate {
  uint16_t major;
  uint16_t minor;
  int16_t rssi;    // smoothed RSSI, dBm
  uint32_t ageMs;  // time since the tag was last heard
};

// Sentinel for "no runner-up candidate to compare against".
static const int8_t kNoMargin = 127;
