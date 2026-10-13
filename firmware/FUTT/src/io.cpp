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

static volatile bool gCellFlag[hwcfg::kNumPhotocellPins];
static volatile uint32_t gCellMs[hwcfg::kNumPhotocellPins];
static volatile uint32_t gCellLastEdgeMs[hwcfg::kNumPhotocellPins];

static void IRAM_ATTR onButton() {
  uint32_t now = millis();
  if (now - gButtonLastEdgeMs < hwcfg::kButtonDebounceMs) return;
  gButtonLastEdgeMs = now;
  gButtonMs = now;
  gButtonFlag = true;
}

// DEBOUNCE ignores further edges on the same input for a while, so one
// beam break gives one trigger.
static void IRAM_ATTR onPhotocell(void* arg) {
  int index = (int)(intptr_t)arg;
  uint32_t now = millis();
  if (now - gCellLastEdgeMs[index] < cfg.debounceMs) return;
  gCellLastEdgeMs[index] = now;
  gCellMs[index] = now;
  gCellFlag[index] = true;
}

Role ioDetectRole(const uint8_t* mac, const uint8_t* masterMac, bool* jumperOnMaster) {
  pinMode(hwcfg::kSplitRolePin, INPUT_PULLUP);
  delay(5);  // let the pull-up settle
  bool jumper = digitalRead(hwcfg::kSplitRolePin) == LOW;
  *jumperOnMaster = false;
  if (macEquals(mac, masterMac)) {
    *jumperOnMaster = jumper;
    return Role::Finish;
  }
  return jumper ? Role::Split : Role::Start;
}

void ioInit() {
  pinMode(hwcfg::kButtonPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(hwcfg::kButtonPin), onButton, FALLING);
  for (int i = 0; i < hwcfg::kNumPhotocellPins; i++) {
    gCellFlag[i] = false;
    gCellLastEdgeMs[i] = 0;
    pinMode(hwcfg::kPhotocellPins[i], INPUT_PULLUP);
    attachInterruptArg(digitalPinToInterrupt(hwcfg::kPhotocellPins[i]), onPhotocell,
                       (void*)(intptr_t)i, FALLING);
  }
  char pins[64];
  int used = 0;
  for (int i = 0; i < hwcfg::kNumPhotocellPins && used < (int)sizeof(pins); i++) {
    used += snprintf(pins + used, sizeof(pins) - used, i == 0 ? "%u" : ", %u",
                     hwcfg::kPhotocellPins[i]);
  }
  logMsg(LogCat::System, "Photocell inputs (falling edge): GPIO %s", pins);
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
  for (int i = 0; i < hwcfg::kNumPhotocellPins; i++) {
    if (!gCellFlag[i]) continue;
    noInterrupts();
    event->localMs = gCellMs[i];
    gCellFlag[i] = false;
    interrupts();
    event->pin = hwcfg::kPhotocellPins[i];
    event->isButton = false;
    return true;
  }
  return false;
}
