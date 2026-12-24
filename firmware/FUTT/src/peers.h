#pragma once
// Other units this one has heard on LoRa: online state, sequence tracking
// for reliable frames, and (on the master) what each client reported in
// its last SyncReply.

#include <stdint.h>

#include "protocol.h"
#include "race_types.h"
#include "seq_tracker.h"

struct PeerInfo {
  uint8_t mac[6];
  SeqState seq;
  uint32_t lastSeenMs;
  bool online;
  bool everSeen;
  // From the last SyncReply (master only)
  bool hasInfo;
  Role role;
  uint8_t fw[3];
  uint16_t configHash;
  uint16_t batteryMv;  // 0 = none reported
};

bool peersInit(int capacity);

// Records contact with a unit; logs (re)connects. Returns null only if the
// table is full.
PeerInfo* peersNoteSeen(const uint8_t* mac, uint32_t nowMs);

// Classifies a reliable frame's sequence number; logs gaps and restarts.
SeqVerdict peersCheckSeq(PeerInfo* peer, uint16_t seq);

void peersNoteInfo(PeerInfo* peer, const SyncReplyBody& reply);

// Marks peers offline after PEERTIMEOUT without contact.
void peersTick(uint32_t nowMs);

int peersCount();
const PeerInfo& peersAt(int index);
int peersOnlineCount();
bool peersMasterOnline();  // client: is the master currently online
