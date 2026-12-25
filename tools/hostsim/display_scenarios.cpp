// End-to-end scenario for the FUTT display firmware against the host stubs:
// master lines in, panel rows, result rows, Sheets uploads and web page out.

#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#include <FFat.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <stdio.h>

#include <stdexcept>
#include <string>
#include <vector>

#include "local_settings.h"
#include "logbuf.h"
#include "master_link.h"
#include "master_settings.h"
#include "results.h"
#include "sim.h"

void setup();
void loop();

static int gFailures = 0;

#define EXPECT(cond)                                           \
  do {                                                         \
    if (!(cond)) {                                             \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      gFailures++;                                             \
    }                                                          \
  } while (0)

static void runFor(uint32_t ms) {
  uint32_t end = sim::nowMs + ms;
  while ((int32_t)(sim::nowMs - end) < 0) loop();
}

static void fromMaster(const std::string& line) {
  Serial1.input += line + "\n";
  loop();
}

static size_t outMark() {
  return Serial1.lines.size();
}

static std::vector<std::string> sentSince(size_t mark) {
  return std::vector<std::string>(Serial1.lines.begin() + (long)mark, Serial1.lines.end());
}

static bool sentLineMatching(const std::vector<std::string>& lines, const std::string& prefix,
                             const std::string& suffix) {
  for (const std::string& l : lines) {
    if (l.compare(0, prefix.size(), prefix) == 0 && l.size() >= suffix.size() &&
        l.compare(l.size() - suffix.size(), suffix.size(), suffix) == 0) {
      return true;
    }
  }
  return false;
}

static std::vector<std::string> resultRows() {
  std::vector<std::string> rows;
  const std::string& data = FFat.files["/results.jsonl"];
  size_t start = 0;
  while (start < data.size()) {
    size_t end = data.find('\n', start);
    rows.push_back(data.substr(start, end - start));
    start = end + 1;
  }
  return rows;
}

static bool contains(const std::string& s, const std::string& part) {
  return s.find(part) != std::string::npos;
}

static std::string topRow() {
  return gLastPanel->shown.empty() ? std::string() : gLastPanel->shown[0];
}

int main(int argc, char** argv) {
  sim::setQuiet(!(argc > 1 && std::string(argv[1]) == "-v"));
  printf("scenario display\n");
  sim::otaHandleThrows = false;
  WiFi.connected = true;
  setup();
  EXPECT(gLastPanel != nullptr && gLastWebServer != nullptr);

  // Start-up asks for the version and the settings, paced.
  size_t m = 0;
  runFor(100);
  std::vector<std::string> out = sentSince(m);
  EXPECT(sentLineMatching(out, "GET,", ",VERSION"));
  EXPECT(sentLineMatching(out, "GET,", ",SETTINGS"));
  EXPECT(sentLineMatching(out, "GET,", ",COURSE"));

  // The master answers; only the setting that differs is sent back.
  std::string seq;
  for (const std::string& l : out) {
    if (contains(l, ",SETTINGS")) seq = l.substr(4, l.find(',', 4) - 4);
  }
  m = outMark();
  fromMaster("CFG," + seq + ",MODE=HYBRID");
  fromMaster("CFG," + seq + ",MINTIME=15000");
  fromMaster("CFG," + seq + ",RESULTMULT=5.00");
  fromMaster("CFG," + seq + ",END");
  runFor(100);
  out = sentSince(m);
  EXPECT(out.size() == 1);
  EXPECT(sentLineMatching(out, "SET,", ",MINTIME,10000"));

  // Finish without split.
  fromMaster("EVT,38.09 22");
  EXPECT(topRow() == "38.09 22");
  std::vector<std::string> rows = resultRows();
  EXPECT(rows.size() == 1);
  if (rows.size() == 1) {
    EXPECT(contains(rows[0], "\"mode\":\"STANDARD\""));
    EXPECT(contains(rows[0], "\"id\":\"22\""));
    EXPECT(contains(rows[0], "\"value\":\"38.09\""));
    EXPECT(contains(rows[0], "\"rid\":\"1\""));
  }

  // A live split: logged on its own once it is clearly not a recap.
  fromMaster("EVT,S 22.85 20");
  EXPECT(resultRows().size() == 1);
  runFor(1500);
  rows = resultRows();
  EXPECT(rows.size() == 2);
  if (rows.size() == 2) EXPECT(contains(rows[1], "\"mode\":\"SPLIT\""));

  // Recap + comparison + finish: one row with the split attached.
  fromMaster("EVT,S 22.85 20");
  fromMaster("EVT,+01.20");
  fromMaster("EVT,40.10 20");
  rows = resultRows();
  EXPECT(rows.size() == 3);
  if (rows.size() == 3) {
    EXPECT(contains(rows[2], "\"id\":\"20\""));
    EXPECT(contains(rows[2], "\"id2\":\"split\",\"value2\":\"22.85\""));
  }
  EXPECT(topRow() == "40.10 20");

  // Consensus relabel: the live split said *99, the recap and finish say *22.
  fromMaster("EVT,S 08.09 *99");
  runFor(1500);
  fromMaster("EVT,S 08.09 *22");
  fromMaster("EVT,17.19 *22");
  rows = resultRows();
  EXPECT(rows.size() == 5);
  if (rows.size() == 5) {
    EXPECT(contains(rows[3], "\"mode\":\"SPLIT\",\"id\":\"99\""));
    EXPECT(contains(rows[4], "\"id\":\"22\",\"value\":\"17.19\",\"id2\":\"split\""));
    EXPECT(contains(rows[4], "\"uncertain\":\"1\""));
  }

  // Hiding unconfirmed results on the panel (they are still stored).
  gLocal.showFlagged = false;
  fromMaster("EVT,18.00 *31");
  EXPECT(topRow() != "18.00 *31");
  EXPECT(resultRows().size() == 6);
  gLocal.showFlagged = true;

  // Paraslalom and speed; the OTA notice is shown but not stored.
  fromMaster("EVT,A 14.00 B +0.34");
  EXPECT(gLastPanel->shown.size() >= 2 && gLastPanel->shown[0] == "A 14.00" &&
         gLastPanel->shown[1] == "B +0.34");
  fromMaster("EVT,36.0 km/h");
  fromMaster("EVT,Flash");
  rows = resultRows();
  EXPECT(rows.size() == 8);
  if (rows.size() == 8) {
    EXPECT(contains(rows[6], "\"mode\":\"PARASLALOM\",\"id\":\"A\",\"value\":\"14.00\""));
    EXPECT(contains(rows[6], "\"value2\":\"0.34\""));
    EXPECT(contains(rows[7], "\"mode\":\"SPEED\""));
  }
  EXPECT(topRow() == "Flash");

  // A display that restarted: units already online are known from PEERS,
  // with no CLI push.
  EXPECT(linkClientState() == ClientState::None);
  fromMaster("PEER,8,COUNT=1");
  fromMaster("PEER,8,MAC=AA0000000001;ROLE=START;ONLINE=1;LASTSEEN=842;FW=1.5.0;CONFIG=OK;BATT=0");
  EXPECT(linkClientState() == ClientState::All);

  // Status pushes from two units.
  fromMaster("CLI,AA0000000001,1");
  fromMaster("CLI,AA0000000002,1");
  EXPECT(linkClientState() == ClientState::All);
  fromMaster("CLI,AA0000000002,0");
  EXPECT(linkClientState() == ClientState::Partial);
  fromMaster("CLI,AA0000000001,1,3300");  // low battery wins: red dot
  EXPECT(linkClientState() == ClientState::LowBattery);
  fromMaster("CLI,AA0000000001,1,3900");
  EXPECT(linkClientState() == ClientState::Partial);
  fromMaster("QUE,2");
  EXPECT(linkRacersOnCourse() == 2);

  // Running time: off by default, then on the top row above the results.
  auto shownRow = [](size_t i) {
    return i < gLastPanel->shown.size() ? gLastPanel->shown[i] : std::string();
  };
  fromMaster("RUN,58000,22");
  runFor(100);
  EXPECT(topRow() == "Flash");
  EXPECT(gLastWebServer->request("/save-display", {{"brightness", "80"},
                                                   {"rotation", "2"},
                                                   {"baud", "115200"},
                                                   {"flagged", "1"},
                                                   {"running", "1"}}));
  fromMaster("RUN,58000,22");
  EXPECT(topRow() == "58.0 22");
  EXPECT(shownRow(1) == "Flash");
  EXPECT(gLastPanel->shown.size() == 4);
  runFor(1050);
  EXPECT(topRow() == "59.0 22" || topRow() == "59.1 22");
  runFor(1000);
  EXPECT(topRow().compare(0, 6, "01:00.") == 0);
  // The main loop held up for a while (web page, flash): time goes on.
  fromMaster("RUN,20000,22");
  for (int i = 0; i < 100; i++) delay(10);
  EXPECT(topRow() == "21.0 22");
  EXPECT(gPanelLockDepth == 0);
  // Finish with another racer behind: the result goes to row two and the
  // next racer's time takes over. No number without a tag.
  fromMaster("EVT,01:00.12 22");
  fromMaster("RUN,30500");
  EXPECT(topRow() == "30.5");
  EXPECT(shownRow(1) == "01:00.12 22");
  // Struck with PRG: shown, never stored. Then the course is empty.
  size_t storedBefore = resultRows().size();
  fromMaster("EVT,DNF 23");
  fromMaster("RUN,-");
  EXPECT(topRow() == "DNF 23");
  EXPECT(shownRow(1) == "01:00.12 22");
  EXPECT(resultRows().size() == storedBefore);
  // Only in standard timing.
  fromMaster("RUN,1000");
  EXPECT(topRow() == "01.0");
  msStore(msIndex("TIMINGMODE"), "SPEED");
  runFor(10);
  EXPECT(topRow() == "DNF 23");
  msStore(msIndex("TIMINGMODE"), "STANDARD");
  fromMaster("RUN,-");
  gLocal.showRunning = false;

  // The web page's log poll gets only what is new.
  EXPECT(gLastWebServer->request("/log", {{"from", "0"}}));
  std::string whole = gLastWebServer->response;
  std::string next = whole.substr(0, whole.find(' '));
  EXPECT(contains(whole, "FUTT display"));
  EXPECT(gLastWebServer->request("/log", {{"from", next}}));
  EXPECT(gLastWebServer->response == next + " " + next + "\n");
  logLine("SYS", "something new");
  EXPECT(gLastWebServer->request("/log", {{"from", next}}));
  EXPECT(contains(gLastWebServer->response, " " + next + "\n["));
  EXPECT(contains(gLastWebServer->response, "something new\n"));
  EXPECT(gLastWebServer->response.size() < 80);
  EXPECT(gLastWebServer->request("/log", {{"from", "999999"}}));  // display restarted
  EXPECT(contains(gLastWebServer->response, "FUTT display"));

  // Peers reply.
  fromMaster("PEER,9,COUNT=1");
  fromMaster("PEER,9,MAC=AA0000000001;ROLE=START;ONLINE=1;LASTSEEN=842;FW=1.5.0;CONFIG=OK");
  EXPECT(linkPeerCount() == 1 && linkPeer(0).role == "START" && linkPeer(0).online);

  // Web page and actions.
  EXPECT(gLastWebServer->request("/", {}));
  EXPECT(contains(gLastWebServer->response, "FUTT Display"));
  EXPECT(contains(gLastWebServer->response, "MINTIME"));
  EXPECT(contains(gLastWebServer->response, "AA0000000001"));
  m = outMark();
  EXPECT(gLastWebServer->request("/save-master", {{"MINTIME", "12000"}, {"GUESSMULT", "2.5"}}));
  EXPECT(gLastWebServer->status == 303);
  runFor(100);
  out = sentSince(m);
  EXPECT(sentLineMatching(out, "SET,", ",MINTIME,12000"));
  EXPECT(sentLineMatching(out, "SET,", ",GUESSMULT,2.50"));
  m = outMark();
  EXPECT(gLastWebServer->request("/action", {{"name", "FACTORYRESET"}, {"value", "1"}}));
  EXPECT(gLastWebServer->request("/action", {{"name", "REBOOT"}, {"value", "1"}}));
  EXPECT(gLastWebServer->status == 400);
  runFor(50);
  EXPECT(sentLineMatching(sentSince(m), "SET,", ",FACTORYRESET,1"));
  EXPECT(gLastWebServer->request("/results.csv", {}));
  EXPECT(contains(gLastWebServer->response, "rid,timestamp,mode"));
  EXPECT(contains(gLastWebServer->response, "\"40.10\""));

  // Passwords: default until changed, the access point needs 8-63 characters.
  EXPECT(gLocal.apPassword == "password" && gLocal.otaPassword == "password");
  EXPECT(gLastWebServer->request("/", {}));
  EXPECT(contains(gLastWebServer->response, "The default password"));
  EXPECT(gLastWebServer->request("/save-passwords", {{"ap", "short"}, {"ota", "newota"}}));
  EXPECT(contains(gLastWebServer->headers["Location"], "pwshort"));
  EXPECT(gLocal.apPassword == "password" && gLocal.otaPassword == "password");
  EXPECT(gLastWebServer->request("/save-passwords", {{"ap", "backcountry"}, {"ota", ""}}));
  EXPECT(contains(gLastWebServer->headers["Location"], "pwsaved"));
  gLocal.apPassword = "";
  localSettingsLoad();
  EXPECT(gLocal.apPassword == "backcountry" && gLocal.otaPassword == "password");
  EXPECT(gLastWebServer->request("/save-passwords", {{"ap", ""}, {"ota", "newota"}}));
  localSettingsLoad();
  EXPECT(gLocal.apPassword == "backcountry" && gLocal.otaPassword == "newota");
  EXPECT(gLastWebServer->request("/", {}));
  EXPECT(!contains(gLastWebServer->response, "The default password"));

  // An ACK error is shown next to the setting.
  fromMaster("ACK,1,ERR,must be between 0 and 3600000");

  // Sheets upload: every stored row once, with rid and secret.
  EXPECT(gLastWebServer->request("/save-sheets",
                                 {{"enabled", "1"}, {"url", "https://example"}, {"secret", "s3"}}));
  runFor(40000);
  EXPECT(gHttpPosts.size() == 9);
  if (!gHttpPosts.empty()) {
    EXPECT(contains(gHttpPosts[0], "\"rid\":\"1\""));
    EXPECT(contains(gHttpPosts[0], "\"secret\":\"s3\""));
  }
  // Failing uploads back off and retry.
  gHttpNextCode = 500;
  fromMaster("EVT,39.00 23");
  runFor(10000);
  size_t failedTries = gHttpPosts.size() - 9;
  EXPECT(failedTries >= 2 && failedTries <= 4);
  gHttpNextCode = 302;
  runFor(70000);
  EXPECT(contains(gHttpPosts.back(), "\"id\":\"23\""));

  // A slow upload must not hold up the panel: while the POST is under way
  // the racers on course are still updated at once.
  gHttpLatencyMs = 4000;
  size_t posts = gHttpPosts.size();
  fromMaster("EVT,39.50 24");
  uint32_t longestPassMs = 0;
  uint32_t uploadEnd = sim::nowMs + 9000;
  while ((int32_t)(sim::nowMs - uploadEnd) < 0) {
    uint32_t before = sim::nowMs;
    loop();
    if (sim::nowMs - before > longestPassMs) longestPassMs = sim::nowMs - before;
  }
  EXPECT(longestPassMs < 50);
  EXPECT(gHttpPosts.size() == posts + 1);
  EXPECT(contains(gHttpPosts.back(), "\"id\":\"24\""));
  EXPECT(resultsUploaded() == resultsTotal());
  // Results deleted during an upload: the late answer must not move the
  // new, empty file's position.
  fromMaster("EVT,39.60 25");
  runFor(3500);
  EXPECT(gLastWebServer->request("/results-clear", {}));
  runFor(9000);
  EXPECT(resultsUploaded() == 0 && resultsTotal() == 0);
  fromMaster("EVT,39.70 26");
  runFor(12000);
  EXPECT(contains(gHttpPosts.back(), "\"id\":\"26\""));
  EXPECT(resultsUploaded() == 1 && resultsTotal() == 1);
  gHttpLatencyMs = 0;

  // Master restart: version and settings are read again.
  m = outMark();
  fromMaster("RDY,MASTER");
  runFor(100);
  out = sentSince(m);
  EXPECT(sentLineMatching(out, "GET,", ",VERSION"));
  EXPECT(sentLineMatching(out, "GET,", ",SETTINGS"));

  // Clock: without NTP the display asks the master for its time; after an
  // NTP sync it sets the master's RTC instead.
  m = outMark();
  runFor(2100);
  EXPECT(sentLineMatching(sentSince(m), "GET,", ",CLOCK"));
  fromMaster("CLOCK,5,2000-01-01T00:00:00Z,VALID=0");  // not set: ignored
  m = outMark();
  sim::ntpSyncPending = true;
  runFor(100);
  bool clockSet = false;
  for (const std::string& l : sentSince(m)) {
    if (l.compare(0, 4, "SET,") == 0 && contains(l, ",CLOCK,20") && l.back() == 'Z')
      clockSet = true;
  }
  EXPECT(clockSet);

  // Menu driven by the master's buttons.
  auto shownHas = [](const std::string& prefix) {
    for (const std::string& l : gLastPanel->shown) {
      if (l.compare(0, prefix.size(), prefix) == 0) return true;
    }
    return false;
  };
  fromMaster("MENU,OPEN");
  EXPECT(shownHas("1/12 Clients"));
  for (int i = 0; i < 2; i++) fromMaster("BTN,SEL,SHORT");
  fromMaster("INP,2,39");
  EXPECT(shownHas("3/12 Inputs"));
  EXPECT(shownHas("2 39"));
  fromMaster("BTN,MINUS,SHORT");  // status page: back one item
  EXPECT(shownHas("2/12 Timing"));
  for (int i = 0; i < 4; i++) fromMaster("BTN,SEL,SHORT");
  EXPECT(shownHas("6/12 Time mode"));
  fromMaster("BTN,PLUS,SHORT");
  EXPECT(shownHas("> PARASLALOM"));
  EXPECT(shownHas("hold SEL: save"));
  fromMaster("BTN,SEL,SHORT");  // not saved: dropped, next item
  EXPECT(shownHas("7/12 Match mode"));
  fromMaster("BTN,SEL,SHORT");
  EXPECT(shownHas("8/12 Start in"));
  EXPECT(shownHas("> LoRa (START)"));
  fromMaster("BTN,PLUS,SHORT");  // inputs by socket name
  EXPECT(shownHas("> ALGE 1"));
  fromMaster("BTN,MINUS,SHORT");
  fromMaster("BTN,MINUS,SHORT");  // wraps to the last socket
  EXPECT(shownHas("> Omron 2"));
  fromMaster("BTN,SEL,SHORT");
  for (int i = 0; i < 1; i++) fromMaster("BTN,SEL,SHORT");
  EXPECT(shownHas("10/12 Norm time"));
  EXPECT(shownHas("> 120 s"));
  fromMaster("BTN,PLUS,SHORT");
  EXPECT(shownHas("> 121 s"));
  m = outMark();
  fromMaster("BTN,SEL,LONG");  // save
  runFor(100);
  std::string saveSeq;
  for (const std::string& l : sentSince(m)) {
    if (contains(l, ",NORMTIME,121000")) saveSeq = l.substr(4, l.find(',', 4) - 4);
  }
  EXPECT(!saveSeq.empty());
  EXPECT(shownHas("Sending..."));
  fromMaster("ACK," + saveSeq + ",OK");
  EXPECT(shownHas("Saved"));
  EXPECT(shownHas("> 121 s"));
  m = outMark();
  fromMaster("BTN,SEL,LONG");  // nothing to save: close, and tell the master
  runFor(100);
  EXPECT(sentLineMatching(sentSince(m), "SET,", ",MENU,0"));
  EXPECT(!shownHas("10/12"));
  // Running time on/off is the display's own setting.
  fromMaster("MENU,OPEN");
  fromMaster("BTN,MINUS,SHORT");  // status page: back to the last item
  EXPECT(shownHas("12/12 Run time"));
  EXPECT(shownHas("> OFF"));
  fromMaster("BTN,PLUS,SHORT");
  EXPECT(shownHas("> ON"));
  EXPECT(!gLocal.showRunning);
  fromMaster("BTN,SEL,LONG");
  EXPECT(shownHas("Saved"));
  EXPECT(gLocal.showRunning);
  gLocal.showRunning = false;
  localSettingsLoad();
  EXPECT(gLocal.showRunning);
  fromMaster("BTN,SEL,LONG");
  runFor(100);
  // Idle: closes by itself after 30 s.
  fromMaster("MENU,OPEN");
  EXPECT(shownHas("1/12 Clients"));
  m = outMark();
  runFor(30100);
  EXPECT(sentLineMatching(sentSince(m), "SET,", ",MENU,0"));
  EXPECT(!shownHas("1/12 Clients"));

  // Restart from the web page, after the reply has gone out.
  EXPECT(gLastWebServer->request("/restart", {}));
  EXPECT(gLastWebServer->status == 200 && !sim::restarted);
  try {
    runFor(1500);
  } catch (const std::exception&) {
  }
  EXPECT(sim::restarted);

  printf("scenario display: %s (%d failed checks)\n", gFailures == 0 ? "PASS" : "FAIL", gFailures);
  return gFailures == 0 ? 0 : 1;
}
