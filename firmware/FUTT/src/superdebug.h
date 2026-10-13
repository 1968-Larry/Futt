#pragma once
// SUPERDEBUG: every unit keeps its most recent log lines in a RAM ring
// buffer, stamped with synced time, so the logs of all units can be lined
// up afterwards. Normal logging is unaffected.
//
// Level (hidden setting SUPERDEBUG, synced to the clients):
//   0 = off, 1 = event lines only (default), 2 = every line.
//
// SUPERDEBUGFETCH on the display link makes the master print its own
// buffer, then ask each online client in turn for its buffer and print
// that as it completes. Buffers are cleared once they have been sent.

#include <stdint.h>

#include "logging.h"
#include "protocol.h"

void superDebugCapture(LogCat cat, const char* line);

// ----- Master -----
void superDebugStartFetch();
// A LogChunk frame from a client. isNew is false for a retransmission.
void superDebugOnChunk(const uint8_t* src, const LogChunkBody& body, bool isNew);

// ----- Client -----
void superDebugOnDumpRequest();

// Drives both sides. Call every loop.
void superDebugTick(uint32_t nowMs);

bool superDebugFetchActive();
