#pragma once
// The HUB75 LED panel: four scrolling text rows (newest on top) and a
// two-pixel status column on the right edge.

#include <Arduino.h>

enum class ClientState : uint8_t {
  None,     // no START/SPLIT online
  Partial,  // some known units offline
  All,      // every known unit online
};

bool panelInit(int brightness, int rotation);
void panelSetBrightness(int brightness);
void panelSetRotation(int rotation);

// Small two-line message used during start-up; replaced by the first row.
void panelBootMessage(const String& line1, const String& line2);

void panelAddLine(const String& text);

// Status column: client indicator at the top, racers on course as dots
// from the bottom (standard timing only).
void panelSetStatus(ClientState clients, int racersOnCourse, bool showRacers);
