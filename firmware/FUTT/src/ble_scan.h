#pragma once
// Continuous BLE scan for the racers' iBeacon tags.
//
// The scan callback runs on the BLE task. It only updates the tag table
// (under a spinlock) and records "seen"/"seen again" events; everything
// that logs happens in bleTick() on the main loop.
//
// RSSI is smoothed with an exponential moving average (RSSIALPHA) because
// raw BLE RSSI jumps 5-10 dB even from a tag lying still.

#include <stdint.h>

#include "race_types.h"

// Largest MAXBEACONS value, so callers can size candidate buffers.
static const int kMaxBeaconCapacity = 100;

bool bleInit(int capacity);
void bleStop();  // before WiFi is used (OTA): they share the 2.4 GHz radio

// Tags heard within windowMs, in table order. Returns how many were written.
int bleCandidates(uint32_t nowMs, uint32_t windowMs, Candidate* out, int outCap);

// True if the tag is known and has not been heard for longer than silentMs.
// An unknown tag is never reported as silent.
bool bleTagSilentFor(uint16_t major, uint16_t minor, uint32_t nowMs, uint32_t silentMs);

// Logs seen/gone events and marks tags gone after BEACONTIMEOUT.
void bleTick(uint32_t nowMs);
