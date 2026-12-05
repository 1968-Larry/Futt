#pragma once
// Host stand-in: reports one completed NTP sync each time a scenario sets
// sim::ntpSyncPending (the real call also resets the status when read).
#include "sim.h"

typedef enum {
  SNTP_SYNC_STATUS_RESET,
  SNTP_SYNC_STATUS_COMPLETED,
  SNTP_SYNC_STATUS_IN_PROGRESS,
} sntp_sync_status_t;

inline sntp_sync_status_t sntp_get_sync_status() {
  if (!sim::ntpSyncPending) return SNTP_SYNC_STATUS_RESET;
  sim::ntpSyncPending = false;
  return SNTP_SYNC_STATUS_COMPLETED;
}
