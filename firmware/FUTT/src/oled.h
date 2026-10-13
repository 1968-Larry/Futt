#pragma once
// The board's own 128x64 OLED: identity, role, link state and the last
// event. Redrawn only when something shown has changed, and at most once
// per DISPLAYMIN.

#include <stdint.h>

void oledSetLastEvent(const char* text);
void oledTick(uint32_t nowMs);
