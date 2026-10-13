#pragma once
// The display's own log: USB serial plus a ring of the latest lines that
// the web page shows. Lines look like "[hh:mm:ss] [TAG] message".
//
// Tags: SYS, WIFI, OTA, WEB, IN (from master), OUT (to master), DBG (the
// master's mirrored log), ACK, WARN, SHEETS.

#include <Arduino.h>

void logLine(const char* tag, const String& msg);

// Time since boot as hh:mm:ss.
String uptimeText();

// The whole ring, oldest first, one line per row.
String logText();
