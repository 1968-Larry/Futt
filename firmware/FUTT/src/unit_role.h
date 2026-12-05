#pragma once
// The role a unit is set to in the setup portal, and how it becomes the
// role the unit runs as. Hardware independent, so it is unit tested.

#include <stdint.h>

#include "race_types.h"

enum class RoleChoice : uint8_t {
  Auto = 0,  // master if the MAC matches hwcfg::kMasterMacStr, else the jumper
  Master = 1,
  Start = 2,
  Split = 3,
};

const char* roleChoiceName(RoleChoice choice);  // AUTO, MASTER, START, SPLIT
// Case-insensitive, surrounding spaces ignored.
bool parseRoleChoice(const char* text, RoleChoice* out);

Role resolveRole(RoleChoice choice, bool macIsDefaultMaster, bool splitJumper);
