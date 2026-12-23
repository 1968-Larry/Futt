#include "io.h"

#include <Arduino.h>
#include <stdio.h>

#include "../hw_config.h"
#include "logging.h"
#include "settings_table.h"
#include "text_format.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "soc/gpio_reg.h"
#endif

static volatile bool gButtonFlag = false;
static volatile uint32_t gButtonMs = 0;
static volatile uint32_t gButtonLastEdgeMs = 0;

static const int kInputs = hwcfg::kNumInputPins;

static volatile bool gInFlag[kInputs];
static volatile uint32_t gInMs[kInputs];
static volatile uint32_t gInLastEdgeMs[kInputs];
static volatile bool gInIsButton[kInputs];
static volatile bool gInActive[kInputs];           // at the triggering level now
static volatile uint32_t gInRestSinceMs[kInputs];  // back at rest since
static volatile uint8_t gInActiveLevel[kInputs];
static bool gInAttached[kInputs];

// No trigger counts until the inputs have settled after (re)configuring:
// at power-on the opto outputs and pull-ups can glitch once.
static const uint32_t kSettleMs = 1000;

// The PRG button (GPIO0) must still be down this long after its edge to
// count. On the Heltec V3 the USB serial chip's auto-reset circuit pulls
// GPIO0 low for a moment when a computer opens the serial port; a real
// press is always longer. The trigger time is still the edge.
static const uint32_t kPrgMinPressMs = 20;
static volatile uint32_t gReadyAtMs = 0;

// Pin level inside the interrupt, without calling into flash.
static inline int IRAM_ATTR readLevel(uint8_t pin) {
#if defined(ARDUINO_ARCH_ESP32) && defined(GPIO_IN1_REG)
  return pin < 32 ? (int)((REG_READ(GPIO_IN_REG) >> pin) & 1)
                  : (int)((REG_READ(GPIO_IN1_REG) >> (pin - 32)) & 1);
#else
  return digitalRead(pin);
#endif
}

static void IRAM_ATTR onButton() {
  uint32_t now = millis();
  if ((int32_t)(now - gReadyAtMs) < 0) return;
  if (now - gButtonLastEdgeMs < hwcfg::kButtonDebounceMs) return;
  gButtonLastEdgeMs = now;
  gButtonMs = now;
  gButtonFlag = true;
}

// Called on every edge. A trigger is the move to the active level (low for
// CELL and BUTTON, high for CELLRISE), and only after the input has been at
// rest for REARM: the bounce of a switch being released (a start gate
// closing again, however long it stood open) gives no second trigger, nor
// does a beam broken again right after it came back. A short beam break
// still counts in full, and the trigger time is its first edge.
// Then DEBOUNCE ignores further triggers on the same input for a while, so
// one beam break gives one trigger. Buttons use the PRG button's fixed
// debounce.
static void IRAM_ATTR onInput(void* arg) {
  int index = (int)(intptr_t)arg;
  uint32_t now = millis();
  bool active = readLevel(hwcfg::kInputPins[index]) == gInActiveLevel[index];
  if (!active) {
    if (gInActive[index]) {
      gInActive[index] = false;
      gInRestSinceMs[index] = now;
    }
    return;
  }
  if (gInActive[index]) return;
  gInActive[index] = true;
  if ((int32_t)(now - gReadyAtMs) < 0) return;  // still settling
  if (now - gInRestSinceMs[index] < cfg.rearmMs) return;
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
  gReadyAtMs = millis() + kSettleMs;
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
    gInActiveLevel[i] = use == InputUse::CellRise ? HIGH : LOW;
    gInActive[i] = digitalRead(pin) == gInActiveLevel[i];
    gInRestSinceMs[i] = millis() - cfg.rearmMs;
    attachInterruptArg(digitalPinToInterrupt(pin), onInput, (void*)(intptr_t)i, CHANGE);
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
  gReadyAtMs = millis() + kSettleMs;
  pinMode(hwcfg::kButtonPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(hwcfg::kButtonPin), onButton, FALLING);
  ioApplyInputs();
}

bool ioTakeTrigger(TriggerEvent* event) {
  if (gButtonFlag && millis() - gButtonMs >= kPrgMinPressMs) {
    noInterrupts();
    uint32_t pressMs = gButtonMs;
    gButtonFlag = false;
    interrupts();
    if (digitalRead(hwcfg::kButtonPin) == LOW) {
      event->localMs = pressMs;
      event->pin = hwcfg::kButtonPin;
      event->isButton = true;
      return true;
    }
    logMsg(LogCat::System, "PRG (GPIO0) low for under %lu ms - ignored (USB serial port opened?)",
           (unsigned long)kPrgMinPressMs);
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
