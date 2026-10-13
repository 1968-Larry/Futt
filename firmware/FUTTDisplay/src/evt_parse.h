#pragma once
// Classifies the text of an EVT,<text> line from the master (see
// docs/display-api.md) so it can be stored and drawn the right way.
// Pure logic, unit tested on the host.

#include <Arduino.h>

enum class EvtKind : uint8_t {
  Finish,      // "<time>[ <tag>]"               e.g. "38.09 *20"
  Diff,        // "+<time>" / "-<time>"          comparison with the personal best
  Split,       // "S <time>[ <tag>]"             e.g. "S 22.85 20"
  Paraslalom,  // "<W> <time|WIN> <L> +<margin>" e.g. "A 14.00 B +0.34"
  Speed,       // "<value> km/h"                 e.g. "36.0 km/h"
  Other,       // anything else (OTA notice etc.): shown, never stored
};

struct EvtInfo {
  EvtKind kind;
  String time;    // Finish/Split/Diff: the time; Paraslalom: winner time or WIN; Speed: value
  String tag;     // racer number without '*', empty when there is no identity
  bool flagged;   // '*' before the number: identity not confirmed
  String lane;    // Paraslalom: winner lane
  String lane2;   // Paraslalom: loser lane
  String margin;  // Paraslalom: margin without '+'
};

// "SS.hh" or "MM:SS.hh" (minutes may have more than two digits).
bool isRaceTime(const String& text);

EvtInfo parseEvt(const String& text);
