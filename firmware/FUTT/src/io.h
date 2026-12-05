#pragma once
// Trigger inputs (photocells and the PRG button) and role detection.
// Interrupts only record the local millis() of an edge; the main loop
// takes the events with ioTakeTrigger().

#include <stdint.h>

#include "race_types.h"
#include "unit_role.h"

// The role from the setup choice (see unit_role.h). The SPLIT jumper is
// read only for AUTO on a non-master: on the master GPIO47 is display RX.
Role ioDetectRole(RoleChoice choice, bool macIsDefaultMaster);

void ioInit();

struct TriggerEvent {
  uint8_t pin;  // GPIO; hwcfg::kButtonPin for the PRG button
  bool isButton;
  uint32_t localMs;  // millis() at the edge
};

// Returns the next pending trigger, button first, then photocells in pin
// order.
bool ioTakeTrigger(TriggerEvent* event);
