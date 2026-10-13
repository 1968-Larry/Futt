#pragma once
// Pairs split times with finish results for the result log.
//
// The master sends a split line twice: once live when the racer passes the
// split (only if SPLITLIVE=1), and once more right before that racer's
// finish line ("recap"). The recap carries the same tag as the finish line
// and arrives within milliseconds of it, with at most the +/- comparison
// line in between.
//
// So a split line is held back briefly: if the finish line with the same
// tag follows within kRecapWindowMs it is attached to that finish (one row
// with both times); otherwise it was a live split and is logged on its own.
// This works whatever SPLITLIVE is set to, and also when the master shows
// a different (consensus) number at the finish than at the split.

#include <Arduino.h>

#include "evt_parse.h"

class SplitPairer {
 public:
  static const uint32_t kRecapWindowMs = 1000;

  SplitPairer() : pending_(false), atMs_(0) {}

  // A split line. If an earlier split was still held it is returned in
  // *flushed (log it as a live split) and the function returns true.
  bool onSplit(const EvtInfo& split, uint32_t nowMs, EvtInfo* flushed);

  // A finish line. Returns true with *split filled if the held split is its
  // recap. A held split that does not belong to it is returned in *flushed
  // (*didFlush = true).
  bool onFinish(const EvtInfo& finish, uint32_t nowMs, EvtInfo* split, EvtInfo* flushed,
                bool* didFlush);

  // Call regularly. Returns true with the held split once it has waited
  // longer than kRecapWindowMs (it was a live split).
  bool tick(uint32_t nowMs, EvtInfo* flushed);

 private:
  bool pending_;
  EvtInfo split_;
  uint32_t atMs_;
};
