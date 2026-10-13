#pragma once
// Master glue for the paraslalom and speed engines: routes triggers to
// the engine of the active TIMINGMODE and sends results to the display.
// In PARASLALOM a crossing from START (or the master's PRG button) starts
// a heat; photocells PARALANEA/PARALANEB finish it. In SPEED the gates
// SPEEDGATE1/SPEEDGATE2 measure. Other inputs are ignored in these modes.

#include <stdint.h>

void specialOnPhotocell(uint32_t syncedMs, uint8_t pin);
void specialOnStart(uint32_t syncedMs, const char* source);  // paraslalom heat start
void specialTick(uint32_t nowSyncedMs);
