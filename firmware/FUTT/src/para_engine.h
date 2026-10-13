#pragma once
// Paraslalom timing (TIMINGMODE=PARASLALOM, master only). Two racers start
// together and finish on two lanes (PARALANEA / PARALANEB). The result is
// the winner, the winner's time and the gap to the loser, with the gap
// capped at PARADNFMS. Nothing is stored; the result goes straight to the
// display.
//
// Pure logic: all times are in the master's synced clock and passed in.

#include <stddef.h>
#include <stdint.h>

struct ParaConfig {
  uint32_t dnfMs;       // PARADNFMS: gap cap, and how long to wait for the second lane
  uint32_t cooldownMs;  // PARACOOLDOWN: everything is ignored this long after a heat ends
  uint8_t laneAPin;     // PARALANEA
  uint8_t laneBPin;     // PARALANEB
};

struct ParaResult {
  char winner;         // 'A' or 'B'
  bool hasWinnerTime;  // false when no start was recorded (shown as "WIN")
  uint32_t winnerElapsedMs;
  uint32_t marginMs;  // shown gap, capped at dnfMs
  uint32_t rawGapMs;  // actual gap between the finishes (0 on timeout)
  bool timedOut;      // the other lane never finished
};

enum class ParaStart : uint8_t {
  Started,
  StartedPreviousDiscarded,  // a heat was still running and has been dropped
  IgnoredCooldown,
};

enum class ParaLane : uint8_t {
  Recorded,   // first lane finished, waiting for the other
  Completed,  // both lanes finished, *result filled in
  IgnoredCooldown,
  IgnoredRepeat,  // this lane already finished in this heat (bounce)
  NotALane,
};

class ParaEngine {
 public:
  ParaEngine();

  ParaStart start(uint32_t syncedMs, const ParaConfig& cfg);

  // A photocell trigger. nowSyncedMs is the current time and starts the
  // cooldown when the heat completes.
  ParaLane laneTrigger(uint32_t syncedMs, uint8_t pin, uint32_t nowSyncedMs, const ParaConfig& cfg,
                       ParaResult* result);

  // Call regularly. When exactly one lane has finished and PARADNFMS has
  // passed since, the heat is decided: returns true with *result filled.
  bool checkTimeout(uint32_t nowSyncedMs, const ParaConfig& cfg, ParaResult* result);

  // Ends any heat in progress and starts the cooldown.
  void reset(uint32_t nowSyncedMs);

  bool heatActive() const { return startActive_; }
  bool laneFinished(char lane) const { return lane == 'A' ? finishA_ : finishB_; }

 private:
  bool inCooldown(uint32_t syncedMs, const ParaConfig& cfg) const;

  bool startActive_;
  uint32_t startMs_;
  bool finishA_;
  bool finishB_;
  uint32_t finishAMs_;
  uint32_t finishBMs_;
  bool hasLastEnd_;
  uint32_t lastEndMs_;
};

// "A 14.00 B +0.34", or "A WIN B +0.50" when no start was recorded.
void formatParaResult(const ParaResult& result, char* out, size_t outLen);
