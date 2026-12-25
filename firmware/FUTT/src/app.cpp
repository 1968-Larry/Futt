#include "app.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../hw_config.h"
#include "battery.h"
#include "ble_scan.h"
#include "board.h"
#include "config_sync.h"
#include "device.h"
#include "display_link.h"
#include "finish_station.h"
#include "io.h"
#include "logging.h"
#include "menu_buttons.h"
#include "oled.h"
#include "peers.h"
#include "persist.h"
#include "protocol.h"
#include "radio_link.h"
#include "rtc.h"
#include "settings.h"
#include "settings_table.h"
#include "special_modes.h"
#include "start_station.h"
#include "superdebug.h"
#include "text_format.h"
#include "time_sync.h"
#include "unit_setup.h"
#include "version.h"

DeviceInfo gDevice;

static bool gRestartRequested = false;
static uint32_t gLastHeapLogMs = 0;

void appRequestRestartAfterAck() {
  gRestartRequested = true;
}

bool appTakeRestartRequest() {
  bool requested = gRestartRequested;
  gRestartRequested = false;
  return requested;
}

static void onSettingChanged(const SettingDef& def) {
  uint32_t now = millis();
  if (!(def.flags & kSettingNoPersist)) persistMarkDirty(now);
  if (isMaster() && (def.flags & kSettingSync)) configSyncOnLocalChange(now);
  if (def.type == SettingType::InputUseT) ioApplyInputs();
}

// ---------- Received frames ----------

static void logRx(const DecodedFrame& frame, const RxMeta& meta, const char* what) {
  char mac[13];
  macToStr(frame.header.src, mac);
  logMsg(LogCat::Radio, "RX %s from %s rssi=%.1f dBm snr=%.1f dB", what, mac, (double)meta.rssi,
         (double)meta.snr);
}

static void onCrossingFrame(const DecodedFrame& frame, PeerInfo* peer) {
  CrossingBody body;
  memcpy(&body, frame.body, sizeof(body));
  bool isNew = seqIsNew(peersCheckSeq(peer, frame.header.seq));

  char mac[13];
  macToStr(frame.header.src, mac);
  Role from = body.role == (uint8_t)Role::Split ? Role::Split : Role::Start;
  char tag[24];
  if (body.flags & kCrossHasBeacon) {
    formatTagId(body.major, body.minor, tag, sizeof(tag));
  } else {
    snprintf(tag, sizeof(tag), "no tag");
  }
  char margin[8];
  if (body.margin == kNoMargin) {
    snprintf(margin, sizeof(margin), "-");
  } else {
    snprintf(margin, sizeof(margin), "%d", body.margin);
  }
  logMsg(LogCat::Crossing,
         "Received from %s (%s) GPIO%u: synced time %lu, %s rssi=%d margin=%s candidates=%u%s "
         "seq=%u",
         mac, roleName(from), body.lane, (unsigned long)body.syncedTime, tag, body.rssi, margin,
         body.candidates, (body.flags & kCrossUncertain) ? " UNCERTAIN" : "", frame.header.seq);

  if (!isNew) {
    logMsg(LogCat::Crossing, "Retransmission of an already handled crossing - ACK only");
  } else if (from == Role::Start && cfg.startIn != 0 && cfg.timingMode != TimingMode::Speed) {
    logMsg(LogCat::Crossing, "START over LoRa ignored - the start is local (STARTIN=GPIO%lu)",
           (unsigned long)cfg.startIn);
  } else if (cfg.timingMode == TimingMode::Paraslalom) {
    if (from == Role::Start) {
      specialOnStart(body.syncedTime, "START over LoRa");
    } else {
      logMsg(LogCat::Crossing, "Split ignored in PARASLALOM mode");
    }
  } else if (cfg.timingMode == TimingMode::Standard) {
    if (from == Role::Split) {
      finishOnSplitCrossing(body);
    } else {
      finishOnStartCrossing(body);
    }
  } else {
    logMsg(LogCat::Crossing, "Ignored in %s mode", timingModeName(cfg.timingMode));
  }
  // Always acknowledge, also a repeat, or the sender keeps retrying.
  radioSendAck(frame.header.src, frame.header.seq);
  logMsg(LogCat::Ack, "ACK sent to %s for seq=%u", mac, frame.header.seq);

  char line[32];
  if (body.flags & kCrossHasBeacon) {
    snprintf(line, sizeof(line), "%s #%u%s", roleName(from), body.minor,
             (body.flags & kCrossUncertain) ? " ?" : "");
  } else {
    snprintf(line, sizeof(line), "%s no tag", roleName(from));
  }
  oledSetLastEvent(line);
}

static void onFrame(const DecodedFrame& frame, const RxMeta& meta) {
  uint32_t now = millis();
  PeerInfo* peer = peersNoteSeen(frame.header.src, now);
  FrameType type = (FrameType)frame.header.type;

  if (isMaster()) {
    switch (type) {
      case FrameType::Crossing:
        logRx(frame, meta, "Crossing");
        onCrossingFrame(frame, peer);
        break;
      case FrameType::SyncReply: {
        SyncReplyBody body;
        memcpy(&body, frame.body, sizeof(body));
        logRx(frame, meta, "SyncReply");
        peersNoteInfo(peer, body);
        configSyncOnSyncReply(peer, body.configHash, now);
        break;
      }
      case FrameType::SyncRequest:
        logRx(frame, meta, "SyncRequest");
        timeSyncOnRequest(now);
        break;
      case FrameType::TimeSync: {
        // Only masters send time syncs: two are running.
        char mac[13];
        macToStr(frame.header.src, mac);
        logMsg(LogCat::TimeSync,
               "WARNING: another master (%s) is sending time syncs - only one may run", mac);
        char line[32];
        snprintf(line, sizeof(line), "2nd MASTER %s", mac + 6);
        oledSetLastEvent(line);
        break;
      }
      case FrameType::LogChunk: {
        LogChunkBody body;
        memcpy(&body, frame.body, sizeof(body));
        bool isNew = seqIsNew(peersCheckSeq(peer, frame.header.seq));
        superDebugOnChunk(frame.header.src, body, isNew);
        radioSendAck(frame.header.src, frame.header.seq);
        break;
      }
      default:
        break;  // Acks were handled by the link; the rest is client traffic
    }
    return;
  }

  // Client. Settings and dump requests count only from this unit's own
  // master (time syncs are checked in time_sync).
  bool fromOwnMaster = gDevice.masterKnown && macEquals(frame.header.src, gDevice.masterMac);
  if ((type == FrameType::ConfigValues || type == FrameType::DumpRequest) && !fromOwnMaster) {
    return;
  }
  switch (type) {
    case FrameType::TimeSync:
      logRx(frame, meta, "TimeSync");
      timeSyncOnBeacon(frame, meta);
      break;
    case FrameType::ConfigValues: {
      ConfigValuesBody body;
      memcpy(&body, frame.body, sizeof(body));
      configSyncOnValues(body, now);
      break;
    }
    case FrameType::DumpRequest: {
      DumpRequestBody body;
      memcpy(&body, frame.body, sizeof(body));
      if (macEquals(body.target, gDevice.mac)) superDebugOnDumpRequest();
      break;
    }
    default:
      break;  // other clients' frames and Acks for them
  }
}

// ---------- Triggers ----------

// STARTIN: a start gate or photocell wired to the master itself (e.g. the
// club's wireless ALGE receiver). No tag is read at the start, so the
// finish matches by queue order (see finish_station.cpp).
static void onLocalStart(uint32_t syncedMs, uint8_t pin) {
  static bool everStarted = false;
  static uint32_t lastMs = 0;
  if (everStarted && syncedMs - lastMs < cfg.startBounceMs) {
    logMsg(LogCat::Crossing, "DISCARDED: local start GPIO%u again within %lu ms (bounce)", pin,
           (unsigned long)cfg.startBounceMs);
    return;
  }
  everStarted = true;
  lastMs = syncedMs;
  logMsg(LogCat::Crossing, "Local START trigger on GPIO%u at synced time %lu ms", pin,
         (unsigned long)syncedMs);
  char line[32];
  snprintf(line, sizeof(line), "Start GPIO%u", pin);
  oledSetLastEvent(line);

  if (cfg.timingMode == TimingMode::Paraslalom) {
    specialOnStart(syncedMs, "local start");
  } else if (cfg.timingMode == TimingMode::Standard) {
    CrossingBody body;
    memset(&body, 0, sizeof(body));
    body.syncedTime = syncedMs;
    body.lane = pin;
    body.margin = kNoMargin;
    body.role = (uint8_t)Role::Start;
    finishOnStartCrossing(body);
  } else {
    logMsg(LogCat::Crossing, "Local start ignored in %s mode", timingModeName(cfg.timingMode));
  }
}

static void onTrigger(const TriggerEvent& ev) {
  if (!isMaster()) {
    // On START/SPLIT a button (PRG or an IN<gpio>=BUTTON input) is a test
    // photocell.
    startStationOnTrigger(ev.localMs, ev.pin);
    return;
  }
  uint32_t syncedMs = timeToSynced(ev.localMs);
  if (cfg.startIn != 0 && ev.pin == cfg.startIn) {
    onLocalStart(syncedMs, ev.pin);
    return;
  }
  if (ev.isButton) {
    // Menu closed, standard timing: MINUS is a manual start, PLUS a manual
    // finish, and PRG strikes the racer closest to the finish (DNF). In
    // paraslalom PRG and MINUS start a heat.
    MenuButton button = menuButtonRole(ev.pin);
    if (cfg.timingMode == TimingMode::Paraslalom && button != MenuButton::Plus) {
      specialOnStart(syncedMs, ev.pin == hwcfg::kButtonPin ? "master PRG button" : "master button");
    } else if (cfg.timingMode == TimingMode::Standard && button == MenuButton::Minus) {
      logMsg(LogCat::Crossing, "Manual start (MINUS button, GPIO%u)", ev.pin);
      onLocalStart(syncedMs, ev.pin);
    } else if (cfg.timingMode == TimingMode::Standard && button == MenuButton::Plus) {
      logMsg(LogCat::Crossing, "Manual finish (PLUS button, GPIO%u)", ev.pin);
      oledSetLastEvent("Finish button");
      finishOnTrigger(syncedMs, ev.pin);
    } else if (cfg.timingMode == TimingMode::Standard && ev.pin == hwcfg::kButtonPin) {
      if (menuJustClosed(millis())) {
        logMsg(LogCat::Queue, "PRG button ignored - the menu closed just now");
      } else {
        finishStrikeFirst();
      }
    } else {
      logMsg(LogCat::System, "Button GPIO%u on the master at %lu ms (not used in %s mode)", ev.pin,
             (unsigned long)syncedMs, timingModeName(cfg.timingMode));
      char line[32];
      snprintf(line, sizeof(line), "Master %lums", (unsigned long)syncedMs);
      oledSetLastEvent(line);
    }
    return;
  }
  if (cfg.timingMode == TimingMode::Standard) {
    finishOnTrigger(syncedMs, ev.pin);
  } else {
    specialOnPhotocell(syncedMs, ev.pin);
  }
}

// ---------- Setup and loop ----------

static void haltWithError(const char* text) {
  Serial.println(text);
  oled.clear();
  oled.drawString(0, 0, text);
  oled.display();
  while (true) delay(1000);
}

// Master: a button press that the menu passed on as a trigger.
static void onMasterButton(uint8_t pin, uint32_t pressLocalMs) {
  TriggerEvent ev;
  ev.localMs = pressLocalMs;
  ev.pin = pin;
  ev.isButton = true;
  onTrigger(ev);
}

void appSetup() {
  hwInitBoard();

  hwReadMac(gDevice.mac);
  macToStr(gDevice.mac, gDevice.id);
  unitSetupLoad();
  frameSetPassword(unitSetupSystemPassword());
  unitSetupBootWindow();  // may run the setup portal and restart

  uint8_t defaultMaster[6];
  macFromStr(hwcfg::kMasterMacStr, defaultMaster);
  RoleChoice choice = unitSetupRoleChoice();
  gDevice.role = ioDetectRole(choice, macEquals(gDevice.mac, defaultMaster));
  if (gDevice.role == Role::Finish) {
    memcpy(gDevice.masterMac, gDevice.mac, 6);
    gDevice.masterKnown = true;
  } else {
    gDevice.masterKnown = unitSetupMasterId(gDevice.masterMac);
  }

  // The boot banner always goes to USB so every unit can be identified.
  Serial.println("========================================");
  Serial.printf("FUTT - Free Universal Training Timer %s\n", FW_VERSION_STRING);
  Serial.printf("My ID: %s\n", gDevice.id);
  Serial.printf("ROLE: %s (setup: %s)\n", roleName(gDevice.role), roleChoiceName(choice));
  Serial.printf("SYSTEM KEY: %04X%s\n", frameKeyFingerprint(),
                unitSetupHasOwnPassword() ? "" : " (default password - set one in setup)");
  if (!isMaster()) {
    char master[13];
    macToStr(gDevice.masterMac, master);
    if (!gDevice.masterKnown) {
      Serial.println("MASTER: not known yet - learned from the first time sync");
    } else {
      Serial.printf("MASTER: %s (%s)\n", master,
                    unitSetupMasterIsLearned() ? "learned" : "set in setup");
    }
  }
  Serial.println("========================================");

  if (isMaster()) {
    displayLinkInit();
    menuButtonsInit(onMasterButton);
    rtcInit();
  }

  persistLoad();
  settingsSetChangeListener(onSettingChanged);

  bool tablesOk = peersInit((int)cfg.maxPeers);
  if (isMaster()) tablesOk = finishInit() && tablesOk;
  if (!tablesOk) haltWithError("Out of memory for tables");

  int state = hwInitRadio((int8_t)cfg.txPowerDbm);
  if (state != RADIOLIB_ERR_NONE) {
    char text[40];
    snprintf(text, sizeof(text), "LoRa init failed, code=%d", state);
    haltWithError(text);
  }
  radioLinkInit(onFrame);
  logMsg(LogCat::Radio, "LoRa ready: %.1f MHz SF%u, airtime %lu/%lu ms (short/long frame)",
         (double)hwcfg::kLoraFreqMhz, hwcfg::kLoraSpreadingFactor,
         (unsigned long)radioAirtimeMs(kShortFrameSize),
         (unsigned long)radioAirtimeMs(kLongFrameSize));

  ioInit();
  if (!isMaster()) batteryInit();  // the master's battery is not measured for now
  if (!bleInit((int)cfg.maxBeacons)) logMsg(LogCat::Beacon, "ERROR: BLE scan not running");

  randomSeed(esp_random());
  timeSyncInit(millis());
  oledTick(millis());

  // Last: everything can answer GET/SET now.
  if (isMaster()) displaySendReady();
}

void appLoop() {
  uint32_t now = millis();

  if ((uint32_t)(now - gLastHeapLogMs) >= cfg.heapLogMs) {
    gLastHeapLogMs = now;
    logMsg(LogCat::Diag, "Free heap: %lu bytes", (unsigned long)ESP.getFreeHeap());
  }

  // Triggers first: a crossing queued here goes out in this iteration.
  TriggerEvent ev;
  while (ioTakeTrigger(&ev)) {
    // On the master the buttons also drive the display's menu, which
    // decides when they are acted on (see menu_buttons.h). A STARTIN input is always
    // a start, even when it is set to BUTTON.
    if (isMaster() && ev.isButton && !(cfg.startIn != 0 && ev.pin == cfg.startIn)) {
      menuButtonsOnPress(ev.pin, ev.localMs);
    } else {
      onTrigger(ev);
    }
  }

  radioLinkTick(millis());
  timeSyncTick(millis());
  peersTick(millis());
  bleTick(millis());

  if (isMaster()) {
    menuButtonsTick(millis());
    finishTick(millis());
    specialTick(timeNow());
    displayLinkTick();
    rtcTick(millis());
  } else {
    startStationTick(millis());
    batteryTick(millis());
  }
  configSyncTick(millis());
  superDebugTick(millis());
  persistTick(millis());
  oledTick(millis());

  uint32_t took = millis() - now;
  if (took > cfg.loopWarnMs) {
    logMsg(LogCat::Diag, "Loop iteration took %lu ms (over LOOPWARN %lu ms)", (unsigned long)took,
           (unsigned long)cfg.loopWarnMs);
  }
  delay(1);
}
