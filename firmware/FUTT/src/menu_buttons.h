#pragma once
// Master: the buttons also drive the menu on the display (see
// docs/display-api.md, "Menu").
//
// SEL is the PRG button (GPIO0). MINUS and PLUS are the first and second
// input set to BUTTON, in hwcfg::kInputPins order (GPIO39 and GPIO40 with
// the default settings).
//
// Menu closed: a long press (1 s) on SEL opens it. Any other press is a
// normal button trigger, stamped with the time the button went down.
// MINUS/PLUS are acted on at once; SEL when it is released, so a long press
// on SEL never starts a heat.
// Menu open: every press goes to the display as BTN,<SEL|MINUS|PLUS>,
// <SHORT|LONG|REPEAT> and does nothing in timing. While open the master
// also sends which inputs are active (INP). The display closes the menu
// (SET,<seq>,MENU,0); the master closes it itself after a minute without a
// button press.

#include <stdint.h>

enum class MenuButton : uint8_t { None, Sel, Minus, Plus };

// Which menu button a pin is (MINUS/PLUS follow the IN<gpio>=BUTTON inputs).
MenuButton menuButtonRole(uint8_t pin);

typedef void (*ButtonTriggerFn)(uint8_t pin, uint32_t pressLocalMs);

void menuButtonsInit(ButtonTriggerFn onTrigger);
// A button went down (from the interrupt, debounced), local millis().
void menuButtonsOnPress(uint8_t pin, uint32_t pressLocalMs);
void menuButtonsTick(uint32_t nowMs);

bool menuIsOpen();
// True just after the menu closed: a press now was probably meant for it.
bool menuJustClosed(uint32_t nowMs);
void menuCloseFromDisplay();
