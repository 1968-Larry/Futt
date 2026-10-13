#include "config_sync.h"

#include <string.h>

#include "device.h"
#include "logging.h"
#include "radio_link.h"
#include "settings.h"
#include "settings_table.h"
#include "text_format.h"
#include "time_sync.h"

static const uint32_t kChangeDebounceMs = 2000;   // collect several SETs into one broadcast
static const uint32_t kResendLimitMs = 10000;     // min time between mismatch-driven broadcasts
static const uint32_t kQuietAfterBeaconMs = 400;  // let START and SPLIT answer a TimeSync first
static const uint32_t kFrameGapMs = 250;          // leave room for client frames in between
static const uint32_t kIncompleteTimeoutMs = 3000;

static const int kMaxSettings = kMaxSettingCount;

// ---------- Master ----------

static bool gBroadcastPending = false;
static uint32_t gBroadcastDueMs = 0;
static bool gBroadcasting = false;
static bool gEverBroadcast = false;
static uint32_t gLastBroadcastEndMs = 0;
static uint16_t gSnapshotHash = 0;
static uint8_t gSnapshotIds[kMaxSettings];
static uint32_t gSnapshotRaw[kMaxSettings];
static int gSnapshotCount = 0;
static int gSnapshotSent = 0;

void configSyncOnLocalChange(uint32_t nowMs) {
  gBroadcastPending = true;
  gBroadcastDueMs = nowMs + kChangeDebounceMs;
}

void configSyncOnSyncReply(const PeerInfo* peer, uint16_t clientHash, uint32_t nowMs) {
  uint16_t mine = settingsSyncHash();
  if (clientHash == mine) return;
  if (peer != nullptr) {
    char mac[13];
    macToStr(peer->mac, mac);
    logMsg(LogCat::Config, "Node %s runs other client settings (%04X, master has %04X)", mac,
           clientHash, mine);
  }
  if (gBroadcastPending || gBroadcasting) return;
  uint32_t due = nowMs;
  if (gEverBroadcast && (uint32_t)(nowMs - gLastBroadcastEndMs) < kResendLimitMs) {
    due = gLastBroadcastEndMs + kResendLimitMs;
  }
  gBroadcastPending = true;
  gBroadcastDueMs = due;
}

bool configSyncPeerInSync(const PeerInfo& peer) {
  return peer.hasInfo && peer.configHash == settingsSyncHash();
}

static void takeSnapshot() {
  gSnapshotCount = 0;
  for (int i = 0; i < settingCount() && gSnapshotCount < kMaxSettings; i++) {
    const SettingDef& def = settingAt(i);
    if (!(def.flags & kSettingSync)) continue;
    gSnapshotIds[gSnapshotCount] = def.wireId;
    gSnapshotRaw[gSnapshotCount] = settingGetRaw(def);
    gSnapshotCount++;
  }
  gSnapshotHash = settingsSyncHash();
  gSnapshotSent = 0;
}

static void sendNextFrame() {
  ConfigValuesBody body;
  memset(&body, 0, sizeof(body));
  body.configHash = gSnapshotHash;
  body.total = (uint8_t)gSnapshotCount;
  while (body.count < kConfigEntriesPerFrame && gSnapshotSent < gSnapshotCount) {
    body.entries[body.count].wireId = gSnapshotIds[gSnapshotSent];
    body.entries[body.count].value = gSnapshotRaw[gSnapshotSent];
    body.count++;
    gSnapshotSent++;
  }
  radioSendNow(FrameType::ConfigValues, &body, sizeof(body));
}

static void masterTick(uint32_t nowMs) {
  if (!gBroadcasting) {
    if (!gBroadcastPending || (int32_t)(nowMs - gBroadcastDueMs) < 0) return;
    if ((uint32_t)(nowMs - timeLastBeaconMs()) < kQuietAfterBeaconMs) return;
    if ((uint32_t)(nowMs - radioLastTxMs()) < kFrameGapMs) return;
    gBroadcastPending = false;
    gBroadcasting = true;
    takeSnapshot();
    logMsg(LogCat::Config, "Sending %d client settings (config %04X)", gSnapshotCount,
           gSnapshotHash);
  }
  if ((uint32_t)(nowMs - radioLastTxMs()) < kFrameGapMs) return;
  sendNextFrame();
  if (gSnapshotSent >= gSnapshotCount) {
    gBroadcasting = false;
    gEverBroadcast = true;
    gLastBroadcastEndMs = nowMs;
  }
}

// ---------- Client ----------

static bool gStaging = false;
static uint16_t gStageHash = 0;
static uint8_t gStageTotal = 0;
static uint32_t gStageRaw[kMaxSettings];
static bool gStageHave[kMaxSettings];
static int gStageCount = 0;
static uint32_t gStageLastMs = 0;
static bool gTotalWarned = false;
static bool gMasterHashKnown = false;
static uint16_t gMasterHash = 0;

static void resetStage(uint16_t hash, uint8_t total, uint32_t nowMs) {
  gStaging = true;
  gStageHash = hash;
  gStageTotal = total;
  gStageCount = 0;
  gStageLastMs = nowMs;
  for (int i = 0; i < kMaxSettings; i++) gStageHave[i] = false;
}

static int tableIndexOf(const SettingDef* def) {
  for (int i = 0; i < settingCount(); i++) {
    if (&settingAt(i) == def) return i;
  }
  return -1;
}

static void applyStage() {
  gStaging = false;
  const int n = settingCount();

  // The complete candidate configuration must hash to what the master
  // announced, and every value must be valid, before anything is applied.
  uint32_t candidate[kMaxSettings];
  for (int i = 0; i < n; i++) {
    candidate[i] = gStageHave[i] ? gStageRaw[i] : settingGetRaw(settingAt(i));
  }
  if (settingsSyncHashOf(candidate) != gStageHash) {
    logMsg(LogCat::Config, "WARNING: received settings do not match config %04X - ignored",
           gStageHash);
    return;
  }
  char err[64];
  for (int i = 0; i < n; i++) {
    if (!gStageHave[i]) continue;
    if (!settingValidateRaw(settingAt(i), gStageRaw[i], err, sizeof(err))) {
      logMsg(LogCat::Config, "WARNING: received %s rejected (%s) - settings not applied",
             settingAt(i).name, err);
      return;
    }
  }

  int changed = 0;
  for (int i = 0; i < n; i++) {
    if (!gStageHave[i]) continue;
    bool didChange = false;
    if (!settingApply(settingAt(i), gStageRaw[i], &didChange, err, sizeof(err))) {
      logMsg(LogCat::Config, "WARNING: could not apply %s: %s", settingAt(i).name, err);
      continue;
    }
    if (didChange) {
      char value[24];
      settingFormatCurrent(settingAt(i), value, sizeof(value));
      logMsg(LogCat::Config, "%s = %s (from master)", settingAt(i).name, value);
      changed++;
    }
  }
  logMsg(LogCat::Config, "Client settings updated from master: %d changed (config %04X)", changed,
         settingsSyncHash());
  configSyncNoteMasterHash(gStageHash);
}

void configSyncOnValues(const ConfigValuesBody& body, uint32_t nowMs) {
  if (body.configHash == settingsSyncHash()) {
    gStaging = false;  // already running exactly this
    return;
  }
  if (body.total != settingsSyncedCount()) {
    if (!gTotalWarned) {
      gTotalWarned = true;
      logMsg(LogCat::Config,
             "WARNING: master sends %u client settings, this firmware has %d - update firmware",
             body.total, settingsSyncedCount());
    }
    return;
  }
  if (!gStaging || body.configHash != gStageHash) resetStage(body.configHash, body.total, nowMs);
  gStageLastMs = nowMs;

  int entries = body.count > kConfigEntriesPerFrame ? kConfigEntriesPerFrame : body.count;
  for (int e = 0; e < entries; e++) {
    const SettingDef* def = settingFindWire(body.entries[e].wireId);
    if (def == nullptr || !(def->flags & kSettingSync)) continue;
    int index = tableIndexOf(def);
    if (index < 0 || index >= kMaxSettings) continue;
    if (!gStageHave[index]) gStageCount++;
    gStageHave[index] = true;
    gStageRaw[index] = body.entries[e].value;
  }
  if (gStageCount >= gStageTotal) applyStage();
}

void configSyncNoteMasterHash(uint16_t hash) {
  gMasterHashKnown = true;
  gMasterHash = hash;
}

bool configSyncClientInSync() {
  return gMasterHashKnown && gMasterHash == settingsSyncHash();
}

static void clientTick(uint32_t nowMs) {
  if (!gStaging || (uint32_t)(nowMs - gStageLastMs) < kIncompleteTimeoutMs) return;
  // Part of the broadcast was lost. Asking for a time sync makes us
  // report our hash again, which makes the master resend.
  gStaging = false;
  logMsg(LogCat::Config, "Settings from master incomplete (%d of %u) - asking again", gStageCount,
         gStageTotal);
  SyncRequestBody req;
  memset(&req, 0, sizeof(req));
  radioSendNow(FrameType::SyncRequest, &req, sizeof(req));
}

void configSyncTick(uint32_t nowMs) {
  if (isMaster()) {
    masterTick(nowMs);
  } else {
    clientTick(nowMs);
  }
}
