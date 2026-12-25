#include "master_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "../display_config.h"
#include "evt_parse.h"
#include "local_settings.h"
#include "logbuf.h"
#include "master_settings.h"
#include "menu.h"
#include "net.h"
#include "results.h"

#define MASTER_UART Serial1

static const uint32_t kSendGapMs = 10;         // between two outgoing lines
static const uint32_t kSyncAnswerMs = 5000;    // how long to wait for the CFG dump
static const uint32_t kPeerRefreshMs = 30000;  // GET PEERS interval
static const unsigned kMaxLine = 220;
static const uint32_t kClockBootDelayMs = 3000;     // first clock exchange after start-up
static const uint32_t kClockAfterRdyMs = 2000;      // ... and after RDY,MASTER
static const uint32_t kClockRetryMs = 5 * 60000UL;  // GET CLOCK until a valid time
static const uint32_t kClockRefreshMs = 60 * 60000UL;

// ---------- Outgoing queue ----------

static const int kQueueSize = 96;
static String gQueue[kQueueSize];
static int gQueueHead = 0;
static int gQueueCount = 0;
static uint32_t gLastSendMs = 0;

static uint32_t gNextSeq = 1;

struct PendingCommand {
  uint32_t seq;
  String name;
};
static const int kPendingSize = 64;
static PendingCommand gPending[kPendingSize];
static int gPendingHead = 0;

static void enqueue(const String& line) {
  if (gQueueCount >= kQueueSize) {
    logLine("WARN", "Send queue full - line dropped: " + line);
    return;
  }
  gQueue[(gQueueHead + gQueueCount) % kQueueSize] = line;
  gQueueCount++;
}

static uint32_t sendCommand(const String& verb, const String& name, const String& rest) {
  uint32_t seq = gNextSeq++;
  gPending[gPendingHead].seq = seq;
  gPending[gPendingHead].name = name;
  gPendingHead = (gPendingHead + 1) % kPendingSize;
  enqueue(verb + "," + String((unsigned long)seq) + "," + rest);
  return seq;
}

static String pendingName(uint32_t seq) {
  for (int i = 0; i < kPendingSize; i++) {
    if (gPending[i].seq == seq && gPending[i].name.length() > 0) return gPending[i].name;
  }
  return "?";
}

// ---------- State shown elsewhere ----------

static String gMasterVersion = "(unknown)";
static PeerRow gPeers[kMaxPeerRows];
static int gPeerCount = 0;
static int gRacers = 0;

// Racer closest to the finish (RUN). The display counts on by itself.
static bool gRunning = false;
static uint32_t gRunStartMs = 0;  // start of the run on our own clock
static String gRunNumber;

struct ClientEntry {
  String mac;
  bool online;
  int batteryMv;
};
static const int kMaxClients = 8;
static ClientEntry gClients[kMaxClients];
static int gClientCount = 0;

static uint32_t gSyncSeq = 0;
static bool gSyncActive = false;
static uint32_t gSyncStartMs = 0;
static int gSyncDiffs = 0;
static uint32_t gNextPeerRefreshMs = 0;

// Clock: with NTP the display sets the master's RTC (SET CLOCK, after each
// NTP sync and after RDY); without it, it takes the time from the master
// (GET CLOCK) so stored results get real timestamps.
static bool gClockDue = true;
static uint32_t gClockAtMs = kClockBootDelayMs;
static bool gTimeFromMaster = false;

const String& linkMasterVersion() {
  return gMasterVersion;
}
int linkPeerCount() {
  return gPeerCount;
}
const PeerRow& linkPeer(int i) {
  return gPeers[i];
}
int linkRacersOnCourse() {
  return gRacers;
}

int batteryPercent(int mv) {
  if (mv <= 0) return -1;
  static const int kMv[] = {3300, 3400, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
  static const int kPct[] = {0, 4, 8, 15, 30, 50, 65, 80, 90, 100};
  if (mv <= kMv[0]) return 0;
  for (int i = 1; i < 10; i++) {
    if (mv <= kMv[i]) {
      return kPct[i - 1] + (mv - kMv[i - 1]) * (kPct[i] - kPct[i - 1]) / (kMv[i] - kMv[i - 1]);
    }
  }
  return 100;
}

ClientState linkClientState() {
  int online = 0;
  for (int i = 0; i < gClientCount; i++) {
    if (gClients[i].online) online++;
    if (gClients[i].online && gClients[i].batteryMv > 0 &&
        gClients[i].batteryMv < dcfg::kBatteryLowMv) {
      return ClientState::LowBattery;
    }
  }
  if (online == 0) return ClientState::None;
  return online == gClientCount ? ClientState::All : ClientState::Partial;
}

static bool standardTiming() {
  int mode = msIndex("TIMINGMODE");
  return mode < 0 || msValue(mode) == "STANDARD";
}

static void refreshStatus() {
  panelSetStatus(linkClientState(), gRacers, standardTiming());
}

// Tenths only: hundredths would be a blur. The result has them.
static void refreshRunning(uint32_t nowMs) {
  if (!gRunning || !gLocal.showRunning || !standardTiming()) {
    panelSetRunning("");
    return;
  }
  unsigned long tenths = (uint32_t)(nowMs - gRunStartMs) / 100;
  unsigned long seconds = tenths / 10;
  char text[32];
  if (seconds >= 60) {
    snprintf(text, sizeof(text), "%02lu:%02lu.%lu", seconds / 60, seconds % 60, tenths % 10);
  } else {
    snprintf(text, sizeof(text), "%02lu.%lu", seconds, tenths % 10);
  }
  panelSetRunning(gRunNumber.length() > 0 ? String(text) + " " + gRunNumber : String(text));
}

// "<ms>[,<number>]" or "-"
static void handleRunning(const String& rest) {
  uint32_t now = millis();
  gRunning = rest.length() > 0 && isDigit(rest.charAt(0));
  if (gRunning) {
    int comma = rest.indexOf(',');
    gRunStartMs = now - (uint32_t)(comma < 0 ? rest : rest.substring(0, comma)).toInt();
    gRunNumber = comma < 0 ? String("") : rest.substring(comma + 1);
  }
  refreshRunning(now);
}

// ---------- Commands ----------

void linkSendSetting(int index) {
  sendCommand("SET", msName(index), String(msName(index)) + "," + msValue(index));
}

void linkSyncSettings() {
  gSyncSeq = sendCommand("GET", "SETTINGS", "SETTINGS");
  gSyncActive = true;
  gSyncStartMs = millis();
  gSyncDiffs = 0;
  logLine("SYS", "Reading the master's settings to compare");
}

void linkPushAllSettings() {
  logLine("SYS", "Sending all " + String(msCount()) + " stored settings to the master");
  for (int i = 0; i < msCount(); i++) linkSendSetting(i);
}

void linkSendAction(const char* name, int value) {
  sendCommand("SET", name, String(name) + "," + String(value));
}

void linkRequestVersion() {
  sendCommand("GET", "VERSION", "VERSION");
}

void linkRequestPeers() {
  sendCommand("GET", "PEERS", "PEERS");
}

void linkRequestCourse() {
  sendCommand("GET", "COURSE", "COURSE");
}

static void scheduleClock(uint32_t nowMs, uint32_t delayMs) {
  gClockDue = true;
  gClockAtMs = nowMs + delayMs;
}

static void clockExchange(uint32_t nowMs) {
  if (netTimeFromNtp()) {
    time_t now = time(nullptr);
    struct tm utc;
    gmtime_r(&now, &utc);
    char iso[24];
    strftime(iso, sizeof(iso), "%Y-%m-%dT%H:%M:%SZ", &utc);
    sendCommand("SET", "CLOCK", String("CLOCK,") + iso);
    gClockDue = false;  // again after the next NTP sync or RDY
    return;
  }
  sendCommand("GET", "CLOCK", "CLOCK");
  scheduleClock(nowMs, gTimeFromMaster ? kClockRefreshMs : kClockRetryMs);
}

// Days since 1970-01-01 (Howard Hinnant's days_from_civil); timegm() is not
// available everywhere.
static long daysFromCivil(long y, unsigned m, unsigned d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

// "<YYYY-MM-DDTHH:MM:SSZ>,VALID=<0|1>" from the master.
static void handleClockLine(const String& rest) {
  int comma = rest.indexOf(',');
  String iso = comma < 0 ? rest : rest.substring(0, comma);
  bool valid = rest.endsWith("VALID=1");
  int y, mo, d, h, mi, sec;
  if (sscanf(iso.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &sec) != 6) {
    logLine("WARN", "Unreadable clock from the master: " + rest);
    return;
  }
  if (!valid) {
    logLine("SYS", "The master's clock is not set (" + iso + ")");
    return;
  }
  if (netTimeFromNtp()) return;  // NTP is better; the master gets ours instead
  long days = daysFromCivil(y, (unsigned)mo, (unsigned)d);
  struct timeval tv;
  tv.tv_sec = (time_t)(days * 86400L + h * 3600L + mi * 60L + sec);
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  setenv("TZ", dcfg::kTimeZone, 1);
  tzset();
  if (!gTimeFromMaster) logLine("SYS", "Time taken from the master's clock: " + iso);
  gTimeFromMaster = true;
  scheduleClock(millis(), kClockRefreshMs);
}

// ---------- Incoming ----------

// "<TYPE>,<seq>,<rest>" -> seq and rest.
static bool splitReply(const String& line, uint32_t* seq, String* rest) {
  int c1 = line.indexOf(',');
  int c2 = c1 < 0 ? -1 : line.indexOf(',', c1 + 1);
  if (c2 < 0) return false;
  *seq = (uint32_t)line.substring(c1 + 1, c2).toInt();
  *rest = line.substring(c2 + 1);
  return true;
}

// "K1=V1;K2=V2" -> value of key.
static String kvField(const String& kv, const char* key) {
  String pattern = String(key) + "=";
  int start = kv.startsWith(pattern) ? 0 : kv.indexOf(";" + pattern);
  if (start < 0) return "";
  if (start > 0) start++;
  start += pattern.length();
  int end = kv.indexOf(';', start);
  return end < 0 ? kv.substring(start) : kv.substring(start, end);
}

static void handleEvent(const String& text) {
  EvtInfo evt = parseEvt(text);
  resultsOnEvent(evt);

  if (evt.kind == EvtKind::Paraslalom) {
    // One line from the master, two rows on the panel: loser first so the
    // winner ends up on top.
    panelAddLine(evt.lane2 + " +" + evt.margin);
    panelAddLine(evt.lane + " " + evt.time);
    return;
  }
  bool flaggedResult = evt.flagged && (evt.kind == EvtKind::Finish || evt.kind == EvtKind::Split);
  if (flaggedResult && !gLocal.showFlagged) {
    logLine("SYS", "Not shown (identity not confirmed): " + text);
    return;
  }
  panelAddLine(text);
}

static void handleConfigLine(uint32_t seq, const String& rest) {
  if (!gSyncActive || seq != gSyncSeq) return;
  if (rest == "END") {
    gSyncActive = false;
    logLine("SYS", gSyncDiffs == 0
                       ? String("Master settings match the display")
                       : "Master settings updated: " + String(gSyncDiffs) + " differed");
    return;
  }
  int eq = rest.indexOf('=');
  if (eq < 0) return;
  String name = rest.substring(0, eq);
  String masterValue = rest.substring(eq + 1);
  int idx = msIndex(name);
  if (idx < 0) {
    logLine("SYS", "Master has a setting this display does not know: " + name);
    return;
  }
  if (msNormalize(idx, masterValue) == msValue(idx)) return;
  logLine("SYS", name + ": master " + masterValue + ", display " + msValue(idx) + " - sending");
  gSyncDiffs++;
  linkSendSetting(idx);
}

// A unit's status, from CLI (sent when it changes) or PEER (asked for at
// start-up and every 30 s). Without PEER a display that restarts would not
// know about units that were already online.
static void noteClient(const String& mac, bool online, int batteryMv) {
  int i = 0;
  while (i < gClientCount && gClients[i].mac != mac) i++;
  bool isNew = i == gClientCount;
  if (isNew) {
    if (gClientCount >= kMaxClients) return;
    gClients[gClientCount].mac = mac;
    gClients[gClientCount].batteryMv = 0;
    gClientCount++;
  }
  bool changed = isNew || gClients[i].online != online;
  bool wasLow = gClients[i].batteryMv > 0 && gClients[i].batteryMv < dcfg::kBatteryLowMv;
  bool isLow = batteryMv > 0 && batteryMv < dcfg::kBatteryLowMv;
  gClients[i].online = online;
  gClients[i].batteryMv = batteryMv;
  if (!changed && isLow == wasLow) return;
  logLine("SYS", "Unit " + mac + (online ? " online" : " offline") +
                     (batteryMv > 0 ? ", battery " + String(batteryMv) + " mV" : String("")) +
                     (isLow && !wasLow ? " - LOW" : ""));
  refreshStatus();
}

static void handlePeerLine(const String& rest) {
  if (rest.startsWith("COUNT=")) {
    gPeerCount = 0;
    return;
  }
  if (gPeerCount >= kMaxPeerRows) return;
  PeerRow& p = gPeers[gPeerCount++];
  p.mac = kvField(rest, "MAC");
  p.role = kvField(rest, "ROLE");
  p.online = kvField(rest, "ONLINE") == "1";
  p.lastSeenMs = kvField(rest, "LASTSEEN");
  p.firmware = kvField(rest, "FW");
  p.config = kvField(rest, "CONFIG");
  p.batteryMv = kvField(rest, "BATT").toInt();
  if (p.mac.length() > 0) noteClient(p.mac, p.online, p.batteryMv);
}

static void handleClientPush(const String& rest) {
  int comma = rest.indexOf(',');
  if (comma < 0) return;
  String mac = rest.substring(0, comma);
  // CLI,<mac>,<0|1>[,<battery mV>]
  String fields = rest.substring(comma + 1);
  int comma2 = fields.indexOf(',');
  bool online = (comma2 < 0 ? fields : fields.substring(0, comma2)) == "1";
  int batteryMv = comma2 < 0 ? 0 : fields.substring(comma2 + 1).toInt();
  noteClient(mac, online, batteryMv);
}

static void handleAck(uint32_t seq, const String& rest) {
  String name = pendingName(seq);
  bool ok = rest.startsWith("OK");
  String message = ok ? String("OK") : rest.substring(rest.indexOf(',') + 1);
  logLine("ACK", (ok ? "OK  [" : "ERR [") + name + "]" + (ok ? String("") : " " + message));
  int idx = msIndex(name);
  if (idx >= 0) {
    msSetAck(idx, ok, message);
    menuOnAck(idx, ok, message);
  }
}

void linkHandleLine(const String& raw) {
  String line = raw;
  line.trim();
  if (line.length() == 0) return;

  if (line.startsWith("DBG,")) {
    String msg = line.substring(4);
    logLine(msg.indexOf("Command queue full") >= 0 ? "WARN" : "DBG", msg);
    return;
  }
  logLine("IN", line);

  if (line.endsWith("RDY,MASTER")) {  // may follow noise from the master's reset
    logLine("SYS", "Master started");
    gClientCount = 0;
    gRacers = 0;
    gRunning = false;
    refreshStatus();
    linkRequestVersion();
    linkSyncSettings();
    gNextPeerRefreshMs = millis() + 5000;
    scheduleClock(millis(), kClockAfterRdyMs);
    return;
  }
  if (line.startsWith("EVT,")) {
    handleEvent(line.substring(4));
    return;
  }
  if (line.startsWith("QUE,")) {
    gRacers = (int)line.substring(4).toInt();
    refreshStatus();
    return;
  }
  if (line.startsWith("RUN,")) {
    handleRunning(line.substring(4));
    return;
  }
  if (line.startsWith("CLI,")) {
    handleClientPush(line.substring(4));
    return;
  }
  if (line == "MENU,OPEN") {
    menuOnOpen();
    return;
  }
  if (line == "MENU,CLOSE") {
    menuOnClose();
    return;
  }
  if (line.startsWith("BTN,")) {
    String rest = line.substring(4);
    int comma = rest.indexOf(',');
    if (comma > 0) menuOnButton(rest.substring(0, comma), rest.substring(comma + 1));
    return;
  }
  if (line.startsWith("INP,")) {
    menuOnInputs(line.substring(4));
    return;
  }

  uint32_t seq;
  String rest;
  if (!splitReply(line, &seq, &rest)) {
    logLine("SYS", "Unknown line ignored");
    return;
  }
  if (line.startsWith("ACK,")) {
    handleAck(seq, rest);
  } else if (line.startsWith("CFG,")) {
    handleConfigLine(seq, rest);
  } else if (line.startsWith("VER,")) {
    gMasterVersion = rest;
  } else if (line.startsWith("PEER,")) {
    handlePeerLine(rest);
  } else if (line.startsWith("CLOCK,")) {
    handleClockLine(rest);
  } else if (!line.startsWith("STA,") && !line.startsWith("RES,")) {
    logLine("SYS", "Unknown line ignored");
  }
}

// ---------- UART ----------

static String gRx;

void linkInit(long baud) {
  // A larger receive buffer so nothing is lost while the web page is built.
  MASTER_UART.setRxBufferSize(2048);
  MASTER_UART.begin(baud, SERIAL_8N1, dcfg::kMasterRxPin, dcfg::kMasterTxPin);
  logLine("SYS", "UART to master on GPIO" + String(dcfg::kMasterRxPin) + "/" +
                     String(dcfg::kMasterTxPin) + ", " + String(baud) + " baud");
}

void linkSetBaud(long baud) {
  MASTER_UART.end();
  linkInit(baud);
}

void linkTick(uint32_t nowMs) {
  while (MASTER_UART.available() > 0) {
    char c = (char)MASTER_UART.read();
    if (c == '\n') {
      String line = gRx;
      gRx = "";
      linkHandleLine(line);
    } else if ((unsigned char)c >= 32) {  // skips '\r' and noise from a master reset
      gRx += c;
      if (gRx.length() > kMaxLine) gRx = "";
    }
  }

  refreshRunning(millis());

  if (gQueueCount > 0 && (uint32_t)(nowMs - gLastSendMs) >= kSendGapMs) {
    const String& line = gQueue[gQueueHead];
    MASTER_UART.print(line);
    MASTER_UART.print("\n");
    logLine("OUT", line);
    gQueue[gQueueHead] = "";
    gQueueHead = (gQueueHead + 1) % kQueueSize;
    gQueueCount--;
    gLastSendMs = nowMs;
  }

  if (gSyncActive && (uint32_t)(nowMs - gSyncStartMs) > kSyncAnswerMs) {
    gSyncActive = false;
    logLine("WARN", "The master did not send its settings (not running, or old firmware)");
  }

  if (netTakeNtpSync()) scheduleClock(nowMs, 0);
  if (gClockDue && (int32_t)(nowMs - gClockAtMs) >= 0) clockExchange(nowMs);

  if ((int32_t)(nowMs - gNextPeerRefreshMs) >= 0) {
    gNextPeerRefreshMs = nowMs + kPeerRefreshMs;
    linkRequestPeers();
  }
}
