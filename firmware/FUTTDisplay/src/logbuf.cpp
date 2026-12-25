#include "logbuf.h"

static const int kLogLines = 500;
static String gLines[kLogLines];
static int gHead = 0;
static unsigned long gCount = 0;  // lines since boot

String uptimeText() {
  unsigned long s = millis() / 1000;
  char buf[16];
  snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
  return String(buf);
}

void logLine(const char* tag, const String& msg) {
  String line = "[" + uptimeText() + "] [" + tag + "] " + msg;
  Serial.println(line);
  gLines[gHead] = line;
  gHead = (gHead + 1) % kLogLines;
  gCount++;
}

String logText() {
  String out;
  out.reserve(kLogLines * 60);
  for (int i = 0; i < kLogLines; i++) {
    const String& line = gLines[(gHead + i) % kLogLines];
    if (line.length() == 0) continue;
    out += line;
    out += "\n";
  }
  return out;
}

String logTextFrom(unsigned long from) {
  unsigned long oldest = gCount > (unsigned long)kLogLines ? gCount - kLogLines : 0;
  if (from < oldest || from > gCount) from = oldest;
  String out;
  out.reserve(32 + (gCount - from) * 60);
  out += String(gCount) + " " + String(from) + "\n";
  for (unsigned long n = from; n < gCount; n++) {
    out += gLines[n % kLogLines];
    out += "\n";
  }
  return out;
}
