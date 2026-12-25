#include "display_link.h"

#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hw_config.h"
#include "app.h"
#include "board.h"
#include "civil_time.h"
#include "config_sync.h"
#include "device.h"
#include "finish_station.h"
#include "logging.h"
#include "menu_buttons.h"
#include "ota.h"
#include "peers.h"
#include "persist.h"
#include "rtc.h"
#include "settings.h"
#include "superdebug.h"
#include "text_format.h"
#include "version.h"

static const int kQueueSize = 40;
static const int kMaxPerLoop = 5;
static const int kMaxLine = 120;
static const int kMaxFields = 64;  // GET,<seq>,RESULTS plus up to 50 filter numbers
static const int kMaxResultFilter = 50;

static char gQueue[kQueueSize][kMaxLine + 1];
static int gQueueCount = 0;
static char gRx[kMaxLine + 1];
static int gRxLen = 0;
static bool gRxOverflow = false;
static bool gStarted = false;

// ---------- Output ----------

static void sendLine(const char* text) {
  if (!gStarted) return;
  DisplaySerial.println(text);
}

void displaySendReady() {
  sendLine("RDY,MASTER");
  Serial.println("[DISPLAY] -> RDY,MASTER");
}

void displaySendEvent(const char* line) {
  char out[kMaxLine + 8];
  snprintf(out, sizeof(out), "EVT,%s", line);
  sendLine(out);
  Serial.printf("[DISPLAY] -> %s\n", out);
}

void displaySendDebug(const char* line) {
  if (!gStarted) return;
  DisplaySerial.print("DBG,");
  DisplaySerial.println(line);
}

void displayPushQueueCount(int count) {
  char out[24];
  snprintf(out, sizeof(out), "QUE,%d", count);
  sendLine(out);
}

void displayPushRunning(bool running, uint32_t elapsedMs, const char* tag) {
  if (!running) {
    sendLine("RUN,-");
    return;
  }
  while (*tag == ' ') tag++;
  char out[40];
  snprintf(out, sizeof(out), "RUN,%lu%s%s", (unsigned long)elapsedMs, *tag ? "," : "", tag);
  sendLine(out);
}

void displayPushPeerStatus(const uint8_t* mac, bool online, uint16_t batteryMv) {
  char text[13];
  macToStr(mac, text);
  char out[40];
  snprintf(out, sizeof(out), "CLI,%s,%d,%u", text, online ? 1 : 0, (unsigned)batteryMv);
  sendLine(out);
}

static void ackOk(unsigned seq) {
  char out[24];
  snprintf(out, sizeof(out), "ACK,%u,OK", seq);
  sendLine(out);
}

static void ackErr(unsigned seq, const char* reason) {
  char out[kMaxLine + 24];
  snprintf(out, sizeof(out), "ACK,%u,ERR,%s", seq, reason);
  sendLine(out);
}

// ---------- GET replies ----------

static void replyStatus(unsigned seq, const char* filter) {
  bool all = strcmp(filter, "ALL") == 0;
  uint8_t filterMac[6];
  bool filterOk = all || macFromStr(filter, filterMac);
  int matches = 0;
  for (int i = 0; i < peersCount(); i++) {
    if (all || (filterOk && macEquals(peersAt(i).mac, filterMac))) matches++;
  }
  char out[96];
  snprintf(out, sizeof(out), "STA,%u,COUNT=%d", seq, matches);
  sendLine(out);

  uint32_t now = millis();
  for (int i = 0; i < peersCount(); i++) {
    const PeerInfo& p = peersAt(i);
    if (!all && !(filterOk && macEquals(p.mac, filterMac))) continue;
    char mac[13];
    macToStr(p.mac, mac);
    unsigned long ago = p.everSeen ? (unsigned long)(now - p.lastSeenMs) : 0UL;
    snprintf(out, sizeof(out), "STA,%u,MAC=%s;ONLINE=%d;LASTSEEN=%lu", seq, mac, p.online ? 1 : 0,
             ago);
    sendLine(out);
  }
}

static void replySettings(unsigned seq) {
  char out[96];
  char value[32];
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    if (def.flags & kSettingHidden) continue;
    settingFormatCurrent(def, value, sizeof(value));
    snprintf(out, sizeof(out), "CFG,%u,%s=%s", seq, def.name, value);
    sendLine(out);
  }
  snprintf(out, sizeof(out), "CFG,%u,END", seq);
  sendLine(out);
}

// GET,<seq>,RESULTS[,<minor>,...]: completed results only (NOSTART rows
// have no time), optionally only the listed tag numbers.
static void replyResults(unsigned seq, char** fields, int fieldCount) {
  uint16_t filter[kMaxResultFilter];
  int filterCount = 0;
  for (int f = 3; f < fieldCount && filterCount < kMaxResultFilter; f++) {
    if (fields[f][0] == '\0') continue;
    filter[filterCount++] = (uint16_t)atoi(fields[f]);
  }

  const ResultStore& results = finishResults();
  int matches = 0;
  for (int pass = 0; pass < 2; pass++) {
    char out[96];
    if (pass == 1) {
      snprintf(out, sizeof(out), "RES,%u,COUNT=%d", seq, matches);
      sendLine(out);
    }
    for (int i = 0; i < results.count(); i++) {
      const ResultRow& row = results.at(i);
      if (!row.hasStart) continue;
      bool wanted = filterCount == 0;
      for (int f = 0; f < filterCount && !wanted; f++) wanted = filter[f] == row.minor;
      if (!wanted) continue;
      if (pass == 0) {
        matches++;
        continue;
      }
      char timeText[16];
      formatRaceTime(row.finishSyncedMs - row.startSyncedMs, timeText, sizeof(timeText));
      snprintf(out, sizeof(out), "RES,%u,%u,%s,%s", seq, row.minor, timeText,
               statusName(row.status));
      sendLine(out);
    }
  }
  char end[24];
  snprintf(end, sizeof(end), "RES,%u,END", seq);
  sendLine(end);
}

static void replyVersion(unsigned seq) {
  char out[96];
  snprintf(out, sizeof(out), "VER,%u,FW=%s;PROTO=%02X;ROLE=%s", seq, FW_VERSION_STRING,
           LORA_PROTOCOL_VERSION, roleName(gDevice.role));
  sendLine(out);
}

static void replyPeers(unsigned seq) {
  char out[128];
  snprintf(out, sizeof(out), "PEER,%u,COUNT=%d", seq, peersCount());
  sendLine(out);
  uint32_t now = millis();
  for (int i = 0; i < peersCount(); i++) {
    const PeerInfo& p = peersAt(i);
    char mac[13];
    macToStr(p.mac, mac);
    char fw[16];
    if (p.hasInfo) {
      snprintf(fw, sizeof(fw), "%u.%u.%u", p.fw[0], p.fw[1], p.fw[2]);
    } else {
      snprintf(fw, sizeof(fw), "?");
    }
    unsigned long ago = p.everSeen ? (unsigned long)(now - p.lastSeenMs) : 0UL;
    snprintf(out, sizeof(out),
             "PEER,%u,MAC=%s;ROLE=%s;ONLINE=%d;LASTSEEN=%lu;FW=%s;CONFIG=%s;BATT=%u", seq, mac,
             p.hasInfo ? roleName(p.role) : "?", p.online ? 1 : 0, ago, fw,
             configSyncPeerInSync(p) ? "OK" : "PENDING", (unsigned)p.batteryMv);
    sendLine(out);
  }
}

// GET,<seq>,CLOCK: the RTC read now, not the carried-forward time.
static void replyClock(unsigned seq) {
  uint32_t epoch;
  if (!rtcPresent()) {
    ackErr(seq, "no RTC");
    return;
  }
  if (!rtcReadNow(&epoch)) {
    ackErr(seq, "RTC read failed");
    return;
  }
  char iso[24];
  formatIsoUtc(epoch, iso, sizeof(iso));
  char out[64];
  snprintf(out, sizeof(out), "CLOCK,%u,%s,VALID=%d", seq, iso, rtcValid() ? 1 : 0);
  sendLine(out);
}

// SET,<seq>,CLOCK,<YYYY-MM-DDTHH:MM:SSZ>
static void setClock(unsigned seq, const char* value) {
  uint32_t epoch;
  if (!parseIsoUtc(value, &epoch)) {
    ackErr(seq, "expected YYYY-MM-DDTHH:MM:SSZ");
    return;
  }
  if (!rtcPresent()) {
    ackErr(seq, "no RTC");
    return;
  }
  uint32_t before = 0;
  bool wasValid = rtcValid() && rtcNow(&before);
  if (!rtcSet(epoch)) {
    ackErr(seq, "RTC write failed");
    logMsg(LogCat::Clock, "SET CLOCK %s: write failed", value);
    return;
  }
  ackOk(seq);
  if (wasValid) {
    logMsg(LogCat::Clock, "Clock set to %s (was off by %ld s)", value,
           (long)((int64_t)before - (int64_t)epoch));
  } else {
    logMsg(LogCat::Clock, "Clock set to %s (was not set)", value);
  }
}

void displaySendMenu(bool open) {
  sendLine(open ? "MENU,OPEN" : "MENU,CLOSE");
}

void displaySendButton(const char* role, const char* action) {
  char out[32];
  snprintf(out, sizeof(out), "BTN,%s,%s", role, action);
  sendLine(out);
}

void displaySendInputs(const char* list) {
  char out[80];
  snprintf(out, sizeof(out), "INP,%s", list);
  sendLine(out);
}

// ---------- SET ----------

// Commands that look like settings on the wire but trigger an action.
// They run after the ACK has been sent. Returns true if name was one.
static bool handleTrigger(unsigned seq, const char* name, const char* value) {
  long v = atol(value);
  if (strcmp(name, "OTAMODE") == 0) {
    ackOk(seq);
    logMsg(LogCat::Display, "SET OTAMODE = %s", value);
    if (v != 0) {
      DisplaySerial.flush();
      otaEnter();  // never returns
    }
    return true;
  }
  if (strcmp(name, "SUPERDEBUGFETCH") == 0) {
    if (v == 0) {
      ackErr(seq, "expected a non-zero value to trigger a fetch");
      return true;
    }
    ackOk(seq);
    logMsg(LogCat::Display, "SET SUPERDEBUGFETCH = %s", value);
    superDebugStartFetch();
    return true;
  }
  if (strcmp(name, "MENU") == 0) {
    if (v != 0) {
      ackErr(seq, "expected 0 to close the menu");
      return true;
    }
    ackOk(seq);
    menuCloseFromDisplay();
    return true;
  }
  if (strcmp(name, "CLOCK") == 0) {
    setClock(seq, value);
    return true;
  }
  if (strcmp(name, "FACTORYRESET") == 0) {
    if (v != 1) {
      ackErr(seq, "expected 1 to confirm");
      return true;
    }
    ackOk(seq);
    logMsg(LogCat::Display, "SET FACTORYRESET - erasing saved settings and restarting");
    persistFactoryReset();
    hwRestart();
    return true;
  }
  return false;
}

static void handleSet(unsigned seq, const char* name, const char* value) {
  if (handleTrigger(seq, name, value)) return;
  char err[80];
  if (!settingSetByName(name, value, err, sizeof(err))) {
    ackErr(seq, err);
    logMsg(LogCat::Display, "SET %s = %s failed: %s", name, value, err);
    return;
  }
  ackOk(seq);
  logMsg(LogCat::Display, "SET %s = %s", name, value);
  if (appTakeRestartRequest()) {
    logMsg(LogCat::Display,
           "Capacity reduced below what is stored - restarting to apply it (the display "
           "resends its settings after RDY)");
    persistSaveNow();
    hwRestart();
  }
}

// ---------- Parsing ----------

static void parseLine(char* line) {
  // Trim surrounding whitespace.
  while (*line == ' ' || *line == '\t') line++;
  size_t len = strlen(line);
  while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t')) line[--len] = '\0';
  if (len == 0) return;

  char original[kMaxLine + 1];
  copyText(original, sizeof(original), line);

  char* fields[kMaxFields];
  int n = 0;
  char* p = line;
  while (n < kMaxFields) {
    fields[n++] = p;
    char* comma = strchr(p, ',');
    if (comma == nullptr) break;
    *comma = '\0';
    p = comma + 1;
  }
  if (n < 2) {
    logMsg(LogCat::Display, "Malformed line (too few fields): %s", original);
    return;
  }
  unsigned seq = (unsigned)(uint16_t)atoi(fields[1]);

  if (strcmp(fields[0], "GET") == 0 && n >= 3) {
    const char* what = fields[2];
    if (strcmp(what, "STATUS") == 0 && n >= 4) {
      replyStatus(seq, fields[3]);
    } else if (strcmp(what, "SETTINGS") == 0) {
      replySettings(seq);
    } else if (strcmp(what, "RESULTS") == 0) {
      replyResults(seq, fields, n);
    } else if (strcmp(what, "VERSION") == 0) {
      replyVersion(seq);
    } else if (strcmp(what, "PEERS") == 0) {
      replyPeers(seq);
    } else if (strcmp(what, "CLOCK") == 0) {
      replyClock(seq);
    } else if (strcmp(what, "COURSE") == 0) {
      finishPushCourse();
    } else {
      ackErr(seq, "unknown GET target");
    }
  } else if (strcmp(fields[0], "SET") == 0 && n >= 4) {
    handleSet(seq, fields[2], fields[3]);
  } else {
    logMsg(LogCat::Display, "Unknown command: %s", original);
  }
}

static void enqueue(const char* line) {
  if (gQueueCount >= kQueueSize) {
    for (int i = 1; i < kQueueSize; i++) memcpy(gQueue[i - 1], gQueue[i], sizeof(gQueue[0]));
    gQueueCount--;
    logMsg(LogCat::Display, "Command queue full - oldest command dropped");
  }
  copyText(gQueue[gQueueCount++], sizeof(gQueue[0]), line);
}

static void pollSerial() {
  while (DisplaySerial.available() > 0) {
    char c = (char)DisplaySerial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!gRxOverflow && gRxLen > 0) {
        gRx[gRxLen] = '\0';
        enqueue(gRx);
      } else if (gRxOverflow) {
        logMsg(LogCat::Display, "Line longer than %d characters discarded", kMaxLine);
      }
      gRxLen = 0;
      gRxOverflow = false;
      continue;
    }
    if (gRxLen >= kMaxLine) {
      gRxOverflow = true;  // drop the rest of this line
      continue;
    }
    gRx[gRxLen++] = c;
  }
}

void displayLinkInit() {
  // A larger receive buffer than the default 256 bytes, so a fast burst
  // of commands is not lost before the loop reads it. Must precede begin().
  DisplaySerial.setRxBufferSize(1024);
  DisplaySerial.begin(hwcfg::kDisplayBaud, SERIAL_8N1, hwcfg::kDisplayRxPin, hwcfg::kDisplayTxPin);
  gStarted = true;
  logMsg(LogCat::Display, "Display link on UART1 (TX=GPIO%u, RX=GPIO%u, %lu baud)",
         hwcfg::kDisplayTxPin, hwcfg::kDisplayRxPin, (unsigned long)hwcfg::kDisplayBaud);
}

void displayLinkTick() {
  pollSerial();
  for (int i = 0; i < kMaxPerLoop && gQueueCount > 0; i++) {
    char line[kMaxLine + 1];
    copyText(line, sizeof(line), gQueue[0]);
    for (int j = 1; j < gQueueCount; j++) memcpy(gQueue[j - 1], gQueue[j], sizeof(gQueue[0]));
    gQueueCount--;
    parseLine(line);
  }
}
