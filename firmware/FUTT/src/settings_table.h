#pragma once
// All live settings. Values live in the global `cfg`; the table in
// settings_table.cpp describes each one (name, range, sync, hooks).
//
// "Synced" settings are also used by START/SPLIT. The display only talks
// to the master, so the master sends them to the clients over LoRa.

#include <stdint.h>

#include "race_types.h"
#include "settings.h"

struct Config {
  // Standard timing (master)
  MatchMode mode;       // MODE (synced)
  uint32_t minTimeMs;   // MINTIME: shorter runs are discarded as false triggers
  uint32_t normTimeMs;  // NORMTIME: normal run time, base for RESULTMULT
  float resultMult;     // RESULTMULT: > NORMTIME x this is implausible, no PB update
  float guessMult;      // GUESSMULT: queue guess must be within PB x this
  bool splitLive;       // SPLITLIVE: show split times when they happen
  bool showDiff;        // SHOWDIFF: show +/- against personal best
  bool consensusLabel;  // CONSENSUSLABEL: relabel flagged results split+finish agree on

  // Radio and network (synced unless noted)
  int32_t txPowerDbm;        // TXPOWER
  uint32_t peerTimeoutMs;    // PEERTIMEOUT
  uint32_t ackTimeoutMs;     // ACKTIMEOUT
  uint32_t ackJitterMs;      // ACKJITTER
  uint32_t maxRetries;       // MAXRETRIES
  uint32_t syncIntervalMs;   // SYNCINTERVAL (master only)
  uint32_t splitAckDelayMs;  // SPLITACKDELAY: SPLIT answers syncs this much later

  // Triggers and BLE (synced)
  uint32_t debounceMs;       // DEBOUNCE: photocell debounce
  uint32_t rearmMs;          // REARM: an input must be at rest this long before it triggers again
  uint32_t beaconTimeoutMs;  // BEACONTIMEOUT: tag silent this long -> gone
  uint32_t crossWindowMs;    // CROSSWINDOW: tags heard this recently are candidates
  int32_t confMarginDb;      // CONFMARGIN
  int32_t startRssiMinDbm;   // STARTRSSIMIN
  int32_t splitRssiMinDbm;   // SPLITRSSIMIN
  int32_t finishRssiMinDbm;  // FINISHRSSIMIN (master only)
  uint32_t startBounceMs;    // STARTBOUNCE: same lane re-trigger guard on START/SPLIT
  uint32_t identWaitMs;      // IDENTWAIT: wait for a clearer reading when ambiguous
  uint32_t startIn;          // STARTIN: 0 = start over LoRa, else the master's start GPIO
  float rssiAlpha;           // RSSIALPHA: RSSI smoothing factor

  // Finish-side housekeeping (master)
  uint32_t dnfSuspectMs;      // DNFSUSPECT
  uint32_t orphanDebounceMs;  // ORPHANDEBOUNCE
  uint32_t expectedMaxAgeMs;  // EXPECTEDMAXAGE

  // Diagnostics and intervals
  uint32_t loopWarnMs;       // LOOPWARN (synced)
  uint32_t heapLogMs;        // HEAPLOG (synced)
  uint32_t oledMinMs;        // DISPLAYMIN: minimum time between OLED redraws (synced)
  uint32_t pruneBeaconMs;    // PRUNEBEACON (synced)
  uint32_t pruneExpectedMs;  // PRUNEEXPECTED

  // Table capacities
  uint32_t maxBeacons;   // MAXBEACONS (synced, always applied live)
  uint32_t maxPeers;     // MAXPEERS
  uint32_t maxExpected;  // MAXEXPECTEDRACERS
  uint32_t maxResults;   // MAXRESULTS
  uint32_t maxBests;     // MAXPERSONALBESTS

  // Paraslalom and speed (master)
  TimingMode timingMode;     // TIMINGMODE
  uint32_t paraDnfMs;        // PARADNFMS
  uint32_t paraCooldownMs;   // PARACOOLDOWN
  uint32_t paraLaneA;        // PARALANEA
  uint32_t paraLaneB;        // PARALANEB
  uint32_t speedGate1;       // SPEEDGATE1
  uint32_t speedGate2;       // SPEEDGATE2
  uint32_t speedDistDm;      // SPEEDDIST, decimeters
  uint32_t speedTimeoutMs;   // SPEEDTIMEOUT
  uint32_t speedCooldownMs;  // SPEEDCOOLDOWN

  // Trigger inputs (synced): IN2, IN3, IN4, IN5, IN6, IN7, IN38, IN39,
  // IN40, in the order of hwcfg::kInputPins
  InputUse inputUse[9];

  // SUPERDEBUG
  int32_t superDebugLevel;  // SUPERDEBUG (hidden, synced, not saved)
  uint32_t sdTimeoutMs;     // SUPERDEBUGTIMEOUT
  uint32_t sdPeerWaitMs;    // SUPERDEBUGPEERWAIT
};

extern Config cfg;

extern const SettingDef kSettings[];
extern const int kSettingCount;
