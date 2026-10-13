#pragma once
// Per-sender sequence number tracking for reliable frames.

#include <stdint.h>

enum class SeqVerdict : uint8_t {
  First,      // nothing known about this sender yet - new
  InOrder,    // exactly the next number - new
  Gap,        // ahead of the next number, frames were lost - new
  Repeat,     // same as the last one - a retransmission, do not process again
  Restarted,  // behind the last one - the sender rebooted - new
};

struct SeqState {
  uint16_t last;
  bool valid;
};

// Classifies seq against state and updates state for new frames. A
// retransmission can only ever repeat the newest frame (the sender waits
// for each ACK before sending the next), so only an exact repeat is a
// duplicate; anything behind it means the sender restarted its counter.
// *missing receives the number of lost frames for Gap, otherwise 0.
SeqVerdict seqClassify(SeqState* state, uint16_t seq, uint16_t* missing);

inline bool seqIsNew(SeqVerdict v) {
  return v != SeqVerdict::Repeat;
}

// Next value of a sender's counter, skipping 0 (0 means "untracked").
inline uint16_t seqNext(uint16_t current) {
  uint16_t next = (uint16_t)(current + 1);
  return next == 0 ? 1 : next;
}
