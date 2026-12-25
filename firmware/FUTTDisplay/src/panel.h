#pragma once
// The HUB75 LED panel: four scrolling text rows (newest on top) and a
// two-pixel status column on the right edge.

#include <Arduino.h>

enum class ClientState : uint8_t {
  None,        // no START/SPLIT online
  Partial,     // some known units offline
  All,         // every known unit online
  LowBattery,  // an online unit's battery is low
};

bool panelInit(int brightness, int rotation);
void panelSetBrightness(int brightness);
void panelSetRotation(int rotation);

// Small two-line message used during start-up; replaced by the first row.
void panelBootMessage(const String& line1, const String& line2);

void panelAddLine(const String& text);

// Running time on the top row, above the results. startMs: when the run
// started, in millis(); number: the racer's, may be empty. The panel counts
// on by itself in a task of its own, so the time never stands still while
// the main loop is busy (serving the web page, writing to flash). All
// functions here may therefore only touch the panel under its lock.
void panelSetRunning(bool running, uint32_t startMs, const String& number);

// Status column: client indicator at the top, racers on course as dots
// from the bottom (standard timing only).
void panelSetStatus(ClientState clients, int racersOnCourse, bool showRacers);

// Menu (src/menu.cpp): while shown it covers the result rows, which keep
// updating underneath. Up to kMenuLines lines in the small font.
static const int kMenuLines = 5;
enum class MenuColor : uint8_t { Title, Text, Value, Pending, Good, Bad, Hint };
void panelShowMenu(const String* lines, const MenuColor* colors, int count);
void panelHideMenu();
