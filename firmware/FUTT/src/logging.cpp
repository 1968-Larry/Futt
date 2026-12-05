#include "logging.h"

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

#include "device.h"
#include "display_link.h"
#include "../hw_config.h"
#include "superdebug.h"

static const char* catTag(LogCat cat) {
  switch (cat) {
    case LogCat::System:
      return "SYSTEM";
    case LogCat::Diag:
      return "DIAG";
    case LogCat::Beacon:
      return "BEACON";
    case LogCat::Crossing:
      return "CROSSING";
    case LogCat::Queue:
      return "QUEUE";
    case LogCat::Split:
      return "SPLIT";
    case LogCat::Result:
      return "RESULT";
    case LogCat::TimeSync:
      return "TIMESYNC";
    case LogCat::Radio:
      return "RADIO";
    case LogCat::Ack:
      return "ACK";
    case LogCat::Peer:
      return "PEER";
    case LogCat::Config:
      return "CONFIG";
    case LogCat::Display:
      return "DISPLAY";
    case LogCat::Para:
      return "PARA";
    case LogCat::Speed:
      return "SPEED";
    case LogCat::SuperDebug:
      return "SUPERDEBUG";
    case LogCat::Clock:
      return "CLOCK";
  }
  return "LOG";
}

bool logCatIsEvent(LogCat cat) {
  switch (cat) {
    case LogCat::Crossing:
    case LogCat::Queue:
    case LogCat::Split:
    case LogCat::Result:
    case LogCat::TimeSync:
    case LogCat::Ack:
    case LogCat::Peer:
    case LogCat::Para:
    case LogCat::Speed:
      return true;
    default:
      return false;
  }
}

void logMsg(LogCat cat, const char* fmt, ...) {
  char line[200];
  int prefix = snprintf(line, sizeof(line), "[%s] ", catTag(cat));
  va_list args;
  va_start(args, fmt);
  vsnprintf(line + prefix, sizeof(line) - prefix, fmt, args);
  va_end(args);

  // One log call is always exactly one line on every output.
  for (char* p = line; *p != '\0'; p++) {
    if (*p == '\n' || *p == '\r') *p = ' ';
  }

  if (hwcfg::kUsbLogEnabled) Serial.println(line);
  if (isMaster()) displaySendDebug(line);
  superDebugCapture(cat, line);
}
