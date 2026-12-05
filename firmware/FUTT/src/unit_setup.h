#pragma once
// Per-unit setup kept in flash, separate from the settings (FACTORYRESET
// does not touch it): the role the unit runs as and the master's ID.
//
// Changed in a WiFi setup portal: press PRG while the OLED shows "Press
// PRG for setup" just after power-on, join the WiFi "FUTT-Setup-<id>" and
// open 192.168.4.1. (Holding PRG while power is applied starts the ESP32
// download mode instead, so press it after the screen lights up.)
//
// The system password keys the check on every LoRa frame (protocol.h):
// all units of one system need the same password, and they ignore frames
// from other FUTT systems. Empty means the default password.
//
// Clients that have no master ID set learn it from the first time sync
// they hear and keep it until it is cleared in the portal.

#include <stdint.h>

#include "unit_role.h"

void unitSetupLoad();

// Shows the setup prompt for hwcfg::kSetupWindowMs and runs the portal if
// PRG is pressed (the unit restarts afterwards). Needs gDevice.id.
void unitSetupBootWindow();

RoleChoice unitSetupRoleChoice();

// The password for frameSetPassword(): the saved one, or the default.
const char* unitSetupSystemPassword();
bool unitSetupHasOwnPassword();

// Master ID for a client: set in the portal, else learned. False if
// neither is known yet.
bool unitSetupMasterId(uint8_t* mac);
bool unitSetupMasterIsLearned();

// Saves the master ID learned from a time sync.
void unitSetupLearnMaster(const uint8_t* mac);
