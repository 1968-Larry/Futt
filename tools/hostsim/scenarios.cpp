#include <set>
// End-to-end scenarios: the complete firmware runs against the simulated
// hardware in sim.h. Each scenario is a separate process (the firmware has
// global state), selected by name on the command line.

#include <stdio.h>
#include <string.h>

#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "app.h"
#include "board.h"
#include "config_sync.h"
#include "device.h"
#include "persist.h"
#include "protocol.h"
#include "settings.h"
#include "settings_table.h"
#include "sim.h"
#include "text_format.h"
#include "time_sync.h"
#include "unit_setup.h"
#include "version.h"

static int gFailures = 0;

#define EXPECT(cond)                                           \
  do {                                                         \
    if (!(cond)) {                                             \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      gFailures++;                                             \
    }                                                          \
  } while (0)

static const uint8_t kMasterMac[6] = {0x70, 0xAF, 0x09, 0xD4, 0x3B, 0xC0};
static const uint8_t kStartMac[6] = {0xAA, 0x00, 0x00, 0x00, 0x00, 0x01};
static const uint8_t kSplitMac[6] = {0xAA, 0x00, 0x00, 0x00, 0x00, 0x02};

// ---------- Helpers ----------

static void runFor(uint32_t ms) {
  uint32_t end = sim::nowMs + ms;
  while ((int32_t)(sim::nowMs - end) < 0) appLoop();
}

static std::vector<uint8_t> frame(FrameType type, const uint8_t* src, uint16_t seq,
                                  const void* body, size_t len) {
  uint8_t buf[kMaxFrameSize];
  size_t n = encodeFrame(type, src, seq, body, len, buf, sizeof(buf));
  return std::vector<uint8_t>(buf, buf + n);
}

static void deliver(const std::vector<uint8_t>& f) {
  sim::receive(f);
  appLoop();
}

// Display lines written since the given index.
static std::vector<std::string> displaySince(size_t from) {
  std::vector<std::string>& all = sim::displayOutput();
  return std::vector<std::string>(all.begin() + (long)from, all.end());
}

static bool hasLine(const std::vector<std::string>& lines, const std::string& text) {
  for (const std::string& l : lines) {
    if (l == text) return true;
  }
  return false;
}

static int countPrefix(const std::vector<std::string>& lines, const std::string& prefix) {
  int n = 0;
  for (const std::string& l : lines) {
    if (l.compare(0, prefix.size(), prefix) == 0) n++;
  }
  return n;
}

static std::vector<std::string> eventsOnly(const std::vector<std::string>& lines) {
  std::vector<std::string> out;
  for (const std::string& l : lines) {
    if (l.compare(0, 4, "EVT,") == 0) out.push_back(l.substr(4));
  }
  return out;
}

static size_t mark() {
  return sim::displayOutput().size();
}

static size_t sentMark() {
  return sim::sentFrames().size();
}

static std::vector<DecodedFrame> sentSince(size_t from, FrameType type) {
  std::vector<DecodedFrame> out;
  std::vector<std::vector<uint8_t>>& all = sim::sentFrames();
  for (size_t i = from; i < all.size(); i++) {
    DecodedFrame f;
    if (decodeFrame(all[i].data(), all[i].size(), &f) == DecodeResult::Ok &&
        (FrameType)f.header.type == type) {
      out.push_back(f);
    }
  }
  return out;
}

static std::vector<std::string> command(const std::string& line) {
  size_t m = mark();
  sim::displayInput(line);
  runFor(20);
  return displaySince(m);
}

static void printLines(const char* title, const std::vector<std::string>& lines) {
  printf("  %s:\n", title);
  for (const std::string& l : lines) {
    if (l.compare(0, 4, "DBG,") != 0) printf("    %s\n", l.c_str());
  }
}

static CrossingBody crossing(uint32_t syncedMs, uint16_t minor, Role role, bool uncertain = false,
                             uint8_t lane = 5) {
  CrossingBody b;
  memset(&b, 0, sizeof(b));
  b.syncedTime = syncedMs;
  b.lane = lane;
  b.role = (uint8_t)role;
  if (minor != 0) {
    b.major = 1;
    b.minor = minor;
    b.rssi = -55;
    b.flags = kCrossHasBeacon;
  }
  if (uncertain) b.flags |= kCrossUncertain;
  b.margin = kNoMargin;
  return b;
}

static std::string raceTime(uint32_t ms) {
  char buf[16];
  formatRaceTime(ms, buf, sizeof(buf));
  return buf;
}

// ---------- Master ----------

// A real press of PRG: down long enough to count (a short pulse on GPIO0
// is the USB serial chip, not a person).
static void pressPrg() {
  sim::setPinLevel(0, LOW);
  runFor(30);
  sim::setPinLevel(0, HIGH);
}

static void scenarioMaster() {
  sim::setMac(kMasterMac);
  // A DS3231 as it comes up after losing all power: 2000-01-01, stop flag set.
  sim::rtcAttached = true;
  memset(sim::rtcRegs, 0, sizeof(sim::rtcRegs));
  sim::rtcRegs[3] = 1;
  sim::rtcRegs[4] = 1;
  sim::rtcRegs[5] = 1;
  sim::rtcRegs[0x0E] = 0x1C;
  sim::rtcRegs[0x0F] = 0x88;
  appSetup();
  EXPECT(hasLine(sim::displayOutput(), "RDY,MASTER"));

  // Display protocol
  std::vector<std::string> r = command("GET,1,VERSION");
  EXPECT(hasLine(r, std::string("VER,1,FW=") + FW_VERSION_STRING + ";PROTO=A3;ROLE=MASTER"));

  r = command("GET,2,SETTINGS");
  EXPECT(countPrefix(r, "CFG,2,") == 62);  // 61 settings + END
  EXPECT(hasLine(r, "CFG,2,MODE=HYBRID"));
  EXPECT(hasLine(r, "CFG,2,RESULTMULT=5.00"));
  EXPECT(hasLine(r, "CFG,2,END"));
  EXPECT(countPrefix(r, "CFG,2,SUPERDEBUG=") == 0);
  EXPECT(hasLine(r, "CFG,2,IN39=BUTTON"));
  EXPECT(hasLine(command("SET,30,IN4,CELLRISE"), "ACK,30,OK"));
  EXPECT(hasLine(command("SET,31,IN4,ALGE"), "ACK,31,ERR,expected OFF|CELL|CELLRISE|BUTTON"));
  EXPECT(hasLine(command("SET,32,IN4,OFF"), "ACK,32,OK"));

  EXPECT(hasLine(command("SET,3,TXPOWER,10"), "ACK,3,OK"));
  EXPECT(hasLine(command("SET,4,MODE,FOO"), "ACK,4,ERR,expected STRICT|HYBRID|NOCHIP"));
  EXPECT(hasLine(command("SET,5,NOPE,1"), "ACK,5,ERR,unknown setting name"));
  EXPECT(hasLine(command("SET,6,MINTIME,abc"), "ACK,6,ERR,expected a whole number"));
  EXPECT(hasLine(command("GET,7,BOGUS"), "ACK,7,ERR,unknown GET target"));
  EXPECT(hasLine(command("SET,8,SUPERDEBUG,2"), "ACK,8,OK"));
  EXPECT(cfg.superDebugLevel == 2);

  // Time sync goes out about 3 s after boot. The TXPOWER change above is
  // broadcast to the clients 2 s after it was made.
  size_t s0 = 0;
  runFor(3500);
  std::vector<DecodedFrame> syncs = sentSince(s0, FrameType::TimeSync);
  EXPECT(syncs.size() == 1);
  EXPECT(sentSince(s0, FrameType::ConfigValues).size() >= 1);

  // START answers with another config hash while that broadcast is still
  // going: nothing extra, the running broadcast already carries the config.
  SyncReplyBody reply;
  memset(&reply, 0, sizeof(reply));
  reply.configHash = 0x1234;
  reply.role = (uint8_t)Role::Start;
  reply.fwMajor = 1;
  reply.fwMinor = 5;
  size_t m0 = mark();
  deliver(frame(FrameType::SyncReply, kStartMac, 0, &reply, sizeof(reply)));
  runFor(15000);
  std::vector<DecodedFrame> cfgFrames = sentSince(s0, FrameType::ConfigValues);
  EXPECT(cfgFrames.size() == 11);  // 32 values, 3 per frame
  // A later mismatch (e.g. frames were lost) triggers a new broadcast.
  deliver(frame(FrameType::SyncReply, kStartMac, 0, &reply, sizeof(reply)));
  runFor(5000);
  cfgFrames = sentSince(s0, FrameType::ConfigValues);
  EXPECT(cfgFrames.size() == 22);
  for (const DecodedFrame& f : cfgFrames) {
    ConfigValuesBody b;
    memcpy(&b, f.body, sizeof(b));
    EXPECT(b.configHash == settingsSyncHash());
    EXPECT(b.total == 32);
  }
  EXPECT(countPrefix(displaySince(m0), "CLI,AA0000000001,1") == 1);

  r = command("GET,9,PEERS");
  EXPECT(hasLine(r, "PEER,9,COUNT=1"));
  EXPECT(countPrefix(r, "PEER,9,MAC=AA0000000001;ROLE=START;ONLINE=1;") == 1);

  // ----- Run 1: start, finish confirmed by tag -----
  size_t d0 = mark();
  s0 = sentMark();
  uint32_t start1 = sim::nowMs;
  CrossingBody c = crossing(start1, 22, Role::Start);
  deliver(frame(FrameType::Crossing, kStartMac, 7, &c, sizeof(c)));
  std::vector<DecodedFrame> acks = sentSince(s0, FrameType::Ack);
  EXPECT(acks.size() == 1);
  if (!acks.empty()) {
    AckBody ack;
    memcpy(&ack, acks[0].body, sizeof(ack));
    EXPECT(ack.ackedSeq == 7);
    EXPECT(macEquals(ack.target, kStartMac));
  }
  // A retransmission is acknowledged again but not queued twice.
  deliver(frame(FrameType::Crossing, kStartMac, 7, &c, sizeof(c)));
  EXPECT(sentSince(s0, FrameType::Ack).size() == 2);
  std::vector<std::string> out = displaySince(d0);
  EXPECT(countPrefix(out, "QUE,1") == 1);
  EXPECT(countPrefix(out, "QUE,2") == 0);

  runFor(20000);
  sim::bleAdvert(1, 22, -60);
  d0 = mark();
  sim::fallingEdge(5);
  uint32_t finish1 = sim::nowMs;
  appLoop();
  std::vector<std::string> ev = eventsOnly(displaySince(d0));
  printLines("run 1", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0] == raceTime(finish1 - start1) + " 22");
  EXPECT(hasLine(displaySince(d0), "QUE,0"));

  // ----- Run 2: same racer, faster -> comparison line first -----
  uint32_t start2 = sim::nowMs;
  c = crossing(start2, 22, Role::Start);
  deliver(frame(FrameType::Crossing, kStartMac, 8, &c, sizeof(c)));
  runFor(18000);
  sim::bleAdvert(1, 22, -62);
  d0 = mark();
  sim::fallingEdge(5);
  uint32_t finish2 = sim::nowMs;
  appLoop();
  ev = eventsOnly(displaySince(d0));
  printLines("run 2", ev);
  EXPECT(ev.size() == 2);
  if (ev.size() == 2) {
    int32_t diff = (int32_t)(finish2 - start2) - (int32_t)(finish1 - start1);
    EXPECT(ev[0] == std::string("-") + raceTime((uint32_t)-diff));
    EXPECT(ev[1] == raceTime(finish2 - start2) + " 22");
  }

  // ----- Run 3: START says 99, split and finish see 22 -> *22 -----
  runFor(3000);
  uint32_t start3 = sim::nowMs;
  c = crossing(start3, 99, Role::Start);
  deliver(frame(FrameType::Crossing, kStartMac, 9, &c, sizeof(c)));
  runFor(8000);
  d0 = mark();
  CrossingBody sp = crossing(sim::nowMs, 22, Role::Split);
  uint32_t split3 = sim::nowMs;
  deliver(frame(FrameType::Crossing, kSplitMac, 1, &sp, sizeof(sp)));
  ev = eventsOnly(displaySince(d0));
  printLines("run 3 split", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0] == "S " + raceTime(split3 - start3) + " *99");
  runFor(9000);
  sim::bleAdvert(1, 22, -58);
  d0 = mark();
  sim::fallingEdge(5);
  uint32_t finish3 = sim::nowMs;
  appLoop();
  ev = eventsOnly(displaySince(d0));
  printLines("run 3 finish", ev);
  EXPECT(ev.size() == 2);  // flagged: no comparison line
  if (ev.size() == 2) {
    EXPECT(ev[0] == "S " + raceTime(split3 - start3) + " *22");
    EXPECT(ev[1] == raceTime(finish3 - start3) + " *22");
  }

  // ----- Finish with nobody on course: NOSTART, nothing shown -----
  runFor(3000);
  d0 = mark();
  sim::fallingEdge(6);
  appLoop();
  EXPECT(eventsOnly(displaySince(d0)).empty());

  r = command("GET,10,RESULTS");
  printLines("results", r);
  EXPECT(hasLine(r, "RES,10,COUNT=3"));
  EXPECT(hasLine(r, "RES,10,22," + raceTime(finish1 - start1) + ",OK"));
  EXPECT(hasLine(r, "RES,10,22," + raceTime(finish3 - start3) + ",ESTIMATED"));
  r = command("GET,11,RESULTS,99,5");
  EXPECT(hasLine(r, "RES,11,COUNT=0"));

  // Status of the peers
  r = command("GET,12,STATUS,ALL");
  EXPECT(hasLine(r, "STA,12,COUNT=2"));

  // ----- Paraslalom -----
  EXPECT(hasLine(command("SET,13,TIMINGMODE,PARASLALOM"), "ACK,13,OK"));
  runFor(11000);         // past PARACOOLDOWN from the mode change
  sim::fallingEdge(39);  // a BUTTON input (IN39 by default) starts a heat, like PRG
  appLoop();
  runFor(14000);
  d0 = mark();
  sim::fallingEdge(5);
  appLoop();
  runFor(340 - 1);
  sim::fallingEdge(7);
  appLoop();
  ev = eventsOnly(displaySince(d0));
  printLines("paraslalom", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1)
    EXPECT(ev[0].compare(0, 4, "A 14") == 0 && ev[0].find(" B +0.3") != std::string::npos);

  // ----- Speed -----
  EXPECT(hasLine(command("SET,14,TIMINGMODE,SPEED"), "ACK,14,OK"));
  runFor(3000);
  d0 = mark();
  uint32_t gate1 = sim::nowMs;
  sim::fallingEdge(7);
  appLoop();
  sim::nowMs = gate1 + 200;
  sim::fallingEdge(5);
  appLoop();
  ev = eventsOnly(displaySince(d0));
  printLines("speed", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0] == "36.0 km/h");
  EXPECT(hasLine(command("SET,15,TIMINGMODE,STANDARD"), "ACK,15,OK"));

  // ----- Local start (STARTIN): start gate wired to the master -----
  EXPECT(hasLine(command("SET,16,STARTIN,6"), "ACK,16,OK"));
  runFor(3000);
  d0 = mark();
  sim::fallingEdge(6);  // local start
  appLoop();
  runFor(25000);
  sim::fallingEdge(5);  // finish
  appLoop();
  runFor(500);
  ev = eventsOnly(displaySince(d0));
  printLines("local start", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0].compare(0, 5, "25.00") == 0);
  EXPECT(hasLine(command("SET,17,STARTIN,0"), "ACK,17,OK"));

  // ----- Menu: the master's buttons drive the display's menu -----
  d0 = mark();
  pressPrg();  // short PRG with the menu closed: no menu traffic
  runFor(300);
  EXPECT(!hasLine(displaySince(d0), "MENU,OPEN"));
  sim::setPinLevel(0, LOW);  // hold PRG: opens the menu after 1 s
  sim::fallingEdge(0);
  runFor(1100);
  sim::setPinLevel(0, HIGH);
  runFor(100);
  std::vector<std::string> menu = displaySince(d0);
  EXPECT(hasLine(menu, "MENU,OPEN"));
  EXPECT(hasLine(menu, "INP,-"));
  EXPECT(!hasLine(menu, "BTN,SEL,LONG"));  // the opening press is not passed on
  d0 = mark();
  sim::fallingEdge(40);  // PLUS
  runFor(100);
  sim::setPinLevel(39, LOW);  // hold MINUS: LONG, then REPEAT
  sim::fallingEdge(39);
  runFor(900);
  sim::setPinLevel(39, HIGH);
  runFor(100);
  pressPrg();  // SEL
  runFor(100);
  menu = displaySince(d0);
  EXPECT(hasLine(menu, "BTN,PLUS,SHORT"));
  EXPECT(hasLine(menu, "BTN,MINUS,LONG"));
  EXPECT(hasLine(menu, "BTN,MINUS,REPEAT"));
  EXPECT(hasLine(menu, "INP,39"));
  EXPECT(hasLine(menu, "BTN,SEL,SHORT"));
  EXPECT(hasLine(command("SET,41,MENU,0"), "ACK,41,OK"));
  EXPECT(hasLine(command("SET,42,MENU,1"), "ACK,42,ERR,expected 0 to close the menu"));
  d0 = mark();
  runFor(300);
  sim::fallingEdge(40);  // menu closed again: no BTN
  runFor(100);
  EXPECT(!hasLine(displaySince(d0), "BTN,PLUS,SHORT"));

  // Menu closed, standard timing: MINUS = manual start, PLUS = manual finish.
  // They act when pressed, not at release, and once however long held.
  d0 = mark();
  sim::setPinLevel(39, LOW);
  runFor(20);
  EXPECT(hasLine(displaySince(d0), "QUE,1"));
  runFor(1500);
  sim::setPinLevel(39, HIGH);
  runFor(9480);
  EXPECT(countPrefix(displaySince(d0), "QUE,") == 1);
  sim::setPinLevel(40, LOW);
  runFor(20);
  EXPECT(hasLine(displaySince(d0), "QUE,0"));
  sim::setPinLevel(40, HIGH);
  runFor(480);
  ev = eventsOnly(displaySince(d0));
  printLines("manual start/finish", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0].compare(0, 5, "11.00") == 0);

  // Two on course, the first one falls: PRG strikes them, and the finish
  // goes to the second.
  d0 = mark();
  sim::setPinLevel(39, LOW);
  runFor(20);
  EXPECT(hasLine(displaySince(d0), "QUE,1"));
  EXPECT(countPrefix(displaySince(d0), "RUN,") == 1);
  sim::setPinLevel(39, HIGH);
  runFor(2980);
  sim::fallingEdge(39);
  runFor(1000);
  std::vector<std::string> course = command("GET,43,COURSE");
  EXPECT(hasLine(course, "QUE,2"));
  EXPECT(countPrefix(course, "RUN,40") == 1);
  d0 = mark();
  pressPrg();
  runFor(100);
  course = displaySince(d0);
  EXPECT(hasLine(course, "EVT,DNF"));
  EXPECT(hasLine(course, "QUE,1"));
  EXPECT(countPrefix(course, "RUN,1") == 1);
  runFor(9870);
  d0 = mark();
  sim::fallingEdge(40);
  runFor(500);
  ev = eventsOnly(displaySince(d0));
  printLines("finish after a DNF", ev);
  EXPECT(ev.size() == 1);
  if (ev.size() == 1) EXPECT(ev[0].compare(0, 3, "11.") == 0);
  EXPECT(hasLine(displaySince(d0), "RUN,-"));
  d0 = mark();
  pressPrg();  // nobody on course: nothing happens
  runFor(100);
  EXPECT(eventsOnly(displaySince(d0)).empty());

  // A start left over from before a master restart (stamped in the
  // future, or far in the past) is not queued.
  {
    CrossingBody stale;
    memset(&stale, 0, sizeof(stale));
    stale.role = (uint8_t)Role::Start;
    stale.margin = kNoMargin;
    stale.syncedTime = timeNow() + 600000;
    d0 = mark();
    deliver(frame(FrameType::Crossing, kStartMac, 900, &stale, sizeof(stale)));
    stale.syncedTime = timeNow() - 700000;
    deliver(frame(FrameType::Crossing, kStartMac, 901, &stale, sizeof(stale)));
    runFor(200);
    EXPECT(countPrefix(displaySince(d0), "QUE,") == 0);
  }

  // ----- SUPERDEBUG fetch from START -----
  // Keep START and SPLIT online first.
  deliver(frame(FrameType::SyncReply, kStartMac, 0, &reply, sizeof(reply)));
  {
    SyncReplyBody splitReply = reply;
    splitReply.role = (uint8_t)Role::Split;
    deliver(frame(FrameType::SyncReply, kSplitMac, 0, &splitReply, sizeof(splitReply)));
  }
  d0 = mark();
  s0 = sentMark();
  EXPECT(hasLine(command("SET,16,SUPERDEBUGFETCH,1"), "ACK,16,OK"));
  std::vector<DecodedFrame> reqs = sentSince(s0, FrameType::DumpRequest);
  EXPECT(reqs.size() == 1);
  const char* text = "1000 [CROSSING] one\n2000 [CROSSING] two\n";
  size_t len = strlen(text);
  uint16_t seq = 20;
  for (size_t pos = 0; pos < len; pos += kLogChunkTextSize) {
    LogChunkBody chunk;
    memset(&chunk, 0, sizeof(chunk));
    size_t n = len - pos < kLogChunkTextSize ? len - pos : kLogChunkTextSize;
    memcpy(chunk.text, text + pos, n);
    chunk.len = (uint8_t)n;
    if (pos + n >= len) chunk.flags = kLogChunkLast;
    deliver(frame(FrameType::LogChunk, kStartMac, seq++, &chunk, sizeof(chunk)));
  }
  // SPLIT is online too but never answers: it is retried, then skipped.
  runFor(30000);
  out = displaySince(d0);
  EXPECT(sentSince(s0, FrameType::DumpRequest).size() == 1 + 1 + 3);
  EXPECT(hasLine(out, "DBG,===== SUPERDEBUG DUMP START ====="));
  EXPECT(hasLine(out, "DBG,--- AA0000000001 ---"));
  EXPECT(hasLine(out, "DBG,--- AA0000000002 (INCOMPLETE) ---"));
  EXPECT(hasLine(out, "DBG,1000 [CROSSING] one"));
  EXPECT(hasLine(out, "DBG,2000 [CROSSING] two"));
  EXPECT(hasLine(out, "DBG,===== SUPERDEBUG DUMP END ====="));

  // ----- Shrinking a table below its contents restarts after the ACK -----
  d0 = mark();
  bool threw = false;
  try {
    sim::displayInput("SET,17,MAXRESULTS,1");
    runFor(50);
  } catch (const std::runtime_error&) {
    threw = true;
  }
  EXPECT(threw && sim::restarted);
  EXPECT(hasLine(displaySince(d0), "ACK,17,OK"));

  // RTC: not set yet, then set by the display.
  EXPECT(hasLine(command("GET,40,CLOCK"), "CLOCK,40,2000-01-01T00:00:00Z,VALID=0"));
  runFor(1100);
  EXPECT(std::string(oled.rows[1]) == "Role: MASTER  --:--:--");
  EXPECT(hasLine(command("SET,41,CLOCK,2026-12-05T17:28:00Z"), "ACK,41,OK"));
  const uint8_t expectRegs[7] = {0x00, 0x28, 0x17, 6, 0x05, 0x12, 0x26};  // 6 = Saturday
  EXPECT(memcmp(sim::rtcRegs, expectRegs, sizeof(expectRegs)) == 0);
  EXPECT(sim::rtcRegs[0x0F] == 0x08);  // stop flag cleared, other bits kept
  EXPECT(hasLine(command("GET,42,CLOCK"), "CLOCK,42,2026-12-05T17:28:00Z,VALID=1"));
  runFor(1100);
  // Local time (CET), carried forward from the last read.
  EXPECT(std::string(oled.rows[1]) == "Role: MASTER  18:28:01");
  EXPECT(hasLine(command("SET,43,CLOCK,2026-02-29T00:00:00Z"),
                 "ACK,43,ERR,expected YYYY-MM-DDTHH:MM:SSZ"));
  EXPECT(hasLine(command("SET,44,CLOCK,soon"), "ACK,44,ERR,expected YYYY-MM-DDTHH:MM:SSZ"));

  // A client's battery from its SyncReply: pushed to the display when first
  // known and when it crosses the low mark, and listed in PEERS.
  {
    SyncReplyBody br;
    memset(&br, 0, sizeof(br));
    br.configHash = settingsSyncHash();
    br.role = (uint8_t)Role::Start;
    br.fwMajor = FW_VERSION_MAJOR;
    br.fwMinor = FW_VERSION_MINOR;
    br.fwPatch = FW_VERSION_PATCH;
    size_t bm = mark();
    br.batteryMv = 3900;
    deliver(frame(FrameType::SyncReply, kStartMac, 0, &br, sizeof(br)));
    runFor(50);
    EXPECT(hasLine(displaySince(bm), "CLI,AA0000000001,1,3900"));
    bm = mark();
    br.batteryMv = 3880;  // still fine: no push
    deliver(frame(FrameType::SyncReply, kStartMac, 0, &br, sizeof(br)));
    runFor(50);
    EXPECT(countPrefix(displaySince(bm), "CLI,") == 0);
    br.batteryMv = 3300;  // low
    deliver(frame(FrameType::SyncReply, kStartMac, 0, &br, sizeof(br)));
    runFor(50);
    EXPECT(hasLine(displaySince(bm), "CLI,AA0000000001,1,3300"));
    bool listed = false;
    for (const std::string& l : command("GET,45,PEERS")) {
      if (l.compare(0, 25, "PEER,45,MAC=AA0000000001;") == 0 &&
          l.find(";BATT=3300") != std::string::npos) {
        listed = true;
      }
    }
    EXPECT(listed);
  }

  // Units that fall silent are reported offline to the display.
  runFor(100000);
  std::vector<std::string> all = displaySince(0);
  printf("  CLI offline pushes: START %d, SPLIT %d\n", countPrefix(all, "CLI,AA0000000001,0"),
         countPrefix(all, "CLI,AA0000000002,0"));
  EXPECT(countPrefix(all, "CLI,AA0000000001,0") >= 1);
  EXPECT(countPrefix(all, "CLI,AA0000000002,0") >= 1);
}

// ---------- START ----------

static void scenarioStart() {
  sim::setMac(kStartMac);
  appSetup();

  size_t s0 = sentMark();
  runFor(2500);
  EXPECT(sentSince(s0, FrameType::SyncRequest).size() == 1);

  // Not synced: a trigger is discarded.
  s0 = sentMark();
  pressPrg();
  runFor(100);
  EXPECT(sentSince(s0, FrameType::Crossing).empty());

  // Time sync from the master.
  TimeSyncBody ts;
  memset(&ts, 0, sizeof(ts));
  ts.masterMillis = 500000;
  ts.configHash = settingsSyncHash();
  uint32_t rxAt = sim::nowMs;
  s0 = sentMark();
  deliver(frame(FrameType::TimeSync, kMasterMac, 0, &ts, sizeof(ts)));
  runFor(50);
  std::vector<DecodedFrame> replies = sentSince(s0, FrameType::SyncReply);
  EXPECT(replies.size() == 1);
  // No master ID was set up: the first time sync's sender is learned and kept.
  EXPECT(gDevice.masterKnown && macEquals(gDevice.masterMac, kMasterMac));
  {
    uint8_t saved[6];
    unitSetupLoad();
    EXPECT(unitSetupMasterId(saved) && macEquals(saved, kMasterMac) && unitSetupMasterIsLearned());
  }
  if (!replies.empty()) {
    SyncReplyBody b;
    memcpy(&b, replies[0].body, sizeof(b));
    EXPECT(b.role == (uint8_t)Role::Start);
    EXPECT(b.fwMinor == FW_VERSION_MINOR);
    EXPECT(b.configHash == settingsSyncHash());
  }

  // Clear identification: sent at once.
  runFor(2000);
  sim::bleAdvert(1, 22, -50);
  sim::bleAdvert(1, 99, -75);
  s0 = sentMark();
  uint32_t pressAt = sim::nowMs;
  pressPrg();
  appLoop();
  std::vector<DecodedFrame> cross = sentSince(s0, FrameType::Crossing);
  EXPECT(cross.size() == 1);
  uint16_t firstSeq = 0;
  if (!cross.empty()) {
    CrossingBody b;
    memcpy(&b, cross[0].body, sizeof(b));
    firstSeq = cross[0].header.seq;
    EXPECT(b.minor == 22);
    EXPECT(b.flags == kCrossHasBeacon);
    EXPECT(b.margin == 25);
    EXPECT(b.role == (uint8_t)Role::Start);
    // master time = 500000 at reception + airtime of the sync frame
    uint32_t expected = 500000 + 92 + (pressAt - rxAt);
    EXPECT(b.syncedTime == expected);
    printf("  crossing synced time %lu (expected %lu)\n", (unsigned long)b.syncedTime,
           (unsigned long)expected);
  }

  // No ACK: retransmitted with the same sequence number.
  runFor(3000);
  cross = sentSince(s0, FrameType::Crossing);
  EXPECT(cross.size() == 2);
  if (cross.size() == 2) EXPECT(cross[1].header.seq == firstSeq);
  AckBody ack;
  memcpy(ack.target, kStartMac, 6);
  ack.ackedSeq = firstSeq;
  deliver(frame(FrameType::Ack, kMasterMac, 0, &ack, sizeof(ack)));
  size_t s1 = sentMark();
  runFor(6000);
  EXPECT(sentSince(s1, FrameType::Crossing).empty());

  // Ambiguous, then a clear one: both sent, in trigger order.
  sim::bleAdvert(1, 33, -60);
  sim::bleAdvert(1, 44, -62);
  s0 = sentMark();
  sim::fallingEdge(5);
  appLoop();
  EXPECT(sentSince(s0, FrameType::Crossing).empty());  // waiting IDENTWAIT
  runFor(1000);
  sim::fallingEdge(6);  // another input, not a bounce
  appLoop();
  EXPECT(sentSince(s0, FrameType::Crossing).empty());  // waits behind the first
  runFor(2100);
  cross = sentSince(s0, FrameType::Crossing);
  EXPECT(cross.size() >= 1);
  if (!cross.empty()) {
    CrossingBody b;
    memcpy(&b, cross[0].body, sizeof(b));
    EXPECT(b.lane == 5);
    EXPECT((b.flags & kCrossUncertain) != 0);
  }

  // Battery: 800 mV on the divider = 3920 mV, reported in the SyncReply.
  sim::gAnalogMv[1] = 800;
  runFor(31000);  // a few readings to settle the smoothing
  {
    TimeSyncBody ts2;
    memset(&ts2, 0, sizeof(ts2));
    ts2.masterMillis = timeNow();
    ts2.configHash = settingsSyncHash();
    s0 = sentMark();
    deliver(frame(FrameType::TimeSync, kMasterMac, 0, &ts2, sizeof(ts2)));
    runFor(50);
    std::vector<DecodedFrame> rep2 = sentSince(s0, FrameType::SyncReply);
    EXPECT(rep2.size() == 1);
    if (!rep2.empty()) {
      SyncReplyBody b;
      memcpy(&b, rep2[0].body, sizeof(b));
      printf("  battery in SyncReply: %u mV\n", b.batteryMv);
      EXPECT(b.batteryMv > 3800 && b.batteryMv < 4000);
    }
  }

  // A start gate switch on GPIO38: one start when the gate opens, none
  // from the bounce when it closes again 3 s later.
  auto ackAll = [&]() {
    for (const DecodedFrame& f : sentSince(0, FrameType::Crossing)) {
      AckBody a;
      memcpy(a.target, kStartMac, 6);
      a.ackedSeq = f.header.seq;
      deliver(frame(FrameType::Ack, kMasterMac, 0, &a, sizeof(a)));
    }
  };
  auto gateCrossings = [&](size_t since) {
    std::set<uint16_t> seqs;
    for (const DecodedFrame& f : sentSince(since, FrameType::Crossing)) {
      CrossingBody b;
      memcpy(&b, f.body, sizeof(b));
      if (b.lane == 38) seqs.insert(f.header.seq);
    }
    return seqs.size();
  };
  runFor(3000);
  ackAll();
  runFor(3000);
  ackAll();
  s0 = sentMark();
  sim::setPinLevel(38, LOW);  // gate opens
  appLoop();
  runFor(3500);
  EXPECT(gateCrossings(s0) == 1);
  ackAll();
  s0 = sentMark();
  sim::setPinLevel(38, HIGH);  // gate closes, with a bounce
  runFor(2);
  sim::setPinLevel(38, LOW);
  runFor(2);
  sim::setPinLevel(38, HIGH);
  runFor(8000);
  printf("  start gate: crossings from the closing bounce: %zu\n", gateCrossings(s0));
  EXPECT(gateCrossings(s0) == 0);

  // GPIO0 pulled low for a moment (the USB serial chip when a computer
  // opens the port) is not a PRG press, so no start.
  runFor(3000);
  s0 = sentMark();
  sim::fallingEdge(0);
  runFor(5000);
  {
    int prgCrossings = 0;
    for (const DecodedFrame& f : sentSince(s0, FrameType::Crossing)) {
      CrossingBody b;
      memcpy(&b, f.body, sizeof(b));
      if (b.lane == 0) prgCrossings++;
    }
    EXPECT(prgCrossings == 0);
  }

  // Config from the master: CONFMARGIN 5 -> 8.
  uint32_t candidate[kMaxSettingCount];
  for (int i = 0; i < settingCount(); i++) candidate[i] = settingGetRaw(settingAt(i));
  int marginIndex = -1;
  for (int i = 0; i < settingCount(); i++) {
    if (strcmp(settingAt(i).name, "CONFMARGIN") == 0) marginIndex = i;
  }
  candidate[marginIndex] = 8;
  uint16_t hash = settingsSyncHashOf(candidate);
  std::vector<ConfigEntry> entries;
  for (int i = 0; i < settingCount(); i++) {
    if (!(settingAt(i).flags & kSettingSync)) continue;
    ConfigEntry e;
    e.wireId = settingAt(i).wireId;
    e.value = candidate[i];
    entries.push_back(e);
  }
  for (size_t i = 0; i < entries.size(); i += kConfigEntriesPerFrame) {
    ConfigValuesBody body;
    memset(&body, 0, sizeof(body));
    body.configHash = hash;
    body.total = (uint8_t)entries.size();
    for (size_t k = 0; k < kConfigEntriesPerFrame && i + k < entries.size(); k++) {
      body.entries[k] = entries[i + k];
      body.count++;
    }
    EXPECT(cfg.confMarginDb == 5);  // nothing applied before the set is complete
    deliver(frame(FrameType::ConfigValues, kMasterMac, 0, &body, sizeof(body)));
    runFor(250);
  }
  EXPECT(cfg.confMarginDb == 8);
  EXPECT(settingsSyncHash() == hash);
  EXPECT(configSyncClientInSync());
}

// ---------- SPLIT ----------

static void scenarioSplit() {
  sim::setMac(kSplitMac);
  sim::setPinLevel(47, 0);  // role jumper to GND
  appSetup();

  TimeSyncBody ts;
  memset(&ts, 0, sizeof(ts));
  ts.masterMillis = 10000;
  size_t s0 = sentMark();
  deliver(frame(FrameType::TimeSync, kMasterMac, 0, &ts, sizeof(ts)));
  runFor(100);
  EXPECT(sentSince(s0, FrameType::SyncReply).empty());  // SPLITACKDELAY not over yet
  runFor(100);
  std::vector<DecodedFrame> replies = sentSince(s0, FrameType::SyncReply);
  EXPECT(replies.size() == 1);
  if (!replies.empty()) {
    SyncReplyBody b;
    memcpy(&b, replies[0].body, sizeof(b));
    EXPECT(b.role == (uint8_t)Role::Split);
  }

  // A weak lone tag at the split is reported, flagged uncertain.
  runFor(3000);
  sim::bleAdvert(1, 22, -75);
  s0 = sentMark();
  sim::fallingEdge(5);
  runFor(3100);
  std::vector<DecodedFrame> cross = sentSince(s0, FrameType::Crossing);
  EXPECT(cross.size() == 1);
  if (!cross.empty()) {
    CrossingBody b;
    memcpy(&b, cross[0].body, sizeof(b));
    EXPECT(b.role == (uint8_t)Role::Split);
    EXPECT((b.flags & kCrossUncertain) != 0);
  }
}

// ---------- Saved settings ----------

// ---------- Setup portal ----------

// Boots with PRG pressed, submits the portal form and expects a restart.
static bool bootIntoPortal(const char* role, const char* master, const char* password = "") {
  sim::setPinLevel(0, LOW);
  sim::portalValues = {{"role", role}, {"master", master}, {"syspw", password}};
  sim::portalSubmit = true;
  sim::restarted = false;
  bool threw = false;
  try {
    appSetup();
  } catch (const std::runtime_error&) {
    threw = true;
  }
  sim::setPinLevel(0, HIGH);
  return threw && sim::restarted;
}

static void scenarioSetup() {
  sim::setMac(kStartMac);

  // A bad role is not saved; the portal stays open until its timeout.
  EXPECT(bootIntoPortal("boss", ""));
  EXPECT(sim::portalApName == "FUTT-Setup-0001");
  unitSetupLoad();
  EXPECT(unitSetupRoleChoice() == RoleChoice::Auto);

  // A bad master ID is not saved either.
  EXPECT(bootIntoPortal("split", "12345"));
  unitSetupLoad();
  EXPECT(unitSetupRoleChoice() == RoleChoice::Auto);

  // Role and master ID saved (any case, normalized).
  uint8_t id[6];
  EXPECT(bootIntoPortal(" Split ", "70af09d43bc0"));
  unitSetupLoad();
  EXPECT(unitSetupRoleChoice() == RoleChoice::Split);
  EXPECT(unitSetupMasterId(id) && macEquals(id, kMasterMac) && !unitSetupMasterIsLearned());

  // MASTER on a unit that is not the hw_config master; an empty master ID
  // clears it so it is learned again.
  EXPECT(bootIntoPortal("MASTER", "", "club-a"));
  unitSetupLoad();
  EXPECT(unitSetupRoleChoice() == RoleChoice::Master);
  EXPECT(!unitSetupMasterId(id));
  EXPECT(unitSetupHasOwnPassword() && std::string(unitSetupSystemPassword()) == "club-a");

  // Normal boot (PRG not pressed) runs as master.
  appSetup();
  EXPECT(isMaster() && macEquals(gDevice.masterMac, kStartMac));
  EXPECT(hasLine(sim::displayOutput(), "RDY,MASTER"));

  // A master of another system (other password) is not even seen; one with
  // the same password is reported.
  TimeSyncBody ts;
  memset(&ts, 0, sizeof(ts));
  frameSetPassword("club-b");
  std::vector<uint8_t> foreign = frame(FrameType::TimeSync, kMasterMac, 0, &ts, sizeof(ts));
  frameSetPassword("club-a");
  deliver(foreign);
  runFor(1100);
  EXPECT(std::string(oled.rows[4]) != "2nd MASTER D43BC0");
  deliver(frame(FrameType::TimeSync, kMasterMac, 0, &ts, sizeof(ts)));
  runFor(1100);  // OLED redraws at most once per DISPLAYMIN
  EXPECT(std::string(oled.rows[4]) == "2nd MASTER D43BC0");
}

static void scenarioPersist() {
  sim::setMac(kMasterMac);
  appSetup();
  EXPECT(hasLine(command("SET,1,MINTIME,12345"), "ACK,1,OK"));
  EXPECT(hasLine(command("SET,2,PARALANEA,39"), "ACK,2,OK"));
  EXPECT(hasLine(command("SET,3,SUPERDEBUG,0"), "ACK,3,OK"));
  runFor(4000);  // saved ~3 s after the last change

  // Simulate the values a fresh boot would start with, then restore.
  settingsLoadDefaults();
  EXPECT(cfg.minTimeMs == 10000);
  persistLoad();
  EXPECT(cfg.minTimeMs == 12345);
  EXPECT(cfg.paraLaneA == 39);
  EXPECT(cfg.superDebugLevel == 1);  // not saved: back to the default

  bool threw = false;
  size_t d0 = mark();
  try {
    sim::displayInput("SET,4,FACTORYRESET,1");
    runFor(50);
  } catch (const std::runtime_error&) {
    threw = true;
  }
  EXPECT(threw && hasLine(displaySince(d0), "ACK,4,OK"));
  settingsLoadDefaults();
  cfg.minTimeMs = 777;
  persistLoad();  // nothing saved any more: values untouched
  EXPECT(cfg.minTimeMs == 777);
}

// ---------- Main ----------

int main(int argc, char** argv) {
  if (argc < 2) {
    printf("usage: %s master|start|split|persist|setup [-v]\n", argv[0]);
    return 2;
  }
  sim::setQuiet(!(argc > 2 && strcmp(argv[2], "-v") == 0));
  std::string name = argv[1];
  printf("scenario %s\n", name.c_str());
  if (name == "master") {
    scenarioMaster();
  } else if (name == "start") {
    scenarioStart();
  } else if (name == "split") {
    scenarioSplit();
  } else if (name == "persist") {
    scenarioPersist();
  } else if (name == "setup") {
    scenarioSetup();
  } else {
    printf("unknown scenario\n");
    return 2;
  }
  printf("scenario %s: %s (%d failed checks)\n", name.c_str(), gFailures == 0 ? "PASS" : "FAIL",
         gFailures);
  return gFailures == 0 ? 0 : 1;
}
