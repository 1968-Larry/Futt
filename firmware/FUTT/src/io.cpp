#include "io.h"

#include <Arduino.h>
#include <stdio.h>

#include "../hw_config.h"
#include "logging.h"
#include "settings_table.h"
#include "text_format.h"

static volatile bool gButtonFlag = false;
static volatile uint32_t gButtonMs = 0;
static volatile uint32_t gButtonLastEdgeMs = 0;

static const int kInputs = hwcfg::kNumInputPins;

static volatile bool gInFlag[kInputs];
static volatile uint32_t gInMs[kInputs];
static volatile uint32_t gInLastEdgeMs[kInputs];
static volatile bool gInIsButton[kInputs];
static bool gInAttached[kInputs];

static void IRAM_ATTR onButton() {
  uint32_t now = millis();
  if (now - gButtonLastEdgeMs < hwcfg::kButtonDebounceMs) return;
  gButtonLastEdgeMs = now;
  gButtonMs = now;
  gButtonFlag = true;
}

// Photocells: DEBOUNCE ignores further edges on the same input for a
// while, so one beam break gives one trigger. Buttons use the PRG button's
// fixed debounce.
static void IRAM_ATTR onInput(void* arg) {
  int index = (int)(intptr_t)arg;
  uint32_t now = millis();
  uint32_t debounce = gInIsButton[index] ? hwcfg::kButtonDebounceMs : cfg.debounceMs;
  if (now - gInLastEdgeMs[index] < debounce) return;
  gInLastEdgeMs[index] = now;
  gInMs[index] = now;
  gInFlag[index] = true;
}

Role ioDetectRole(RoleChoice choice, bool macIsDefaultMaster) {
  bool jumper = false;
  if (choice == RoleChoice::Auto && !macIsDefaultMaster) {
    pinMode(hwcfg::kSplitRolePin, INPUT_PULLUP);
    delay(5);  // let the pull-up settle
    jumper = digitalRead(hwcfg::kSplitRolePin) == LOW;
  }
  return resolveRole(choice, macIsDefaultMaster, jumper);
}

void ioApplyInputs() {
  char cells[64] = "";
  char buttons[64] = "";
  int cellsUsed = 0;
  int buttonsUsed = 0;
  for (int i = 0; i < kInputs; i++) {
    uint8_t pin = hwcfg::kInputPins[i];
    if (gInAttached[i]) {
      detachInterrupt(digitalPinToInterrupt(pin));
      gInAttached[i] = false;
    }
    gInFlag[i] = false;
    gInLastEdgeMs[i] = 0;
    InputUse use = cfg.inputUse[i];
    pinMode(pin, INPUT_PULLUP);
    if (use == InputUse::Off) continue;
    gInIsButton[i] = use == InputUse::Button;
    int mode = use == InputUse::CellRise ? RISING : FALLING;
    attachInterruptArg(digitalPinToInterrupt(pin), onInput, (void*)(intptr_t)i, mode);
    gInAttached[i] = true;

    char item[16];
    snprintf(item, sizeof(item), "%u%s", pin, use == InputUse::CellRise ? " (rise)" : "");
    if (use == InputUse::Button) {
      if (buttonsUsed < (int)sizeof(buttons)) {
        buttonsUsed += snprintf(buttons + buttonsUsed, sizeof(buttons) - buttonsUsed,
                                buttonsUsed == 0 ? "%s" : ", %s", item);
      }
    } else if (cellsUsed < (int)sizeof(cells)) {
      cellsUsed += snprintf(cells + cellsUsed, sizeof(cells) - cellsUsed,
                            cellsUsed == 0 ? "%s" : ", %s", item);
    }
  }
  logMsg(LogCat::System, "Photocell inputs: GPIO %s", cells[0] ? cells : "none");
  logMsg(LogCat::System, "Button inputs: GPIO %u (PRG)%s%s", hwcfg::kButtonPin,
         buttons[0] ? ", " : "", buttons);
}

void ioInit() {
  pinMode(hwcfg::kButtonPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(hwcfg::kButtonPin), onButton, FALLING);
  ioApplyInputs();
}

bool ioTakeTrigger(TriggerEvent* event) {
  if (gButtonFlag) {
    noInterrupts();
    event->localMs = gButtonMs;
    gButtonFlag = false;
    interrupts();
    event->pin = hwcfg::kButtonPin;
    event->isButton = true;
    return true;
  }
  for (int i = 0; i < kInputs; i++) {
    if (!gInFlag[i]) continue;
    noInterrupts();
    event->localMs = gInMs[i];
    gInFlag[i] = false;
    interrupts();
    event->pin = hwcfg::kInputPins[i];
    event->isButton = gInIsButton[i];
    return true;
  }
  return false;
}
