#pragma once
// Battery voltage on START/SPLIT (not the master for now). Measured every
// 10 s; shown on the OLED, reported to the master in each SyncReply, and
// the unit goes to deep sleep when the cell is empty so that an
// unprotected 18650 is not drained further. Wake it with RST or the
// power switch.

#include <stdint.h>

void batteryInit();
void batteryTick(uint32_t nowMs);

// Last smoothed value in mV; 0 = not measured yet or no battery (USB only).
uint16_t batteryMv();
// Rough state of charge for a Li-ion cell, 0-100; -1 without a battery.
int batteryPercent(uint16_t mv);
