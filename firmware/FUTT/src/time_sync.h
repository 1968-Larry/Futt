#pragma once
// Shared race clock. The master's millis() is the reference ("synced
// time"); clients learn their offset to it from TimeSync frames.
//
// Master: sends TimeSync shortly after boot, every SYNCINTERVAL, and soon
// after a client asks with SyncRequest. Each frame also carries the hash
// of the client settings the master wants (see config_sync).
//
// Client: offset = master time in the frame + the frame's airtime - local
// time at the radio interrupt. It answers every TimeSync with a SyncReply
// (role, firmware, config hash) so the master knows it is alive - START at
// once, SPLIT SPLITACKDELAY later so the two replies never collide. Until
// the first TimeSync arrives it asks for one now and then. A client that
// is not synced does not send crossings.

#include <stdint.h>

#include "protocol.h"
#include "radio_link.h"

void timeSyncInit(uint32_t nowMs);
void timeSyncTick(uint32_t nowMs);

uint32_t timeNow();                       // synced time now
uint32_t timeToSynced(uint32_t localMs);  // a local millis() value in synced time
bool timeIsSynced();                      // always true on the master

// ----- Master -----
void timeSyncOnRequest(uint32_t nowMs);
uint32_t timeLastBeaconMs();  // local millis() of the last TimeSync sent

// ----- Client -----
void timeSyncOnBeacon(const DecodedFrame& frame, const RxMeta& meta);
bool timeMasterEverHeard();
