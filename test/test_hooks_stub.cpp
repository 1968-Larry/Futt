// Stand-ins for the firmware's setting hooks, so the settings table can be
// tested without radio, BLE or display. They record the last call.

#include "test_hooks_stub.h"

#include <stdio.h>

#include "settings_hooks.h"

HookLog gHookLog = {0, 0, 0, false};

static bool record(int which, uint32_t raw, char* err, size_t errLen) {
  gHookLog.calls++;
  gHookLog.lastHook = which;
  gHookLog.lastRaw = raw;
  if (gHookLog.failNext) {
    gHookLog.failNext = false;
    snprintf(err, errLen, "stub failure");
    return false;
  }
  return true;
}

bool hookTxPower(uint32_t raw, char* err, size_t errLen) {
  return record(kHookTxPower, raw, err, errLen);
}
bool hookMaxBeacons(uint32_t raw, char* err, size_t errLen) {
  return record(kHookMaxBeacons, raw, err, errLen);
}
bool hookMaxPeers(uint32_t raw, char* err, size_t errLen) {
  return record(kHookMaxPeers, raw, err, errLen);
}
bool hookMaxExpected(uint32_t raw, char* err, size_t errLen) {
  return record(kHookMaxExpected, raw, err, errLen);
}
bool hookMaxResults(uint32_t raw, char* err, size_t errLen) {
  return record(kHookMaxResults, raw, err, errLen);
}
bool hookMaxBests(uint32_t raw, char* err, size_t errLen) {
  return record(kHookMaxBests, raw, err, errLen);
}
bool hookTimingMode(uint32_t raw, char* err, size_t errLen) {
  return record(kHookTimingMode, raw, err, errLen);
}
bool hookSuperDebugLevel(uint32_t raw, char* err, size_t errLen) {
  return record(kHookSuperDebug, raw, err, errLen);
}
