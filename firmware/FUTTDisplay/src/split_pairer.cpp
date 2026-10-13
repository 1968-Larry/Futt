#include "split_pairer.h"

bool SplitPairer::onSplit(const EvtInfo& split, uint32_t nowMs, EvtInfo* flushed) {
  bool hadPending = pending_;
  if (hadPending) *flushed = split_;
  pending_ = true;
  split_ = split;
  atMs_ = nowMs;
  return hadPending;
}

bool SplitPairer::onFinish(const EvtInfo& finish, uint32_t nowMs, EvtInfo* split, EvtInfo* flushed,
                           bool* didFlush) {
  *didFlush = false;
  if (!pending_) return false;
  pending_ = false;
  bool recent = (uint32_t)(nowMs - atMs_) <= kRecapWindowMs;
  if (recent && split_.tag == finish.tag && split_.flagged == finish.flagged) {
    *split = split_;
    return true;
  }
  *flushed = split_;
  *didFlush = true;
  return false;
}

bool SplitPairer::tick(uint32_t nowMs, EvtInfo* flushed) {
  if (!pending_ || (uint32_t)(nowMs - atMs_) <= kRecapWindowMs) return false;
  pending_ = false;
  *flushed = split_;
  return true;
}
