#pragma once
#include <stdint.h>

enum {
  kHookTxPower = 1,
  kHookMaxBeacons,
  kHookMaxPeers,
  kHookMaxExpected,
  kHookMaxResults,
  kHookMaxBests,
  kHookTimingMode,
  kHookSuperDebug,
};

struct HookLog {
  int calls;
  int lastHook;
  uint32_t lastRaw;
  bool failNext;  // make the next hook call reject the value
};

extern HookLog gHookLog;
