#pragma once
// Logging. Every line goes to USB serial, is mirrored to the external
// display as DBG,<line> on the master, and may be captured by SUPERDEBUG.
//
// Thread rule: only call logMsg() from the main loop task. The BLE scan
// callback runs on another task and must never log (it records SEEN/RESEEN
// flags instead, which the main loop logs later).

#include <stdint.h>

enum class LogCat : uint8_t {
  System,
  Diag,
  Beacon,
  Crossing,
  Queue,
  Split,
  Result,
  TimeSync,
  Radio,
  Ack,
  Peer,
  Config,
  Display,
  Para,
  Speed,
  SuperDebug,
  Clock,
};

// Categories SUPERDEBUG keeps at level 1: the events needed to line up what
// the different units saw around the same moment.
bool logCatIsEvent(LogCat cat);

void logMsg(LogCat cat, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
