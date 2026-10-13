#include "identity.h"

static int8_t clampMargin(int value) {
  if (value > 127) return 127;
  if (value < -127) return -127;
  return (int8_t)value;
}

// Strongest candidate; on equal RSSI the first one wins.
static int strongestIndex(const Candidate* candidates, int count) {
  int best = -1;
  int bestRssi = -999;
  for (int i = 0; i < count; i++) {
    if (candidates[i].rssi > bestRssi) {
      bestRssi = candidates[i].rssi;
      best = i;
    }
  }
  return best;
}

// RSSI margin from candidates[chosen] to the best of the others.
static int8_t marginToRunnerUp(const Candidate* candidates, int count, int chosen) {
  int runnerUp = -999;
  for (int i = 0; i < count; i++) {
    if (i != chosen && candidates[i].rssi > runnerUp) runnerUp = candidates[i].rssi;
  }
  if (runnerUp == -999) return kNoMargin;
  return clampMargin(candidates[chosen].rssi - runnerUp);
}

LocalIdResult identifyLocal(const LocalIdInput& in) {
  LocalIdResult r;
  r.identified = false;
  r.index = -1;
  r.major = 0;
  r.minor = 0;
  r.rssi = -999;
  r.margin = kNoMargin;
  r.uncertain = false;

  if (in.mode == MatchMode::NoChip) return r;
  int chosen = strongestIndex(in.candidates, in.count);
  if (chosen < 0) return r;

  r.identified = true;
  r.index = chosen;
  r.major = in.candidates[chosen].major;
  r.minor = in.candidates[chosen].minor;
  r.rssi = in.candidates[chosen].rssi;
  r.margin = marginToRunnerUp(in.candidates, in.count, chosen);
  if (r.margin != kNoMargin && r.margin < in.confidenceMarginDb) r.uncertain = true;
  if (r.rssi < in.rssiFloorDbm) r.uncertain = true;
  return r;
}

static void clearDecision(FinishDecision* d) {
  d->slot = -1;
  d->usedExpected = false;
  d->usedQueueGuess = false;
  d->guessAmbiguous = false;
  d->allLookedDnf = false;
  d->candidateIndex = -1;
  d->hasIdentity = false;
  d->major = 0;
  d->minor = 0;
  d->rssi = -999;
  d->margin = kNoMargin;
}

// Queue-order guess. Returns the chosen queue index or -1 if the queue is
// empty.
static int guessFromQueue(const FinishInput& in, FinishDecision* d) {
  const ExpectedQueue& q = *in.queue;
  if (q.count() == 0) return -1;

  // Racers whose tag has gone silent for a long time have probably given
  // up, so they are skipped - unless that leaves nobody.
  int active[64];
  int activeCount = 0;
  const int maxActive = (int)(sizeof(active) / sizeof(active[0]));
  for (int i = 0; i < q.count() && activeCount < maxActive; i++) {
    bool silent = q.at(i).hasBeacon && in.dnfSuspect != nullptr && in.dnfSuspect[i];
    if (!silent) active[activeCount++] = i;
  }
  if (activeCount == 0) {
    d->allLookedDnf = true;
    for (int i = 0; i < q.count() && activeCount < maxActive; i++) active[activeCount++] = i;
  }

  d->guessAmbiguous = activeCount > 1;
  if (!d->guessAmbiguous) return active[0];

  // Several possible: prefer the oldest whose time would be plausible
  // compared with their own personal best.
  for (int a = 0; a < activeCount; a++) {
    const ExpectedRacer& racer = q.at(active[a]);
    if (!racer.hasBeacon || in.bestLookup == nullptr) continue;
    uint32_t best;
    if (!in.bestLookup(in.bestLookupCtx, racer.major, racer.minor, &best)) continue;
    uint32_t implied = in.finishSyncedMs - racer.startSyncedMs;
    if ((float)implied <= (float)best * in.guessMultiplier) return active[a];
  }
  return active[0];
}

FinishDecision decideFinish(const FinishInput& in) {
  FinishDecision d;
  clearDecision(&d);
  const ExpectedQueue& q = *in.queue;

  // Step 1: a queued racer's own tag is at the finish line right now.
  if (in.mode != MatchMode::NoChip) {
    for (int s = 0; s < q.count() && d.slot < 0; s++) {
      const ExpectedRacer& racer = q.at(s);
      if (!racer.hasBeacon) continue;
      for (int i = 0; i < in.candidateCount; i++) {
        const Candidate& c = in.candidates[i];
        if (c.major == racer.major && c.minor == racer.minor && c.rssi >= in.finishRssiMinDbm) {
          d.slot = s;
          d.usedExpected = true;
          d.candidateIndex = i;
          break;
        }
      }
    }
  }

  // Step 2: queue-order guess (never in STRICT).
  if (d.slot < 0 && in.mode != MatchMode::Strict) {
    int guess = guessFromQueue(in, &d);
    if (guess >= 0) {
      d.slot = guess;
      d.usedQueueGuess = true;
    }
  }

  // Identity to report.
  if (d.candidateIndex >= 0) {
    const Candidate& c = in.candidates[d.candidateIndex];
    d.hasIdentity = true;
    d.major = c.major;
    d.minor = c.minor;
    d.rssi = c.rssi;
    d.margin = marginToRunnerUp(in.candidates, in.candidateCount, d.candidateIndex);
  } else if (d.slot >= 0 && in.mode != MatchMode::NoChip && q.at(d.slot).hasBeacon) {
    d.hasIdentity = true;
    d.major = q.at(d.slot).major;
    d.minor = q.at(d.slot).minor;
  }
  return d;
}

ResultStatus finishStatus(const FinishDecision& decision, MatchMode mode,
                          const ExpectedRacer* matched) {
  if (decision.slot < 0) return ResultStatus::NoStart;
  if (mode == MatchMode::NoChip) return ResultStatus::NoChip;
  if (decision.usedQueueGuess) return ResultStatus::Estimated;
  if (matched != nullptr && splitContradictsLabel(*matched)) return ResultStatus::Uncertain;
  return ResultStatus::Ok;
}

bool consensusIdentity(const ExpectedRacer& racer, const Candidate* candidates, int count,
                       int finishRssiMinDbm, uint16_t* major, uint16_t* minor) {
  if (!splitContradictsLabel(racer)) return false;
  int strongest = strongestIndex(candidates, count);
  if (strongest < 0) return false;
  const Candidate& c = candidates[strongest];
  if (c.rssi < finishRssiMinDbm) return false;
  if (c.major != racer.split.major || c.minor != racer.split.minor) return false;
  *major = c.major;
  *minor = c.minor;
  return true;
}
