#include "settings_table.h"

#include <stdio.h>

#include "../hw_config.h"
#include "settings_hooks.h"

Config cfg;

// Row helpers. Arguments: name, wire id, flags, Config field, default,
// min, max (and for the _X variants: check function, apply hook).
#define ROW_UINT(n, id, fl, f, d, lo, hi) \
  { n, id, SettingType::UInt, fl, &cfg.f, d, 0.0f, lo, hi, 0.0f, 0.0f, nullptr, nullptr }
#define ROW_UINT_X(n, id, fl, f, d, lo, hi, chk, app) \
  { n, id, SettingType::UInt, fl, &cfg.f, d, 0.0f, lo, hi, 0.0f, 0.0f, chk, app }
#define ROW_INT(n, id, fl, f, d, lo, hi) \
  { n, id, SettingType::Int, fl, &cfg.f, d, 0.0f, lo, hi, 0.0f, 0.0f, nullptr, nullptr }
#define ROW_INT_X(n, id, fl, f, d, lo, hi, app) \
  { n, id, SettingType::Int, fl, &cfg.f, d, 0.0f, lo, hi, 0.0f, 0.0f, nullptr, app }
#define ROW_FLOAT(n, id, fl, f, d, lo, hi) \
  { n, id, SettingType::Float, fl, &cfg.f, 0, d, 0, 0, lo, hi, nullptr, nullptr }
#define ROW_BOOL(n, id, fl, f, d) \
  { n, id, SettingType::Bool, fl, &cfg.f, d, 0.0f, 0, 1, 0.0f, 0.0f, nullptr, nullptr }
// Trigger input use, synced: k is the index into hwcfg::kInputPins.
#define ROW_INPUT(n, id, k, d)                                                                    \
  {                                                                                               \
    n, id, SettingType::InputUseT, kSettingSync, &cfg.inputUse[k], (int32_t)InputUse::d, 0.0f, 0, \
        3, 0.0f, 0.0f, nullptr, nullptr                                                           \
  }

static const int32_t kMinuteMs = 60000;
static const int32_t kHourMs = 3600000;
static const int32_t kDayMs = 86400000;

// The order below is the order of the CFG dump on the display link. Wire
// ids are permanent: never renumber or reuse one, only append.
const SettingDef kSettings[] = {
    {"MODE", 1, SettingType::MatchModeT, kSettingSync, &cfg.mode, (int32_t)MatchMode::Hybrid, 0.0f,
     0, 2, 0.0f, 0.0f, nullptr, nullptr},
    ROW_UINT("MINTIME", 2, 0, minTimeMs, 10000, 0, kHourMs),
    ROW_UINT("NORMTIME", 3, 0, normTimeMs, 120000, 1000, 10 * kHourMs),
    ROW_FLOAT("RESULTMULT", 4, 0, resultMult, 5.0f, 1.0f, 100.0f),
    ROW_FLOAT("GUESSMULT", 5, 0, guessMult, 3.0f, 1.0f, 100.0f),
    ROW_BOOL("SPLITLIVE", 6, 0, splitLive, 1),
    ROW_BOOL("SHOWDIFF", 7, 0, showDiff, 1),
    ROW_INT_X("TXPOWER", 8, kSettingSync, txPowerDbm, 17, -9, 22, hookTxPower),
    ROW_UINT("PEERTIMEOUT", 9, kSettingSync, peerTimeoutMs, 90000, 1000, kHourMs),
    ROW_UINT("ACKTIMEOUT", 10, kSettingSync, ackTimeoutMs, 2000, 100, kMinuteMs),
    ROW_UINT("ACKJITTER", 11, kSettingSync, ackJitterMs, 500, 0, 10000),
    ROW_UINT("MAXRETRIES", 12, kSettingSync, maxRetries, 3, 0, 10),
    ROW_UINT("SYNCINTERVAL", 13, 0, syncIntervalMs, 60000, 10000, 10 * kMinuteMs),
    ROW_UINT("DEBOUNCE", 14, kSettingSync, debounceMs, 200, 0, 5000),
    ROW_UINT("BEACONTIMEOUT", 15, kSettingSync, beaconTimeoutMs, 5000, 500, 10 * kMinuteMs),
    ROW_UINT("CROSSWINDOW", 16, kSettingSync, crossWindowMs, 3000, 100, kMinuteMs),
    ROW_INT("CONFMARGIN", 17, kSettingSync, confMarginDb, 5, 0, 60),
    ROW_INT("STARTRSSIMIN", 18, kSettingSync, startRssiMinDbm, -80, -127, 0),
    ROW_INT("SPLITRSSIMIN", 19, kSettingSync, splitRssiMinDbm, -70, -127, 0),
    ROW_INT("FINISHRSSIMIN", 20, 0, finishRssiMinDbm, -90, -127, 0),
    ROW_UINT("SPLITACKDELAY", 21, kSettingSync, splitAckDelayMs, 150, 0, 2000),
    ROW_UINT("DNFSUSPECT", 22, 0, dnfSuspectMs, 180000, 1000, kDayMs),
    ROW_UINT("ORPHANDEBOUNCE", 23, 0, orphanDebounceMs, 2000, 0, kMinuteMs),
    ROW_UINT("STARTBOUNCE", 24, kSettingSync, startBounceMs, 2000, 0, kMinuteMs),
    ROW_UINT("IDENTWAIT", 25, kSettingSync, identWaitMs, 3000, 0, 30000),
    ROW_UINT("EXPECTEDMAXAGE", 26, 0, expectedMaxAgeMs, 600000, 10000, kDayMs),
    ROW_FLOAT("RSSIALPHA", 27, kSettingSync, rssiAlpha, 0.30f, 0.01f, 1.0f),
    ROW_UINT("LOOPWARN", 28, kSettingSync, loopWarnMs, 500, 10, kMinuteMs),
    ROW_UINT("HEAPLOG", 29, kSettingSync, heapLogMs, 10000, 1000, kHourMs),
    ROW_UINT("DISPLAYMIN", 30, kSettingSync, oledMinMs, 1000, 50, kMinuteMs),
    ROW_UINT("PRUNEBEACON", 31, kSettingSync, pruneBeaconMs, 300, 50, kMinuteMs),
    ROW_UINT("PRUNEEXPECTED", 32, 0, pruneExpectedMs, 1000, 100, kMinuteMs),
    ROW_UINT_X("MAXBEACONS", 33, kSettingSync, maxBeacons, 20, 1, 100, nullptr, hookMaxBeacons),
    ROW_UINT_X("MAXPEERS", 34, 0, maxPeers, 8, 1, 32, nullptr, hookMaxPeers),
    ROW_UINT_X("MAXEXPECTEDRACERS", 35, 0, maxExpected, 5, 1, 50, nullptr, hookMaxExpected),
    ROW_UINT_X("MAXRESULTS", 36, 0, maxResults, 40, 1, 500, nullptr, hookMaxResults),
    ROW_UINT_X("MAXPERSONALBESTS", 37, 0, maxBests, 30, 1, 500, nullptr, hookMaxBests),
    {"TIMINGMODE", 38, SettingType::TimingModeT, 0, &cfg.timingMode, (int32_t)TimingMode::Standard,
     0.0f, 0, 2, 0.0f, 0.0f, nullptr, hookTimingMode},
    ROW_UINT("PARADNFMS", 39, 0, paraDnfMs, 500, 0, kMinuteMs),
    ROW_UINT("PARACOOLDOWN", 40, 0, paraCooldownMs, 10000, 0, 10 * kMinuteMs),
    ROW_UINT_X("PARALANEA", 41, 0, paraLaneA, 5, 0, 255, checkParaLaneA, nullptr),
    ROW_UINT_X("PARALANEB", 42, 0, paraLaneB, 7, 0, 255, checkParaLaneB, nullptr),
    ROW_UINT_X("SPEEDGATE1", 43, 0, speedGate1, 5, 0, 255, checkSpeedGate1, nullptr),
    ROW_UINT_X("SPEEDGATE2", 44, 0, speedGate2, 7, 0, 255, checkSpeedGate2, nullptr),
    ROW_UINT("SPEEDDIST", 45, 0, speedDistDm, 20, 1, 10000),
    ROW_UINT("SPEEDTIMEOUT", 46, 0, speedTimeoutMs, 10000, 100, 10 * kMinuteMs),
    ROW_UINT("SPEEDCOOLDOWN", 47, 0, speedCooldownMs, 2000, 0, 10 * kMinuteMs),
    ROW_UINT("SUPERDEBUGTIMEOUT", 48, 0, sdTimeoutMs, 600000, 1000, kHourMs),
    ROW_UINT("SUPERDEBUGPEERWAIT", 49, 0, sdPeerWaitMs, 5000, 500, 10 * kMinuteMs),
    ROW_BOOL("CONSENSUSLABEL", 50, 0, consensusLabel, 1),
    ROW_INT_X("SUPERDEBUG", 51, kSettingSync | kSettingHidden | kSettingNoPersist, superDebugLevel,
              1, 0, 2, hookSuperDebugLevel),
    ROW_INPUT("IN2", 52, 0, Cell),
    ROW_INPUT("IN3", 53, 1, Cell),
    ROW_INPUT("IN4", 54, 2, Off),
    ROW_INPUT("IN5", 55, 3, Cell),
    ROW_INPUT("IN6", 56, 4, Cell),
    ROW_INPUT("IN7", 57, 5, Cell),
    ROW_INPUT("IN38", 58, 6, Cell),
    ROW_INPUT("IN39", 59, 7, Button),
    ROW_INPUT("IN40", 60, 8, Button),
    ROW_UINT_X("STARTIN", 61, 0, startIn, 0, 0, 255, checkStartIn, nullptr),
    ROW_UINT("REARM", 62, kSettingSync, rearmMs, 500, 0, 10000),
};

static_assert(sizeof(cfg.inputUse) / sizeof(cfg.inputUse[0]) == (size_t)hwcfg::kNumInputPins,
              "one IN setting per wired input");

const int kSettingCount = (int)(sizeof(kSettings) / sizeof(kSettings[0]));

// cfg holds the defaults from the moment the firmware starts.
namespace {
struct DefaultsLoader {
  DefaultsLoader() { settingsLoadDefaults(); }
} gDefaultsLoader;
}  // namespace

// ---------- Pin checks ----------

static bool isPhotocellPin(uint32_t pin) {
  for (int i = 0; i < hwcfg::kNumInputPins; i++) {
    if (hwcfg::kInputPins[i] == pin) return true;
  }
  return false;
}

static bool checkPin(uint32_t raw, uint32_t other, const char* otherName, char* err,
                     size_t errLen) {
  if (!isPhotocellPin(raw)) {
    snprintf(err, errLen, "must be one of the wired photocell GPIOs");
    return false;
  }
  if (raw == other) {
    snprintf(err, errLen, "must differ from %s", otherName);
    return false;
  }
  return true;
}

bool checkParaLaneA(uint32_t raw, char* err, size_t errLen) {
  return checkPin(raw, cfg.paraLaneB, "PARALANEB", err, errLen);
}

bool checkParaLaneB(uint32_t raw, char* err, size_t errLen) {
  return checkPin(raw, cfg.paraLaneA, "PARALANEA", err, errLen);
}

bool checkSpeedGate1(uint32_t raw, char* err, size_t errLen) {
  return checkPin(raw, cfg.speedGate2, "SPEEDGATE2", err, errLen);
}

bool checkStartIn(uint32_t raw, char* err, size_t errLen) {
  if (raw == 0) return true;  // start over LoRa
  if (!isPhotocellPin(raw)) {
    snprintf(err, errLen, "must be 0 (LoRa) or one of the wired input GPIOs");
    return false;
  }
  return true;
}

bool checkSpeedGate2(uint32_t raw, char* err, size_t errLen) {
  return checkPin(raw, cfg.speedGate1, "SPEEDGATE1", err, errLen);
}
