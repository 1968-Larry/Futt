#pragma once
// Trigger inputs (photocells and buttons) and role detection. GPIO0 is
// always the PRG button; every other input's use is its IN<gpio> setting.
// Interrupts only record the local millis() of an edge; the main loop
// takes the events with ioTakeTrigger().

#include <stdint.h>

#include "race_types.h"
#include "unit_role.h"

// The role from the setup choice (see unit_role.h). The SPLIT jumper is
// read only for AUTO on a non-master: on the master GPIO47 is display RX.
Role ioDetectRole(RoleChoice choice, bool macIsDefaultMaster);

void ioInit();

// Re-reads the IN<gpio> settings and re-attaches the input interrupts.
// Called after one of them changed (locally or by config sync).
void ioApplyInputs();

struct TriggerEvent {
  uint8_t pin;       // GPIO; hwcfg::kButtonPin for the PRG button
  bool isButton;     // PRG button or an input set to BUTTON
  uint32_t localMs;  // millis() at the edge
};

// Returns the next pending trigger, PRG button first, then the other
// inputs in pin order.
bool ioTakeTrigger(TriggerEvent* event);
