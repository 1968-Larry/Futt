#pragma once
// START and SPLIT: turn a trigger into a Crossing frame for the master.
//
// The trigger time is fixed at the interrupt. Which tag passed is the
// strongest one nearby; when that is ambiguous (runner-up within
// CONFMARGIN, or weaker than STARTRSSIMIN / SPLITRSSIMIN) the decision
// waits up to IDENTWAIT for a clearer picture and is then taken anyway.
// Crossings are always sent in trigger order, so a clear one never
// overtakes an earlier ambiguous one.

#include <stdint.h>

void startStationOnTrigger(uint32_t localMs, uint8_t pin);
void startStationTick(uint32_t nowMs);
