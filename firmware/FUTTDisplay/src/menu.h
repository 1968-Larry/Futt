#pragma once
// Menu on the panel, driven by the master's buttons (docs/display-api.md,
// "Menu"). The master opens it (MENU,OPEN) and passes every button press
// (BTN,<SEL|MINUS|PLUS>,<SHORT|LONG|REPEAT>); the menu itself runs here,
// with the same settings table as the web page.
//
//   SEL short     next item (an unsaved change is dropped)
//   SEL long      save the changed value; with nothing to save: close
//   MINUS/PLUS    change the value; on a status page: previous/next item
//                 (held: repeats, faster after a while)
// It closes after 30 s without a button press, and tells the master
// (SET,<seq>,MENU,0).

#include <Arduino.h>

void menuOnOpen();
void menuOnClose();  // closed by the master
void menuOnButton(const String& role, const String& action);
void menuOnInputs(const String& list);
void menuOnAck(int settingIndex, bool ok, const String& message);
void menuTick(uint32_t nowMs);
bool menuIsOpen();
