#include "para_engine.h"

#include <stdio.h>

#include "text_format.h"

ParaEngine::ParaEngine()
    : startActive_(false),
      startMs_(0),
      finishA_(false),
      finishB_(false),
      finishAMs_(0),
      finishBMs_(0),
      hasLastEnd_(false),
      lastEndMs_(0) {}

bool ParaEngine::inCooldown(uint32_t syncedMs, const ParaConfig& cfg) const {
  // Only trusted if the recorded end is not in the future (clock step).
  return hasLastEnd_ && lastEndMs_ <= syncedMs && (syncedMs - lastEndMs_) < cfg.cooldownMs;
}

ParaStart ParaEngine::start(uint32_t syncedMs, const ParaConfig& cfg) {
  if (inCooldown(syncedMs, cfg)) return ParaStart::IgnoredCooldown;
  bool discarded = startActive_ && !(finishA_ && finishB_);
  startActive_ = true;
  startMs_ = syncedMs;
  finishA_ = false;
  finishB_ = false;
  return discarded ? ParaStart::StartedPreviousDiscarded : ParaStart::Started;
}

void ParaEngine::reset(uint32_t nowSyncedMs) {
  hasLastEnd_ = true;
  lastEndMs_ = nowSyncedMs;
  startActive_ = false;
  finishA_ = false;
  finishB_ = false;
}

ParaLane ParaEngine::laneTrigger(uint32_t syncedMs, uint8_t pin, uint32_t nowSyncedMs,
                                 const ParaConfig& cfg, ParaResult* result) {
  if (pin != cfg.laneAPin && pin != cfg.laneBPin) return ParaLane::NotALane;
  if (inCooldown(syncedMs, cfg)) return ParaLane::IgnoredCooldown;

  if (pin == cfg.laneAPin) {
    if (finishA_) return ParaLane::IgnoredRepeat;
    finishA_ = true;
    finishAMs_ = syncedMs;
  } else {
    if (finishB_) return ParaLane::IgnoredRepeat;
    finishB_ = true;
    finishBMs_ = syncedMs;
  }
  if (!(finishA_ && finishB_)) return ParaLane::Recorded;

  // Only the difference between the finishes decides the winner, so the
  // result is valid even without a recorded start (both lanes always
  // leave the same gate at the same moment). On an exact tie A wins with
  // +0.00.
  int32_t diff = (int32_t)(finishAMs_ - finishBMs_);  // > 0: B was faster
  uint32_t gap = (uint32_t)(diff >= 0 ? diff : -diff);
  result->winner = diff <= 0 ? 'A' : 'B';
  result->rawGapMs = gap;
  result->marginMs = gap > cfg.dnfMs ? cfg.dnfMs : gap;
  result->timedOut = false;
  result->hasWinnerTime = startActive_;
  uint32_t winnerFinish = result->winner == 'A' ? finishAMs_ : finishBMs_;
  result->winnerElapsedMs = startActive_ ? winnerFinish - startMs_ : 0;
  reset(nowSyncedMs);
  return ParaLane::Completed;
}

bool ParaEngine::checkTimeout(uint32_t nowSyncedMs, const ParaConfig& cfg, ParaResult* result) {
  if (finishA_ == finishB_) return false;  // need exactly one lane finished
  uint32_t finished = finishA_ ? finishAMs_ : finishBMs_;
  if (finished > nowSyncedMs) return false;  // clock step guard
  if (nowSyncedMs - finished < cfg.dnfMs) return false;

  // The other lane can no longer change the outcome; its gap is the cap.
  result->winner = finishA_ ? 'A' : 'B';
  result->rawGapMs = 0;
  result->marginMs = cfg.dnfMs;
  result->timedOut = true;
  result->hasWinnerTime = startActive_;
  result->winnerElapsedMs = startActive_ ? finished - startMs_ : 0;
  reset(nowSyncedMs);
  return true;
}

void formatParaResult(const ParaResult& result, char* out, size_t outLen) {
  char loser = result.winner == 'A' ? 'B' : 'A';
  char timeText[16];
  if (result.hasWinnerTime) {
    formatRaceTime(result.winnerElapsedMs, timeText, sizeof(timeText));
  } else {
    snprintf(timeText, sizeof(timeText), "WIN");
  }
  char marginText[16];
  formatMargin(result.marginMs, marginText, sizeof(marginText));
  snprintf(out, outLen, "%c %s %c +%s", result.winner, timeText, loser, marginText);
}
