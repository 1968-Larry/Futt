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

// For the web page, which polls: only the lines from number `from` on (lines
// are counted from boot). First a row "<next> <first>": the number to ask
// for next time, and the number of the first line that follows. Everything
// that is left if `from` is unknown or already overwritten.
String logTextFrom(unsigned long from);
