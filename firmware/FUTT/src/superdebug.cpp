#include "superdebug.h"

#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "device.h"
#include "display_link.h"
#include "../hw_config.h"
#include "peers.h"
#include "radio_link.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "text_format.h"
#include "time_sync.h"

static const int kRingLines = 200;
static const int kLineLen = 112;
static const size_t kMaxDumpBytes = (size_t)kRingLines * kLineLen;

// ---------- Ring buffer (all roles) ----------

static char gRing[kRingLines][kLineLen];
static int gRingCount = 0;
static int gRingNext = 0;

void superDebugCapture(LogCat cat, const char* line) {
  int level = cfg.superDebugLevel;
  if (level <= 0) return;
  if (level == 1 && !logCatIsEvent(cat)) return;
  snprintf(gRing[gRingNext], kLineLen, "%lu %s", (unsigned long)timeNow(), line);
  gRingNext = (gRingNext + 1) % kRingLines;
  if (gRingCount < kRingLines) gRingCount++;
}

// i = 0 is the oldest line held.
static const char* ringLine(int i) {
  int first = gRingCount < kRingLines ? 0 : gRingNext;
  return gRing[(first + i) % kRingLines];
}

static void ringClear() {
  gRingCount = 0;
  gRingNext = 0;
}

bool hookSuperDebugLevel(uint32_t raw, char* err, size_t errLen) {
  (void)err;
  (void)errLen;
  if ((int32_t)raw != cfg.superDebugLevel) {
    logMsg(LogCat::SuperDebug, "Capture level %ld", (long)(int32_t)raw);
  }
  return true;
}

// Dump output bypasses logMsg so the lines are not captured again.
static void printDumpLine(const char* line) {
  Serial.println(line);
  displaySendDebug(line);
}

// ---------- Master: fetch ----------

struct Source {
  uint8_t mac[6];
};

static const int kMaxSources = 8;
static Source gSources[kMaxSources];
static int gSourceCount = 0;
static int gCurrent = -1;
static bool gFetching = false;
static uint32_t gFetchStartMs = 0;
static uint32_t gLastProgressMs = 0;
static uint8_t gRequestRetries = 0;
static char* gCollect = nullptr;  // text received from the current source
static size_t gCollectLen = 0;
static bool gCollectDone = false;

bool superDebugFetchActive() {
  return gFetching;
}

static void sendDumpRequest() {
  DumpRequestBody body;
  memset(&body, 0, sizeof(body));
  memcpy(body.target, gSources[gCurrent].mac, 6);
  radioSendNow(FrameType::DumpRequest, &body, sizeof(body));
  gLastProgressMs = millis();
  char mac[13];
  macToStr(gSources[gCurrent].mac, mac);
  logMsg(LogCat::SuperDebug, "Requesting buffer from %s (%d of %d)", mac, gCurrent + 1,
         gSourceCount);
}

static void printCollected(bool complete) {
  char mac[13];
  macToStr(gSources[gCurrent].mac, mac);
  char header[48];
  snprintf(header, sizeof(header), "--- %s%s ---", mac, complete ? "" : " (INCOMPLETE)");
  printDumpLine(header);
  if (gCollect == nullptr) return;
  gCollect[gCollectLen] = '\0';
  char* line = gCollect;
  while (*line != '\0') {
    char* nl = strchr(line, '\n');
    if (nl != nullptr) *nl = '\0';
    if (*line != '\0') printDumpLine(line);
    if (nl == nullptr) break;
    line = nl + 1;
  }
}

static void startSource(int index) {
  gCurrent = index;
  gCollectLen = 0;
  gCollectDone = false;
  gRequestRetries = 0;
  sendDumpRequest();
}

static void finishFetch() {
  printDumpLine("===== SUPERDEBUG DUMP END =====");
  free(gCollect);
  gCollect = nullptr;
  gFetching = false;
}

void superDebugStartFetch() {
  if (gFetching) {
    logMsg(LogCat::SuperDebug, "A fetch is already running");
    return;
  }
  gCollect = (char*)malloc(kMaxDumpBytes + 1);

  printDumpLine("===== SUPERDEBUG DUMP START =====");
  char header[48];
  snprintf(header, sizeof(header), "--- MASTER (%s) ---", gDevice.id);
  printDumpLine(header);
  for (int i = 0; i < gRingCount; i++) printDumpLine(ringLine(i));
  ringClear();

  gSourceCount = 0;
  for (int i = 0; i < peersCount() && gSourceCount < kMaxSources; i++) {
    if (!peersAt(i).online) continue;
    memcpy(gSources[gSourceCount++].mac, peersAt(i).mac, 6);
  }
  if (gCollect == nullptr && gSourceCount > 0) {
    logMsg(LogCat::SuperDebug, "ERROR: out of memory - client buffers not fetched");
    gSourceCount = 0;
  }
  if (gSourceCount == 0) {
    finishFetch();
    return;
  }
  gFetching = true;
  gFetchStartMs = millis();
  startSource(0);
}

void superDebugOnChunk(const uint8_t* src, const LogChunkBody& body, bool isNew) {
  if (!gFetching || gCurrent < 0 || !isNew) return;
  if (!macEquals(src, gSources[gCurrent].mac) || gCollectDone) return;
  gLastProgressMs = millis();
  size_t n = body.len > kLogChunkTextSize ? kLogChunkTextSize : body.len;
  if (gCollectLen + n > kMaxDumpBytes) n = kMaxDumpBytes - gCollectLen;
  memcpy(gCollect + gCollectLen, body.text, n);
  gCollectLen += n;
  if (body.flags & kLogChunkLast) gCollectDone = true;
}

static void masterTick(uint32_t nowMs) {
  if (!gFetching) return;
  bool overall = (uint32_t)(nowMs - gFetchStartMs) > cfg.sdTimeoutMs;

  if (!gCollectDone && !overall) {
    if ((uint32_t)(nowMs - gLastProgressMs) < cfg.sdPeerWaitMs) return;
    if (gCollectLen == 0 && gRequestRetries < cfg.maxRetries) {
      gRequestRetries++;  // the request itself was probably lost
      sendDumpRequest();
      return;
    }
    if (gCollectLen > 0 && gRequestRetries < cfg.maxRetries) {
      gRequestRetries++;  // the client is retrying a chunk; give it time
      gLastProgressMs = nowMs;
      return;
    }
  }

  printCollected(gCollectDone);
  if (overall) {
    logMsg(LogCat::SuperDebug, "SUPERDEBUGTIMEOUT reached - remaining units skipped");
  }
  if (overall || gCurrent + 1 >= gSourceCount) {
    finishFetch();
    return;
  }
  startSource(gCurrent + 1);
}

// ---------- Client: send ----------

static char* gSendBuf = nullptr;
static size_t gSendLen = 0;
static size_t gSendPos = 0;
static bool gSending = false;

static void queueNextChunk();

static void onChunkDone(bool delivered) {
  if (!delivered) {
    logMsg(LogCat::SuperDebug, "Dump aborted - a chunk was not acknowledged");
    free(gSendBuf);
    gSendBuf = nullptr;
    gSending = false;
    return;
  }
  if (gSendPos >= gSendLen) {
    free(gSendBuf);
    gSendBuf = nullptr;
    gSending = false;
    logMsg(LogCat::SuperDebug, "Dump delivered");
    return;
  }
  queueNextChunk();
}

static void queueNextChunk() {
  LogChunkBody body;
  memset(&body, 0, sizeof(body));
  size_t n = gSendLen - gSendPos;
  if (n > kLogChunkTextSize) n = kLogChunkTextSize;
  memcpy(body.text, gSendBuf + gSendPos, n);
  body.len = (uint8_t)n;
  gSendPos += n;
  if (gSendPos >= gSendLen) body.flags |= kLogChunkLast;
  if (!radioSendReliable(FrameType::LogChunk, &body, sizeof(body), TxPriority::Low, onChunkDone)) {
    logMsg(LogCat::SuperDebug, "Dump aborted - send queue full");
    free(gSendBuf);
    gSendBuf = nullptr;
    gSending = false;
  }
}

void superDebugOnDumpRequest() {
  if (gSending) return;  // a repeated request while already sending
  size_t total = 0;
  for (int i = 0; i < gRingCount; i++) total += strlen(ringLine(i)) + 1;
  gSendBuf = (char*)malloc(total + 1);
  if (gSendBuf == nullptr) {
    logMsg(LogCat::SuperDebug, "ERROR: out of memory - dump not sent");
    return;
  }
  size_t pos = 0;
  for (int i = 0; i < gRingCount; i++) {
    size_t n = strlen(ringLine(i));
    memcpy(gSendBuf + pos, ringLine(i), n);
    pos += n;
    gSendBuf[pos++] = '\n';
  }
  gSendLen = pos;
  gSendPos = 0;
  ringClear();
  gSending = true;
  logMsg(LogCat::SuperDebug, "Sending %u bytes of buffered log to the master", (unsigned)gSendLen);
  queueNextChunk();  // an empty buffer still sends one (empty, last) chunk
}

void superDebugTick(uint32_t nowMs) {
  if (isMaster()) masterTick(nowMs);
}
