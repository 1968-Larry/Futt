#include "start_station.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "ble_scan.h"
#include "device.h"
#include "identity.h"
#include "logging.h"
#include "oled.h"
#include "protocol.h"
#include "radio_link.h"
#include "settings_table.h"
#include "text_format.h"
#include "time_sync.h"

struct PendingCrossing {
  uint32_t syncedMs;
  uint8_t pin;
  bool decided;         // identification final, ready to send
  uint32_t deadlineMs;  // local millis(): decide by then at the latest
  LocalIdResult id;
  int candidateCount;
};

static const int kPendingSlots = 4;
static PendingCrossing gPending[kPendingSlots];
static int gPendingCount = 0;

static const int kLaneSlots = 49;  // GPIO numbers 0..48
static bool gHasLastTrigger[kLaneSlots];
static uint32_t gLastTriggerMs[kLaneSlots];

static Candidate gCandidates[kMaxBeaconCapacity];

static const char* stationName() {
  return gDevice.role == Role::Split ? "SPLIT" : "START";
}

static LocalIdResult identifyNow(int* candidateCount) {
  uint32_t now = millis();
  int n = bleCandidates(now, cfg.crossWindowMs, gCandidates, kMaxBeaconCapacity);
  *candidateCount = n;
  char tag[24];
  for (int i = 0; i < n; i++) {
    formatTagId(gCandidates[i].major, gCandidates[i].minor, tag, sizeof(tag));
    logMsg(LogCat::Crossing, "  candidate %s rssi=%d, heard %lu ms ago", tag, gCandidates[i].rssi,
           (unsigned long)gCandidates[i].ageMs);
  }
  LocalIdInput in;
  in.candidates = gCandidates;
  in.count = n;
  in.mode = cfg.mode;
  in.confidenceMarginDb = cfg.confMarginDb;
  in.rssiFloorDbm = gDevice.role == Role::Split ? cfg.splitRssiMinDbm : cfg.startRssiMinDbm;
  return identifyLocal(in);
}

static void logIdentity(const LocalIdResult& id, int candidateCount) {
  if (!id.identified) {
    logMsg(LogCat::Crossing, "No tag identified (%d candidate(s), mode %s)", candidateCount,
           matchModeName(cfg.mode));
    return;
  }
  char tag[24];
  formatTagId(id.major, id.minor, tag, sizeof(tag));
  if (id.margin == kNoMargin) {
    logMsg(LogCat::Crossing, "Strongest tag %s rssi=%d, only candidate: %s", tag, id.rssi,
           id.uncertain ? "UNCERTAIN (weak)" : "confident");
  } else {
    logMsg(LogCat::Crossing, "Strongest tag %s rssi=%d, %d dB ahead of the next: %s", tag, id.rssi,
           id.margin, id.uncertain ? "UNCERTAIN" : "confident");
  }
}

static void sendCrossing(const PendingCrossing& p) {
  CrossingBody body;
  memset(&body, 0, sizeof(body));
  body.syncedTime = p.syncedMs;
  body.lane = p.pin;
  body.role = (uint8_t)gDevice.role;
  body.candidates = (uint8_t)(p.candidateCount > 255 ? 255 : p.candidateCount);
  body.margin = p.id.margin;
  if (p.id.identified) {
    body.major = p.id.major;
    body.minor = p.id.minor;
    body.rssi = (int8_t)(p.id.rssi < -128 ? -128 : p.id.rssi);
    body.flags |= kCrossHasBeacon;
    if (p.id.uncertain) body.flags |= kCrossUncertain;
  }
  if (!radioSendReliable(FrameType::Crossing, &body, sizeof(body), TxPriority::High, nullptr)) {
    logMsg(LogCat::Crossing, "ERROR: crossing at %lu ms could not be queued for sending",
           (unsigned long)p.syncedMs);
  }

  char line[32];
  if (p.id.identified) {
    snprintf(line, sizeof(line), "L%u #%u%s", p.pin, p.id.minor, p.id.uncertain ? " ?" : "");
  } else {
    snprintf(line, sizeof(line), "L%u no tag", p.pin);
  }
  oledSetLastEvent(line);
}

void startStationOnTrigger(uint32_t localMs, uint8_t pin) {
  if (!timeIsSynced()) {
    logMsg(LogCat::Crossing,
           "DISCARDED: trigger on GPIO%u before the first time sync with the master", pin);
    return;
  }
  uint32_t syncedMs = timeToSynced(localMs);
  logMsg(LogCat::Crossing, "%s trigger on GPIO%u at synced time %lu ms", stationName(), pin,
         (unsigned long)syncedMs);

  // STARTBOUNCE: a second trigger on the same input this soon is a bounce.
  if (pin < kLaneSlots) {
    bool bounce = gHasLastTrigger[pin] && gLastTriggerMs[pin] <= syncedMs &&
                  syncedMs - gLastTriggerMs[pin] < cfg.startBounceMs;
    gHasLastTrigger[pin] = true;
    gLastTriggerMs[pin] = syncedMs;
    if (bounce) {
      logMsg(LogCat::Crossing, "DISCARDED: GPIO%u triggered again within %lu ms (bounce)", pin,
             (unsigned long)cfg.startBounceMs);
      return;
    }
  }

  if (gPendingCount >= kPendingSlots) {
    logMsg(LogCat::Crossing, "WARNING: %d crossings already waiting - trigger dropped",
           kPendingSlots);
    return;
  }

  PendingCrossing& p = gPending[gPendingCount++];
  p.syncedMs = syncedMs;
  p.pin = pin;
  p.id = identifyNow(&p.candidateCount);
  logIdentity(p.id, p.candidateCount);
  p.decided = !p.id.uncertain;
  p.deadlineMs = millis() + cfg.identWaitMs;
  if (!p.decided) {
    logMsg(LogCat::Crossing, "Ambiguous identification - deciding within %lu ms",
           (unsigned long)cfg.identWaitMs);
  } else if (gPendingCount > 1) {
    logMsg(LogCat::Crossing, "Waiting behind an earlier undecided crossing");
  }
  startStationTick(millis());
}

void startStationTick(uint32_t nowMs) {
  while (gPendingCount > 0) {
    PendingCrossing& head = gPending[0];
    if (!head.decided) {
      if ((int32_t)(nowMs - head.deadlineMs) < 0) return;
      logMsg(LogCat::Crossing, "Deciding crossing at %lu ms now", (unsigned long)head.syncedMs);
      head.id = identifyNow(&head.candidateCount);
      logIdentity(head.id, head.candidateCount);
      head.decided = true;
    }
    sendCrossing(head);
    for (int i = 1; i < gPendingCount; i++) gPending[i - 1] = gPending[i];
    gPendingCount--;
  }
}
