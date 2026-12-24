#include "time_sync.h"

#include <Arduino.h>
#include <string.h>

#include "../hw_config.h"
#include "battery.h"
#include "config_sync.h"
#include "device.h"
#include "logging.h"
#include "settings.h"
#include "settings_table.h"
#include "text_format.h"
#include "unit_setup.h"
#include "version.h"

static const uint32_t kFirstBeaconDelayMs = 3000;  // master: first TimeSync after boot
static const uint32_t kMinBeaconGapMs = 5000;      // master: rate limit for requested syncs
static const uint32_t kRequestIntervalMs = 15000;  // client: SyncRequest while unsynced
static const uint32_t kNoMasterWarningMs = 75000;  // client: warn if no master by then

static int32_t gOffsetMs = 0;
static bool gSynced = false;

// Master
static uint32_t gNextBeaconMs = 0;
static uint32_t gLastBeaconMs = 0;
static bool gBeaconEverSent = false;

// Client
static bool gMasterEverHeard = false;
static uint32_t gLastBeaconRxMs = 0;
static uint32_t gNextRequestMs = 0;
static bool gReplyPending = false;
static uint32_t gReplyDueMs = 0;
static bool gNoMasterWarned = false;

uint32_t timeNow() {
  return (uint32_t)((int32_t)millis() + gOffsetMs);
}

uint32_t timeToSynced(uint32_t localMs) {
  return (uint32_t)((int32_t)localMs + gOffsetMs);
}

bool timeIsSynced() {
  return isMaster() || gSynced;
}

bool timeMasterEverHeard() {
  return gMasterEverHeard;
}

uint32_t timeLastBeaconMs() {
  return gLastBeaconMs;
}

void timeSyncInit(uint32_t nowMs) {
  gOffsetMs = 0;
  gSynced = false;
  gNextBeaconMs = nowMs + kFirstBeaconDelayMs;
  // Clients spread their first request so two units powered on together
  // do not ask at the same instant.
  gNextRequestMs = nowMs + 1000 + (uint32_t)random(0, 1000);
}

static void sendBeacon(uint32_t nowMs) {
  TimeSyncBody body;
  memset(&body, 0, sizeof(body));
  body.configHash = settingsSyncHash();
  body.masterMillis = millis();  // taken as late as possible before transmit
  radioSendNow(FrameType::TimeSync, &body, sizeof(body));
  gLastBeaconMs = nowMs;
  gBeaconEverSent = true;
  gNextBeaconMs = nowMs + cfg.syncIntervalMs;
  logMsg(LogCat::TimeSync, "Time sync sent (master time %lu ms, config %04X)",
         (unsigned long)body.masterMillis, body.configHash);
}

void timeSyncOnRequest(uint32_t nowMs) {
  uint32_t earliest = gBeaconEverSent ? gLastBeaconMs + kMinBeaconGapMs : nowMs;
  if ((int32_t)(earliest - nowMs) < 0) earliest = nowMs;
  if ((int32_t)(gNextBeaconMs - earliest) > 0) gNextBeaconMs = earliest;
}

void timeSyncOnBeacon(const DecodedFrame& frame, const RxMeta& meta) {
  char mac[13];
  macToStr(frame.header.src, mac);
  if (!gDevice.masterKnown) {
    memcpy(gDevice.masterMac, frame.header.src, 6);
    gDevice.masterKnown = true;
    unitSetupLearnMaster(frame.header.src);
    logMsg(LogCat::TimeSync, "Master learned and saved: %s", mac);
  } else if (!macEquals(frame.header.src, gDevice.masterMac)) {
    logMsg(LogCat::TimeSync,
           "WARNING: time sync from %s ignored - this unit's master is another one (change it "
           "in the setup portal)",
           mac);
    return;
  }

  TimeSyncBody body;
  memcpy(&body, frame.body, sizeof(body));
  gMasterEverHeard = true;
  gLastBeaconRxMs = meta.rxLocalMs;
  configSyncNoteMasterHash(body.configHash);

  // The master read its clock just before transmitting; it is one airtime
  // later when the frame has been fully received here.
  uint32_t airtime = radioAirtimeMs(kShortFrameSize);
  int32_t offset = (int32_t)(body.masterMillis + airtime - meta.rxLocalMs);
  int32_t adjustment = offset - gOffsetMs;
  bool first = !gSynced;
  gOffsetMs = offset;
  gSynced = true;
  logMsg(LogCat::TimeSync, "%s from master: offset=%ld ms (adjusted %+ld ms, airtime %lu ms)",
         first ? "First sync" : "New sync", (long)offset, (long)adjustment, (unsigned long)airtime);

  gReplyPending = true;
  gReplyDueMs = meta.rxLocalMs + (gDevice.role == Role::Split ? cfg.splitAckDelayMs : 0);
}

static void sendReply() {
  SyncReplyBody body;
  memset(&body, 0, sizeof(body));
  body.configHash = settingsSyncHash();
  body.role = (uint8_t)gDevice.role;
  body.fwMajor = FW_VERSION_MAJOR;
  body.fwMinor = FW_VERSION_MINOR;
  body.fwPatch = FW_VERSION_PATCH;
  body.batteryMv = batteryMv();
  radioSendNow(FrameType::SyncReply, &body, sizeof(body));
}

void timeSyncTick(uint32_t nowMs) {
  if (isMaster()) {
    if ((int32_t)(nowMs - gNextBeaconMs) >= 0) sendBeacon(nowMs);
    return;
  }

  if (gReplyPending && (int32_t)(nowMs - gReplyDueMs) >= 0) {
    gReplyPending = false;
    sendReply();
  }

  // Ask for a sync while we have none, or when the master has been silent
  // for longer than PEERTIMEOUT (it may have restarted).
  bool lost = gSynced && (uint32_t)(nowMs - gLastBeaconRxMs) > cfg.peerTimeoutMs;
  if ((!gSynced || lost) && (int32_t)(nowMs - gNextRequestMs) >= 0) {
    gNextRequestMs = nowMs + kRequestIntervalMs;
    SyncRequestBody body;
    memset(&body, 0, sizeof(body));
    radioSendNow(FrameType::SyncRequest, &body, sizeof(body));
    logMsg(LogCat::TimeSync, "Sync request sent to master");
  }

  if (!gMasterEverHeard && !gNoMasterWarned && nowMs > kNoMasterWarningMs) {
    gNoMasterWarned = true;
    logMsg(LogCat::TimeSync,
           "WARNING: no master heard yet. Check that it is running and that its ID is %s.",
           hwcfg::kMasterMacStr);
  }
}
