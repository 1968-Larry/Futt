#pragma once
// LoRa link: frame transmit/receive, ACKs and the reliable send queue.
//
// Reliable frames (Crossing, LogChunk) go through a small stop-and-wait
// queue: one frame is in flight at a time and is retransmitted after
// ACKTIMEOUT + a random 0..ACKJITTER until it is acknowledged or MAXRETRIES
// retransmissions have failed. Crossings jump ahead of queued log chunks
// but never interrupt a frame already in flight. The sequence number is
// assigned when a frame is first transmitted, so receivers always see
// increasing numbers.
//
// Everything else is fire-and-forget and transmitted immediately.
// transmit() blocks for the frame's airtime (~92 ms short, ~121 ms long).

#include <stddef.h>
#include <stdint.h>

#include "protocol.h"

enum class TxPriority : uint8_t {
  High,  // crossings
  Low,   // SUPERDEBUG log chunks
};

// Called once a reliable frame has been acknowledged (delivered = true) or
// given up on (false).
typedef void (*TxDoneFn)(bool delivered);

struct RxMeta {
  uint32_t rxLocalMs;  // local millis() at the radio interrupt
  float rssi;
  float snr;
};

// Receives every valid frame from another unit, Acks included (they have
// already been matched against the reliable queue).
typedef void (*FrameHandler)(const DecodedFrame& frame, const RxMeta& meta);

// Call after hwInitRadio().
void radioLinkInit(FrameHandler handler);

bool radioSendNow(FrameType type, const void* body, size_t bodyLen);
bool radioSendAck(const uint8_t* target, uint16_t ackedSeq);
bool radioSendReliable(FrameType type, const void* body, size_t bodyLen, TxPriority priority,
                       TxDoneFn done);

// Receives pending frames and drives retransmissions. Call every loop.
void radioLinkTick(uint32_t nowMs);

bool radioReliableBusy();        // a reliable frame is in flight
uint8_t radioReliableAttempt();  // retransmissions of the frame in flight so far
uint32_t radioLastTxMs();        // local millis() when the last transmit ended

// Airtime of a frame of this length, from the radio's own calculation.
uint32_t radioAirtimeMs(size_t frameLen);
