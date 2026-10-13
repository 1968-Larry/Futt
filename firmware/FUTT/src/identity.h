#pragma once
// Who passed? The identification rules for START/SPLIT and for the finish,
// as pure functions so they can be unit tested on a PC.

#include <stdint.h>

#include "race_data.h"
#include "race_types.h"

// ---------- START / SPLIT: which of the nearby tags is the passer ----------

struct LocalIdInput {
  const Candidate* candidates;
  int count;
  MatchMode mode;
  int confidenceMarginDb;  // CONFMARGIN
  int rssiFloorDbm;        // STARTRSSIMIN or SPLITRSSIMIN
};

struct LocalIdResult {
  bool identified;  // false when no tag was nearby or mode is NOCHIP
  int index;        // into candidates, -1 if none
  uint16_t major;
  uint16_t minor;
  int rssi;
  int8_t margin;   // dB to the runner-up, kNoMargin if there is none
  bool uncertain;  // margin below CONFMARGIN or RSSI below the floor
};

// The strongest tag is the passer. It is uncertain when the runner-up is
// within CONFMARGIN dB, or when the tag itself is weaker than the floor
// (which also catches a lone, distant tag with nothing to compare to).
LocalIdResult identifyLocal(const LocalIdInput& in);

// ---------- Finish: which queued racer just finished ----------

// Personal-best lookup used for the plausibility check when guessing.
typedef bool (*BestLookupFn)(void* ctx, uint16_t major, uint16_t minor, uint32_t* bestMs);

struct FinishInput {
  const Candidate* candidates;
  int candidateCount;
  const ExpectedQueue* queue;
  const bool* dnfSuspect;  // per queue index: tag silent for DNFSUSPECT
  MatchMode mode;
  int finishRssiMinDbm;   // FINISHRSSIMIN
  float guessMultiplier;  // GUESSMULT
  uint32_t finishSyncedMs;
  BestLookupFn bestLookup;
  void* bestLookupCtx;
};

struct FinishDecision {
  int slot;             // matched queue index, -1 = nobody (NOSTART)
  bool usedExpected;    // a queued racer's own tag was seen at finish
  bool usedQueueGuess;  // identity guessed from queue order
  bool guessAmbiguous;  // several racers could have been guessed
  bool allLookedDnf;    // every queued tag had gone silent
  int candidateIndex;   // the candidate that confirmed the match, or -1
  bool hasIdentity;
  uint16_t major;
  uint16_t minor;
  int rssi;
  int8_t margin;
};

// Matching rules:
// 1. Unless NOCHIP: walk the queue oldest first and take the first racer
//    whose tag is among the candidates at >= FINISHRSSIMIN.
// 2. Otherwise, unless STRICT: guess from queue order. Racers whose tag has
//    been silent for DNFSUSPECT are skipped (unless that is everyone). If
//    several remain, take the oldest whose implied time is within
//    GUESSMULT x their own personal best, else the oldest.
FinishDecision decideFinish(const FinishInput& in);

// Status of a finish result.
ResultStatus finishStatus(const FinishDecision& decision, MatchMode mode,
                          const ExpectedRacer* matched);

// When a result is flagged (UNCERTAIN or ESTIMATED) and BOTH the split and
// the finish saw the same tag - a different one than START reported - that
// tag is the better identity to show. Returns true and the identity when
// that is the case. The queue position and the status are never changed.
bool consensusIdentity(const ExpectedRacer& racer, const Candidate* candidates, int count,
                       int finishRssiMinDbm, uint16_t* major, uint16_t* minor);
