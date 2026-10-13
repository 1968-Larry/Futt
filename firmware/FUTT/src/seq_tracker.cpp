#include "seq_tracker.h"

SeqVerdict seqClassify(SeqState* state, uint16_t seq, uint16_t* missing) {
  *missing = 0;
  if (!state->valid) {
    state->valid = true;
    state->last = seq;
    return SeqVerdict::First;
  }
  // Distance forward from the last value, modulo 2^16, ignoring 0 which is
  // never used as a sequence number.
  uint16_t delta = (uint16_t)(seq - state->last);
  if (delta == 0) return SeqVerdict::Repeat;

  SeqVerdict verdict;
  if (delta <= 0x8000) {
    uint16_t lost = (uint16_t)(delta - 1);
    // The counter skips 0, so crossing the wrap point is one step shorter.
    if (seq < state->last && lost > 0) lost--;
    *missing = lost;
    verdict = (lost == 0) ? SeqVerdict::InOrder : SeqVerdict::Gap;
  } else {
    verdict = SeqVerdict::Restarted;
  }
  state->last = seq;
  return verdict;
}
