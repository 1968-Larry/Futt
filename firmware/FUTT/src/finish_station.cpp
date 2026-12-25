#include "finish_station.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ble_scan.h"
#include "display_link.h"
#include "identity.h"
#include "logging.h"
#include "oled.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "text_format.h"
#include "time_sync.h"

static ExpectedQueue gQueue;
static ResultStore gResults;
static PersonalBestStore gBests;
static uint32_t gLastPruneMs = 0;

static const int kLaneSlots = 49;  // GPIO numbers 0..48
static bool gHasOrphan[kLaneSlots];
static uint32_t gLastOrphanMs[kLaneSlots];

static Candidate gCandidates[kMaxBeaconCapacity];
static const int kMaxQueue = 50;  // MAXEXPECTEDRACERS upper limit

bool finishInit() {
  return gQueue.setCapacity((int)cfg.maxExpected) && gResults.setCapacity((int)cfg.maxResults) &&
         gBests.setCapacity((int)cfg.maxBests);
}

int finishQueueCount() {
  return gQueue.count();
}

const ResultStore& finishResults() {
  return gResults;
}

static void tagText(const ExpectedRacer& r, char* out, size_t outLen) {
  if (r.hasBeacon) {
    formatTagId(r.major, r.minor, out, outLen);
  } else {
    snprintf(out, outLen, "racer without tag");
  }
}

void finishPushCourse() {
  displayPushQueueCount(gQueue.count());
  if (gQueue.count() == 0) {
    displayPushRunning(false, 0, "");
    return;
  }
  const ExpectedRacer& first = gQueue.at(0);
  int32_t elapsed = (int32_t)(timeNow() - first.startSyncedMs);
  char tag[16];
  formatRacerTag(first.major, first.minor, first.startUncertain, tag, sizeof(tag));
  displayPushRunning(true, elapsed > 0 ? (uint32_t)elapsed : 0, tag);
}

static void removeFromQueue(int index) {
  gQueue.removeAt(index);
  finishPushCourse();
}

void finishStrikeFirst() {
  if (gQueue.count() == 0) {
    logMsg(LogCat::Queue, "PRG button: nobody on course to strike");
    return;
  }
  const ExpectedRacer& first = gQueue.at(0);
  char tag[24];
  tagText(first, tag, sizeof(tag));
  logMsg(LogCat::Queue, "%s struck with the PRG button (did not finish) - now %d on course", tag,
         gQueue.count() - 1);
  char racerTag[16];
  formatRacerTag(first.major, first.minor, first.startUncertain, racerTag, sizeof(racerTag));
  char line[24];
  snprintf(line, sizeof(line), "DNF%s", racerTag);
  displaySendEvent(line);
  oledSetLastEvent(line);
  removeFromQueue(0);
}

// ---------- START and SPLIT reports ----------

// With a local start (STARTIN set) no tag is read at the start, so the
// master always matches by queue order, whatever MODE says.
static MatchMode matchMode() {
  return cfg.startIn != 0 ? MatchMode::NoChip : cfg.mode;
}

void finishOnStartCrossing(const CrossingBody& body) {
  // A start stamped in the future, or older than EXPECTEDMAXAGE, is left
  // over from before the master restarted (a START resending a crossing
  // the old master never acknowledged): its time means nothing now.
  uint32_t now = timeNow();
  int32_t age = (int32_t)(now - body.syncedTime);
  if (age < -1000 || age > (int32_t)cfg.expectedMaxAgeMs) {
    logMsg(LogCat::Queue, "DISCARDED: start stamped %ld ms %s - from before a restart?",
           (long)(age < 0 ? -age : age), age < 0 ? "in the future" : "ago");
    return;
  }
  ExpectedRacer r;
  memset(&r, 0, sizeof(r));
  r.hasBeacon = (body.flags & kCrossHasBeacon) != 0;
  r.major = r.hasBeacon ? body.major : 0;
  r.minor = r.hasBeacon ? body.minor : 0;
  r.startUncertain = (body.flags & kCrossUncertain) != 0;
  r.queuedAtMs = millis();
  r.startSyncedMs = body.syncedTime;

  bool dropped = false;
  if (gQueue.count() >= gQueue.capacity()) {
    char oldest[24];
    tagText(gQueue.at(0), oldest, sizeof(oldest));
    logMsg(LogCat::Queue, "Queue full (MAXEXPECTEDRACERS=%d) - oldest (%s) removed",
           gQueue.capacity(), oldest);
  }
  gQueue.add(r, &dropped);
  char tag[24];
  tagText(r, tag, sizeof(tag));
  logMsg(LogCat::Queue, "%s left start%s - added to queue (now %d on course)", tag,
         r.startUncertain ? " (START unsure)" : "", gQueue.count());
  finishPushCourse();
}

void finishOnSplitCrossing(const CrossingBody& body) {
  int index = gQueue.oldestWithoutSplit();
  if (index < 0) {
    logMsg(LogCat::Split, "No racer on course without a split time - split ignored");
    return;
  }
  ExpectedRacer& r = gQueue.at(index);
  r.hasSplit = true;
  r.splitSyncedMs = body.syncedTime;
  r.split.present = (body.flags & kCrossHasBeacon) != 0;
  r.split.confident = r.split.present && (body.flags & kCrossUncertain) == 0;
  r.split.major = r.split.present ? body.major : 0;
  r.split.minor = r.split.present ? body.minor : 0;

  bool contradicts = splitContradictsLabel(r);
  if (contradicts) {
    char seen[24];
    char label[24];
    formatTagId(r.split.major, r.split.minor, seen, sizeof(seen));
    formatTagId(r.major, r.minor, label, sizeof(label));
    logMsg(LogCat::Split,
           "WARNING: split saw %s but the next racer is labelled %s - order kept, "
           "identity now unconfirmed",
           seen, label);
  }

  uint32_t elapsed = r.splitSyncedMs >= r.startSyncedMs ? r.splitSyncedMs - r.startSyncedMs : 0;
  logMsg(LogCat::Split, "Racer %d of %d reached the split at %lu ms (%lu ms after start)",
         index + 1, gQueue.count(), (unsigned long)r.splitSyncedMs, (unsigned long)elapsed);

  if (cfg.splitLive) {
    char timeText[16];
    char tag[16];
    formatRaceTime(elapsed, timeText, sizeof(timeText));
    formatRacerTag(r.hasBeacon ? r.major : 0, r.hasBeacon ? r.minor : 0, contradicts, tag,
                   sizeof(tag));
    char line[40];
    snprintf(line, sizeof(line), "S %s%s", timeText, tag);
    displaySendEvent(line);
  }
}

// ---------- Finish ----------

static bool lookupBest(void* ctx, uint16_t major, uint16_t minor, uint32_t* bestMs) {
  return static_cast<PersonalBestStore*>(ctx)->find(major, minor, bestMs);
}

static void printResults() {
  logMsg(LogCat::Result, "===== RESULTS =====");
  logMsg(LogCat::Result, "Tag                 Start(ms)   Finish(ms)  Time      Status");
  for (int i = 0; i < gResults.count(); i++) {
    const ResultRow& row = gResults.at(i);
    char tag[24];
    formatTagId(row.major, row.minor, tag, sizeof(tag));
    if (row.hasStart) {
      char timeText[16];
      formatRaceTime(row.finishSyncedMs - row.startSyncedMs, timeText, sizeof(timeText));
      logMsg(LogCat::Result, "%-18s  %10lu  %10lu  %-8s  %s", tag, (unsigned long)row.startSyncedMs,
             (unsigned long)row.finishSyncedMs, timeText, statusName(row.status));
    } else {
      logMsg(LogCat::Result, "%-18s  %10s  %10lu  %-8s  %s", tag, "-",
             (unsigned long)row.finishSyncedMs, "-", statusName(row.status));
    }
  }
  logMsg(LogCat::Result, "===================");
}

static bool isFlagged(ResultStatus status) {
  return status == ResultStatus::Uncertain || status == ResultStatus::Estimated;
}

// Everything decided about one finish trigger.
struct FinishOutcome {
  ResultStatus status;
  bool hasIdentity;
  uint16_t major;
  uint16_t minor;
  bool hasStart;
  uint32_t startMs;
  uint32_t finishMs;
  uint32_t elapsedMs;
  bool hasDiff;  // compared against a personal best
  int32_t diffMs;
};

// Collects the tags around the finish and applies the matching rules.
static FinishDecision decide(uint32_t syncedMs, int* candidateCount) {
  uint32_t now = millis();
  int n = bleCandidates(now, cfg.crossWindowMs, gCandidates, kMaxBeaconCapacity);
  *candidateCount = n;
  char tag[24];
  for (int i = 0; i < n; i++) {
    formatTagId(gCandidates[i].major, gCandidates[i].minor, tag, sizeof(tag));
    logMsg(LogCat::Crossing, "  candidate %s rssi=%d, heard %lu ms ago", tag, gCandidates[i].rssi,
           (unsigned long)gCandidates[i].ageMs);
  }

  bool dnf[kMaxQueue];
  for (int i = 0; i < gQueue.count() && i < kMaxQueue; i++) {
    const ExpectedRacer& r = gQueue.at(i);
    dnf[i] = r.hasBeacon && bleTagSilentFor(r.major, r.minor, now, cfg.dnfSuspectMs);
  }

  FinishInput in;
  in.candidates = gCandidates;
  in.candidateCount = n;
  in.queue = &gQueue;
  in.dnfSuspect = dnf;
  in.mode = matchMode();
  in.finishRssiMinDbm = cfg.finishRssiMinDbm;
  in.guessMultiplier = cfg.guessMult;
  in.finishSyncedMs = syncedMs;
  in.bestLookup = lookupBest;
  in.bestLookupCtx = &gBests;
  FinishDecision d = decideFinish(in);

  if (d.usedExpected) {
    formatTagId(d.major, d.minor, tag, sizeof(tag));
    logMsg(LogCat::Crossing, "Expected tag %s at the finish (rssi=%d) - racer %d of %d", tag,
           d.rssi, d.slot + 1, gQueue.count());
    return d;
  }
  if (matchMode() != MatchMode::NoChip && gQueue.count() > 0) {
    logMsg(LogCat::Crossing, "None of the %d expected tags confirmed at the finish",
           gQueue.count());
  }
  if (d.usedQueueGuess) {
    if (d.allLookedDnf) {
      logMsg(LogCat::Queue, "All queued tags have been silent long (DNF?) - using all of them");
    }
    logMsg(LogCat::Queue, "Guessing from queue order (mode %s, %s): racer %d of %d",
           matchModeName(matchMode()), d.guessAmbiguous ? "several waiting" : "only candidate",
           d.slot + 1, gQueue.count());
  } else if (d.slot < 0) {
    logMsg(LogCat::Crossing, "No queued racer matches");
  }
  return d;
}

// Rejects triggers that cannot be a real finish. May remove a broken queue
// entry. Returns false if the trigger is to be ignored.
static bool plausible(const FinishDecision& d, uint32_t syncedMs, uint8_t pin) {
  if (d.slot >= 0) {
    const ExpectedRacer& r = gQueue.at(d.slot);
    if (r.startSyncedMs > syncedMs) {
      // The clocks disagree (e.g. a unit restarted); this entry can never
      // give a valid time.
      logMsg(LogCat::Crossing,
             "DISCARDED: start (%lu ms) is after the finish (%lu ms) - clock mismatch, "
             "queue entry removed",
             (unsigned long)r.startSyncedMs, (unsigned long)syncedMs);
      removeFromQueue(d.slot);
      return false;
    }
    uint32_t elapsed = syncedMs - r.startSyncedMs;
    if (elapsed < cfg.minTimeMs) {
      logMsg(LogCat::Crossing,
             "DISCARDED: %lu ms is below MINTIME (%lu ms) - bounce or double trigger, queue kept",
             (unsigned long)elapsed, (unsigned long)cfg.minTimeMs);
      return false;
    }
    return true;
  }
  if (pin >= kLaneSlots) return true;
  // Two unmatched finishes on the same input this close together are a
  // bounce, not two racers nobody saw start.
  bool bounce = gHasOrphan[pin] && gLastOrphanMs[pin] <= syncedMs &&
                syncedMs - gLastOrphanMs[pin] < cfg.orphanDebounceMs;
  gHasOrphan[pin] = true;
  gLastOrphanMs[pin] = syncedMs;
  if (bounce) {
    logMsg(LogCat::Crossing, "DISCARDED: unmatched finish on GPIO%u within %lu ms of the last", pin,
           (unsigned long)cfg.orphanDebounceMs);
    return false;
  }
  return true;
}

// Status and the identity to show, including the split+finish consensus.
static FinishOutcome evaluate(const FinishDecision& d, const ExpectedRacer* matched,
                              int candidateCount, uint32_t syncedMs) {
  FinishOutcome o;
  o.status = finishStatus(d, matchMode(), matched);
  o.hasIdentity = d.hasIdentity;
  o.major = d.major;
  o.minor = d.minor;
  o.hasStart = matched != nullptr;
  o.startMs = o.hasStart ? matched->startSyncedMs : 0;
  o.finishMs = syncedMs;
  o.elapsedMs = o.hasStart ? syncedMs - o.startMs : 0;
  o.hasDiff = false;
  o.diffMs = 0;

  if (matched != nullptr && cfg.consensusLabel && isFlagged(o.status) &&
      matchMode() != MatchMode::NoChip) {
    uint16_t major;
    uint16_t minor;
    if (consensusIdentity(*matched, gCandidates, candidateCount, cfg.finishRssiMinDbm, &major,
                          &minor) &&
        (!o.hasIdentity || major != o.major || minor != o.minor)) {
      char agreed[24];
      char label[24];
      formatTagId(major, minor, agreed, sizeof(agreed));
      formatTagId(o.major, o.minor, label, sizeof(label));
      logMsg(LogCat::Result, "Split and finish both saw %s (START said %s) - shown as %s", agreed,
             label, agreed);
      o.hasIdentity = true;
      o.major = major;
      o.minor = minor;
    }
  }
  if (!o.hasIdentity) {
    o.major = 0;
    o.minor = 0;
  }
  return o;
}

// Only confirmed (OK) results are compared with, and may improve, a
// personal best: a guessed identity must never touch someone's best.
static void applyPersonalBest(FinishOutcome* o) {
  if (!o->hasStart || !o->hasIdentity || o->status != ResultStatus::Ok) return;
  uint32_t best;
  if (gBests.find(o->major, o->minor, &best)) {
    o->hasDiff = true;
    o->diffMs = (int32_t)o->elapsedMs - (int32_t)best;  // against the best before this run
  }
  float limit = (float)cfg.normTimeMs * cfg.resultMult;
  if ((float)o->elapsedMs > limit) {
    char tag[24];
    formatTagId(o->major, o->minor, tag, sizeof(tag));
    logMsg(LogCat::Result,
           "%s: %lu ms is over RESULTMULT x NORMTIME (%.0f ms) - personal best not updated", tag,
           (unsigned long)o->elapsedMs, (double)limit);
  } else if (!gBests.update(o->major, o->minor, o->elapsedMs)) {
    logMsg(LogCat::Result, "Personal best table full (MAXPERSONALBESTS=%d) - not stored",
           gBests.capacity());
  }
}

static void recordResult(const FinishOutcome& o, char* timeText, size_t timeLen) {
  ResultRow row;
  row.major = o.major;
  row.minor = o.minor;
  row.startSyncedMs = o.startMs;
  row.finishSyncedMs = o.finishMs;
  row.status = o.status;
  row.hasStart = o.hasStart;
  gResults.add(row);

  char tag[24];
  formatTagId(o.major, o.minor, tag, sizeof(tag));
  if (o.hasStart) {
    formatRaceTime(o.elapsedMs, timeText, timeLen);
  } else {
    snprintf(timeText, timeLen, "-");
  }
  if (o.hasDiff) {
    logMsg(LogCat::Result, "%s: %s time=%s (%+ld ms vs personal best)", tag, statusName(o.status),
           timeText, (long)o.diffMs);
  } else {
    logMsg(LogCat::Result, "%s: %s time=%s", tag, statusName(o.status), timeText);
  }
}

// The display puts the newest line on top, so the split recap goes first,
// then the comparison with the personal best, then the time itself. A
// finish without a start (NOSTART) shows nothing.
static void showResult(const FinishOutcome& o, const ExpectedRacer* matched, const char* timeText,
                       uint8_t pin) {
  bool flagged = isFlagged(o.status);
  char racerTag[16];
  formatRacerTag(o.major, o.minor, flagged, racerTag, sizeof(racerTag));
  char line[48];
  if (o.hasStart) {
    if (matched->hasSplit) {
      uint32_t splitMs =
          matched->splitSyncedMs >= o.startMs ? matched->splitSyncedMs - o.startMs : 0;
      char splitText[16];
      formatRaceTime(splitMs, splitText, sizeof(splitText));
      snprintf(line, sizeof(line), "S %s%s", splitText, racerTag);
      displaySendEvent(line);
    }
    if (o.hasDiff && cfg.showDiff) {
      char diffText[16];
      formatRaceTime((uint32_t)(o.diffMs >= 0 ? o.diffMs : -o.diffMs), diffText, sizeof(diffText));
      snprintf(line, sizeof(line), "%c%s", o.diffMs >= 0 ? '+' : '-', diffText);
      displaySendEvent(line);
    }
    snprintf(line, sizeof(line), "%s%s", timeText, racerTag);
    displaySendEvent(line);
  }

  if (o.hasIdentity) {
    snprintf(line, sizeof(line), "L%u %s#%u %s", pin, flagged ? "*" : "", o.minor, timeText);
  } else {
    snprintf(line, sizeof(line), "L%u %s", pin, o.hasStart ? timeText : "no start");
  }
  oledSetLastEvent(line);
}

void finishOnTrigger(uint32_t syncedMs, uint8_t pin) {
  logMsg(LogCat::Crossing, "FINISH trigger on GPIO%u at synced time %lu ms", pin,
         (unsigned long)syncedMs);
  int candidateCount = 0;
  FinishDecision d = decide(syncedMs, &candidateCount);
  if (!plausible(d, syncedMs, pin)) return;

  const ExpectedRacer* matched = d.slot >= 0 ? &gQueue.at(d.slot) : nullptr;
  FinishOutcome o = evaluate(d, matched, candidateCount, syncedMs);
  applyPersonalBest(&o);
  char timeText[16];
  recordResult(o, timeText, sizeof(timeText));
  showResult(o, matched, timeText, pin);

  if (d.slot >= 0) removeFromQueue(d.slot);
  // Last: a long table takes a while on the serial ports, and the display
  // should have the result first.
  printResults();
}

// ---------- Housekeeping ----------

void finishTick(uint32_t nowMs) {
  if ((uint32_t)(nowMs - gLastPruneMs) < cfg.pruneExpectedMs) return;
  gLastPruneMs = nowMs;
  int index;
  while ((index = gQueue.findStale(nowMs, cfg.expectedMaxAgeMs)) >= 0) {
    char tag[24];
    tagText(gQueue.at(index), tag, sizeof(tag));
    logMsg(LogCat::Queue, "%s removed from the queue (no finish within %lu min)", tag,
           (unsigned long)(cfg.expectedMaxAgeMs / 60000UL));
    removeFromQueue(index);
  }
}

// ---------- Capacity hooks ----------

// Growing (or shrinking without losing entries) applies at once; shrinking
// below what is stored is applied by a restart after the ACK.
template <typename Store>
static bool applyCapacity(Store& store, uint32_t raw, char* err, size_t errLen) {
  if ((int)raw < store.count()) {
    appRequestRestartAfterAck();
    return true;
  }
  if (!store.setCapacity((int)raw)) {
    snprintf(err, errLen, "out of memory");
    return false;
  }
  return true;
}

bool hookMaxExpected(uint32_t raw, char* err, size_t errLen) {
  return applyCapacity(gQueue, raw, err, errLen);
}

bool hookMaxResults(uint32_t raw, char* err, size_t errLen) {
  return applyCapacity(gResults, raw, err, errLen);
}

bool hookMaxBests(uint32_t raw, char* err, size_t errLen) {
  return applyCapacity(gBests, raw, err, errLen);
}
