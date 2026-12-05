#pragma once
// Who this unit is. Filled in once at boot, read-only afterwards.

#include <stdint.h>

#include "race_types.h"

struct DeviceInfo {
  uint8_t mac[6];  // WiFi station MAC, the unit's identity on LoRa
  char id[13];     // the MAC as 12 hex characters ("My ID" at boot)
  Role role;
  uint8_t masterMac[6];  // own MAC on the master; on a client see masterKnown
  bool masterKnown;      // client: master ID set in setup or learned (unit_setup)
};

extern DeviceInfo gDevice;

inline bool isMaster() {
  return gDevice.role == Role::Finish;
}
