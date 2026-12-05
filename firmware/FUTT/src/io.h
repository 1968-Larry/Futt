#pragma once
// Trigger inputs (photocells and the PRG button) and role detection.
// Interrupts only record the local millis() of an edge; the main loop
// takes the events with ioTakeTrigger().

#include <stdint.h>

#include "race_types.h"

// Master by MAC, otherwise SPLIT if the role jumper is grounded, else
// START. The master never reads the jumper pin (it is its display RX).
Role ioDetectRole(const uint8_t* mac, const uint8_t* masterMac);

void ioInit();

struct TriggerEvent {
  uint8_t pin;  // GPIO; hwcfg::kButtonPin for the PRG button
  bool isButton;
  uint32_t localMs;  // millis() at the edge
};

// Returns the next pending trigger, button first, then photocells in pin
// order.
bool ioTakeTrigger(TriggerEvent* event);
