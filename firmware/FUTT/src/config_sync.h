#pragma once
// Keeps the client settings (rows flagged kSettingSync) on START and SPLIT
// equal to the master's. The display only talks to the master, so this is
// how a setting such as CONFMARGIN reaches the stations that use it.
//
// Every TimeSync carries the master's config hash and every SyncReply the
// client's. When they differ - or a synced setting changes on the master -
// the master broadcasts all synced values in ConfigValues frames (three
// per frame). A client applies them only once it has the complete set and
// it hashes to the announced value, so it never runs a half-updated
// configuration. Applied values are saved to flash like any other change.

#include <stdint.h>

#include "peers.h"
#include "protocol.h"

// ----- Master -----
void configSyncOnLocalChange(uint32_t nowMs);
void configSyncOnSyncReply(const PeerInfo* peer, uint16_t clientHash, uint32_t nowMs);
bool configSyncPeerInSync(const PeerInfo& peer);

// ----- Client -----
void configSyncOnValues(const ConfigValuesBody& body, uint32_t nowMs);
void configSyncNoteMasterHash(uint16_t hash);  // from each TimeSync
bool configSyncClientInSync();                 // runs the configuration the master last announced

void configSyncTick(uint32_t nowMs);
