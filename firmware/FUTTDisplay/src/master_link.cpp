#include "master_link.h"

#include "../display_config.h"
#include "evt_parse.h"
#include "local_settings.h"
#include "logbuf.h"
#include "master_settings.h"
#include "results.h"

#define MASTER_UART Serial1

static const uint32_t kSendGapMs = 10;         // between two outgoing lines
static const uint32_t kSyncAnswerMs = 5000;    // how long to wait for the CFG dump
static const uint32_t kPeerRefreshMs = 30000;  // GET PEERS interval
static const unsigned kMaxLine = 220;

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

struct ClientEntry {
  String mac;
  bool online;
};
static const int kMaxClients = 8;
static ClientEntry gClients[kMaxClients];
static int gClientCount = 0;

static uint32_t gSyncSeq = 0;
static bool gSyncActive = false;
static uint32_t gSyncStartMs = 0;
static int gSyncDiffs = 0;
static uint32_t gNextPeerRefreshMs = 0;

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

ClientState linkClientState() {
  int online = 0;
  for (int i = 0; i < gClientCount; i++) {
    if (gClients[i].online) online++;
  }
  if (online == 0) return ClientState::None;
  return online == gClientCount ? ClientState::All : ClientState::Partial;
}

static void refreshStatus() {
  int mode = msIndex("TIMINGMODE");
  bool standard = mode < 0 || msValue(mode) == "STANDARD";
  panelSetStatus(linkClientState(), gRacers, standard);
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
}

static void handleClientPush(const String& rest) {
  int comma = rest.indexOf(',');
  if (comma < 0) return;
  String mac = rest.substring(0, comma);
  bool online = rest.substring(comma + 1) == "1";
  int i = 0;
  while (i < gClientCount && gClients[i].mac != mac) i++;
  if (i == gClientCount) {
    if (gClientCount >= kMaxClients) return;
    gClients[gClientCount].mac = mac;
    gClientCount++;
  }
  gClients[i].online = online;
  logLine("SYS", "Unit " + mac + (online ? " online" : " offline"));
  refreshStatus();
}

static void handleAck(uint32_t seq, const String& rest) {
  String name = pendingName(seq);
  bool ok = rest.startsWith("OK");
  String message = ok ? String("OK") : rest.substring(rest.indexOf(',') + 1);
  logLine("ACK", (ok ? "OK  [" : "ERR [") + name + "]" + (ok ? String("") : " " + message));
  int idx = msIndex(name);
  if (idx >= 0) msSetAck(idx, ok, message);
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
    refreshStatus();
    linkRequestVersion();
    linkSyncSettings();
    gNextPeerRefreshMs = millis() + 5000;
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
  if (line.startsWith("CLI,")) {
    handleClientPush(line.substring(4));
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

  if ((int32_t)(nowMs - gNextPeerRefreshMs) >= 0) {
    gNextPeerRefreshMs = nowMs + kPeerRefreshMs;
    linkRequestPeers();
  }
}
