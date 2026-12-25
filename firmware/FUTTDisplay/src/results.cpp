#include "results.h"

#include <FFat.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

#include <atomic>

#include "logbuf.h"
#include "split_pairer.h"

static const char* kFile = "/results.jsonl";
static const char* kNamespace = "sheets";

SheetConfig gSheets = {false, "", ""};

static bool gStorageOk = false;
static long gTotal = 0;
static long gUploaded = 0;
static uint32_t gNextRid = 1;
static SplitPairer gPairer;

static uint32_t gNextUploadMs = 0;
static uint32_t gUploadBackoffMs = 3000;

// ---------- Settings ----------

static void loadSheetSettings() {
  Preferences prefs;
  prefs.begin(kNamespace, true);
  gSheets.enabled = prefs.getBool("enabled", false);
  gSheets.url = prefs.getString("url", "");
  gSheets.secret = prefs.getString("secret", "");
  gUploaded = prefs.getLong("pos", 0);
  gNextRid = prefs.getULong("rid", 1);
  prefs.end();
}

void sheetsSave() {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  prefs.putBool("enabled", gSheets.enabled);
  prefs.putString("url", gSheets.url);
  prefs.putString("secret", gSheets.secret);
  prefs.end();
}

static void saveCounters() {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  prefs.putLong("pos", gUploaded);
  prefs.putULong("rid", gNextRid);
  prefs.end();
}

// ---------- File ----------

static long countLines() {
  if (!FFat.exists(kFile)) return 0;
  File f = FFat.open(kFile, "r");
  if (!f) return 0;
  long n = 0;
  while (f.available()) {
    f.readStringUntil('\n');
    n++;
  }
  f.close();
  return n;
}

static String jsonEscape(const String& in) {
  String out = in;
  out.replace("\\", "\\\\");
  out.replace("\"", "\\\"");
  return out;
}

// Reads "key":"value" from one of our own JSON lines.
static String jsonField(const String& line, const char* key) {
  String pattern = String("\"") + key + "\":\"";
  int start = line.indexOf(pattern);
  if (start < 0) return "";
  start += pattern.length();
  int end = start;
  while (end < (int)line.length() && !(line.charAt(end) == '"' && line.charAt(end - 1) != '\\')) {
    end++;
  }
  String value = line.substring(start, end);
  value.replace("\\\"", "\"");
  value.replace("\\\\", "\\");
  return value;
}

static String timestamp() {
  time_t now = time(nullptr);
  if (now > 1700000000) {  // set by NTP
    struct tm t;
    localtime_r(&now, &t);
    char buf[24];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &t);
    return String(buf);
  }
  return "boot+" + uptimeText();
}

static void writeRow(const char* mode, const String& id, const String& value, const String& id2,
                     const String& value2, bool uncertain) {
  if (!gStorageOk) {
    logLine("SYS", String("Result not stored (no file system): ") + mode + " " + value);
    return;
  }
  File f = FFat.open(kFile, "a");
  if (!f) {
    logLine("SYS", "ERROR: could not write " + String(kFile));
    return;
  }
  String line = "{\"rid\":\"" + String((unsigned long)gNextRid) + "\",\"ts\":\"" + timestamp() +
                "\",\"mode\":\"" + mode + "\",\"id\":\"" + jsonEscape(id) + "\",\"value\":\"" +
                jsonEscape(value) + "\",\"id2\":\"" + jsonEscape(id2) + "\",\"value2\":\"" +
                jsonEscape(value2) + "\",\"uncertain\":\"" + (uncertain ? "1" : "") + "\"}";
  f.println(line);
  f.close();
  gNextRid++;
  gTotal++;
  saveCounters();
}

static void writeSplit(const EvtInfo& s) {
  writeRow("SPLIT", s.tag, s.time, "", "", s.flagged);
}

// ---------- Events ----------

void resultsOnEvent(const EvtInfo& evt) {
  uint32_t now = millis();
  EvtInfo flushed;
  switch (evt.kind) {
    case EvtKind::Split:
      if (gPairer.onSplit(evt, now, &flushed)) writeSplit(flushed);
      break;
    case EvtKind::Finish: {
      EvtInfo split;
      bool didFlush = false;
      bool paired = gPairer.onFinish(evt, now, &split, &flushed, &didFlush);
      if (didFlush) writeSplit(flushed);
      writeRow("STANDARD", evt.tag, evt.time, paired ? "split" : "", paired ? split.time : "",
               evt.flagged);
      break;
    }
    case EvtKind::Paraslalom:
      writeRow("PARASLALOM", evt.lane, evt.time, evt.lane2, evt.margin, false);
      break;
    case EvtKind::Speed:
      writeRow("SPEED", "", evt.time, "", "", false);
      break;
    case EvtKind::Diff:  // derivable from the stored times
    case EvtKind::Other:
      break;
  }
}

// ---------- Upload ----------

// Where the row after the last one read starts, so that reading the next row
// does not have to pass all earlier ones.
static long gReadIndex = 0;
static uint32_t gReadOffset = 0;

static String rowAt(long index) {
  File f = FFat.open(kFile, "r");
  if (!f) return "";
  long i = 0;
  if (gReadIndex <= index && f.seek(gReadOffset)) i = gReadIndex;
  String line;
  for (; f.available(); i++) {
    String l = f.readStringUntil('\n');
    if (i == index) {
      line = l;
      gReadIndex = i + 1;
      gReadOffset = (uint32_t)f.position();
      break;
    }
  }
  f.close();
  line.trim();
  return line;
}

// The HTTPS request takes seconds (Apps Script is slow, and up to 12 s when
// the network is bad), so it runs in a task of its own. The main loop fills
// in the job, starts the task and picks up the answer; the task touches
// nothing but the job, and the main loop leaves the job alone while Running.
enum class JobState : int { Idle, Running, Done };
struct UploadJob {
  String url;
  String payload;
  int code;
  bool opened;
};
static UploadJob gJob;
static std::atomic<int> gJobState((int)JobState::Idle);
static bool gJobObsolete = false;  // the file was reset while it was running

static const uint32_t kUploadStackBytes = 12288;  // TLS needs a deep stack

static void postJob() {
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(12000);  // Apps Script can be slow to start
  HTTPClient http;
  http.setConnectTimeout(12000);
  http.setTimeout(12000);
  gJob.opened = http.begin(client, gJob.url);
  if (!gJob.opened) return;
  // Apps Script runs the script, then answers with a redirect. Following it
  // turns the POST into a GET elsewhere and often fails, so a 302 counts as
  // delivered.
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.addHeader("Content-Type", "application/json");
  gJob.code = http.POST(gJob.payload);
  http.end();
}

static void uploadTask(void* arg) {
  (void)arg;
  postJob();  // its objects are gone before the task deletes itself
  gJobState.store((int)JobState::Done, std::memory_order_release);
  vTaskDelete(nullptr);
}

static void scheduleUpload(uint32_t nowMs, bool ok) {
  if (ok) {
    gUploadBackoffMs = 3000;
  } else {
    gUploadBackoffMs = gUploadBackoffMs * 2 > 60000 ? 60000 : gUploadBackoffMs * 2;
    logLine("SHEETS", "Retrying in " + String(gUploadBackoffMs / 1000) + " s");
  }
  gNextUploadMs = nowMs + gUploadBackoffMs;
}

// Starts sending the next row, if there is one. False if it could not.
static bool startUpload() {
  if (!gSheets.enabled || gSheets.url.length() == 0) return true;
  if (WiFi.status() != WL_CONNECTED || gUploaded >= gTotal) return true;

  String row = rowAt(gUploaded);
  if (row.length() < 2) {
    gUploaded++;  // an empty or broken line: skip it
    saveCounters();
    return true;
  }
  gJob.url = gSheets.url;
  gJob.payload =
      row.substring(0, row.length() - 1) + ",\"secret\":\"" + jsonEscape(gSheets.secret) + "\"}";
  gJob.code = 0;
  gJob.opened = false;
  gJobObsolete = false;
  gJobState.store((int)JobState::Running, std::memory_order_release);
  // Core 0, where WiFi runs; the main loop has core 1.
  if (xTaskCreatePinnedToCore(uploadTask, "sheets", kUploadStackBytes, nullptr, 1, nullptr, 0) !=
      pdPASS) {
    gJobState.store((int)JobState::Idle, std::memory_order_release);
    logLine("SHEETS", "Not enough memory to start the upload");
    return false;
  }
  return true;
}

// The task is done. Returns true if the row was delivered.
static bool finishUpload() {
  if (!gJob.opened) {
    logLine("SHEETS", "Could not open the Apps Script URL");
    return false;
  }
  if (gJob.code == 200 || gJob.code == 302) {
    if (gJobObsolete) return true;  // the position no longer refers to this row
    gUploaded++;
    saveCounters();
    logLine("SHEETS", "Uploaded row " + String(gUploaded) + "/" + String(gTotal));
    return true;
  }
  String detail = gJob.code < 0 ? " (" + HTTPClient::errorToString(gJob.code) + ")" : String("");
  logLine("SHEETS", "Upload failed (HTTP " + String(gJob.code) + detail + ")");
  return false;
}

void resultsTick(uint32_t nowMs) {
  EvtInfo flushed;
  if (gPairer.tick(nowMs, &flushed)) writeSplit(flushed);

  int state = gJobState.load(std::memory_order_acquire);
  if (state == (int)JobState::Running) return;
  if (state == (int)JobState::Done) {
    gJobState.store((int)JobState::Idle, std::memory_order_release);
    scheduleUpload(nowMs, finishUpload());
    return;
  }
  if ((int32_t)(nowMs - gNextUploadMs) < 0) return;
  scheduleUpload(nowMs, startUpload());
}

// ---------- Maintenance ----------

void resultsInit() {
  loadSheetSettings();
  gStorageOk = FFat.begin(true);
  if (!gStorageOk) {
    logLine("SYS",
            "WARNING: FAT partition not mounted - results are not stored. "
            "Partition scheme must be 'TinyUF2 8MB (2MB APP/3.7MB FATFS)'.");
    return;
  }
  gTotal = countLines();
  if (gUploaded > gTotal) gUploaded = gTotal;
  logLine("SYS", "Results stored: " + String(gTotal) + " (" + String(gTotal - gUploaded) +
                     " not uploaded)");
}

long resultsTotal() {
  return gTotal;
}

long resultsUploaded() {
  return gUploaded;
}

static String csvField(const String& v) {
  String out = v;
  out.replace("\"", "\"\"");
  return "\"" + out + "\"";
}

String resultsCsv() {
  String csv = "rid,timestamp,mode,id,value,id2,value2,uncertain\n";
  File f = FFat.open(kFile, "r");
  if (!f) return csv;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    csv += jsonField(line, "rid") + "," + jsonField(line, "ts") + "," + jsonField(line, "mode") +
           "," + csvField(jsonField(line, "id")) + "," + csvField(jsonField(line, "value")) + "," +
           csvField(jsonField(line, "id2")) + "," + csvField(jsonField(line, "value2")) + "," +
           jsonField(line, "uncertain") + "\n";
  }
  f.close();
  return csv;
}

void resultsResendAll() {
  gJobObsolete = true;
  gUploaded = 0;
  saveCounters();
  gNextUploadMs = millis();
  logLine("WEB", "Upload position reset - all results will be sent again");
}

void resultsClear() {
  if (gStorageOk) FFat.remove(kFile);
  gJobObsolete = true;
  gReadIndex = 0;
  gReadOffset = 0;
  gTotal = 0;
  gUploaded = 0;
  saveCounters();  // rid keeps counting so old sheet rows are never matched
  logLine("WEB", "All stored results deleted");
}
