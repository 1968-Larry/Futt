#include "menu_buttons.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../hw_config.h"
#include "display_link.h"
#include "logging.h"
#include "settings_table.h"

static const uint32_t kLongSelMs = 1000;  // SEL held this long: open / LONG
static const uint32_t kLongStepMs = 500;  // MINUS/PLUS held this long: LONG
static const uint32_t kRepeatMs = 150;    // then REPEAT this often
static const uint32_t kReleaseMs = 30;    // released = high this long
static const uint32_t kIdleCloseMs = 60000;
static const uint32_t kInputsPollMs = 200;
static const uint32_t kJustClosedMs = 1500;

typedef MenuButton BtnRole;

struct BtnState {
  uint8_t pin;
  bool down;
  bool longSent;
  bool done;  // already acted on when it went down
  bool highSeen;
  uint32_t pressMs;
  uint32_t highSinceMs;
  uint32_t nextRepeatMs;
};

static const int kMaxButtons = 1 + hwcfg::kNumInputPins;
static BtnState gBtn[kMaxButtons];
static int gBtnCount = 0;

static ButtonTriggerFn gTrigger = nullptr;
static bool gOpen = false;
static bool gEverClosed = false;
static uint32_t gClosedMs = 0;
static uint32_t gLastActivityMs = 0;
static uint32_t gNextInputsMs = 0;
static char gLastInputs[64];

static BtnRole roleOf(uint8_t pin) {
  if (pin == hwcfg::kButtonPin) return BtnRole::Sel;
  int n = 0;
  for (int i = 0; i < hwcfg::kNumInputPins; i++) {
    if (cfg.inputUse[i] != InputUse::Button) continue;
    if (hwcfg::kInputPins[i] == pin) {
      if (n == 0) return BtnRole::Minus;
      if (n == 1) return BtnRole::Plus;
      return BtnRole::None;
    }
    n++;
  }
  return BtnRole::None;
}

MenuButton menuButtonRole(uint8_t pin) {
  return roleOf(pin);
}

static const char* roleName(BtnRole role) {
  switch (role) {
    case BtnRole::Sel:
      return "SEL";
    case BtnRole::Minus:
      return "MINUS";
    case BtnRole::Plus:
      return "PLUS";
    default:
      return "";
  }
}

static BtnState* stateFor(uint8_t pin) {
  for (int i = 0; i < gBtnCount; i++) {
    if (gBtn[i].pin == pin) return &gBtn[i];
  }
  if (gBtnCount >= kMaxButtons) return nullptr;
  BtnState* s = &gBtn[gBtnCount++];
  memset(s, 0, sizeof(*s));
  s->pin = pin;
  return s;
}

static void open(uint32_t nowMs) {
  gOpen = true;
  gLastActivityMs = nowMs;
  gLastInputs[0] = '\0';
  gNextInputsMs = nowMs;
  displaySendMenu(true);
  logMsg(LogCat::Display, "Menu opened (long press on PRG)");
}

static void close(bool tellDisplay, const char* why) {
  if (!gOpen) return;
  gOpen = false;
  gEverClosed = true;
  gClosedMs = millis();
  if (tellDisplay) displaySendMenu(false);
  logMsg(LogCat::Display, "Menu closed (%s)", why);
}

static void sendButton(BtnRole role, const char* action, uint32_t nowMs) {
  gLastActivityMs = nowMs;
  displaySendButton(roleName(role), action);
}

static void onShort(const BtnState& s, uint32_t nowMs) {
  BtnRole role = roleOf(s.pin);
  if (gOpen) {
    if (role != BtnRole::None) sendButton(role, "SHORT", nowMs);
    return;
  }
  if (gTrigger != nullptr) gTrigger(s.pin, s.pressMs);
}

static void onLong(const BtnState& s, uint32_t nowMs) {
  BtnRole role = roleOf(s.pin);
  if (role == BtnRole::Sel) {
    if (gOpen) {
      sendButton(role, "LONG", nowMs);
    } else {
      open(nowMs);
    }
    return;
  }
  if (gOpen && role != BtnRole::None) sendButton(role, "LONG", nowMs);
}

void menuButtonsInit(ButtonTriggerFn onTrigger) {
  gTrigger = onTrigger;
}

void menuButtonsOnPress(uint8_t pin, uint32_t pressLocalMs) {
  BtnState* s = stateFor(pin);
  if (s == nullptr || s->down) return;
  s->down = true;
  s->longSent = false;
  s->highSeen = false;
  s->pressMs = pressLocalMs;
  // Only SEL has a long press while the menu is closed. The others have
  // nothing to wait for: act now, not at release.
  s->done = !gOpen && roleOf(pin) != BtnRole::Sel;
  if (s->done && gTrigger != nullptr) gTrigger(pin, pressLocalMs);
}

static void sendInputs(uint32_t nowMs) {
  if ((int32_t)(nowMs - gNextInputsMs) < 0) return;
  gNextInputsMs = nowMs + kInputsPollMs;
  char list[64] = "";
  int used = 0;
  for (int i = 0; i < hwcfg::kNumInputPins; i++) {
    if (cfg.inputUse[i] == InputUse::Off) continue;
    uint8_t pin = hwcfg::kInputPins[i];
    if (digitalRead(pin) != LOW) continue;
    used += snprintf(list + used, sizeof(list) - used, used == 0 ? "%u" : ",%u", pin);
    if (used >= (int)sizeof(list)) break;
  }
  if (list[0] == '\0') snprintf(list, sizeof(list), "-");
  if (strcmp(list, gLastInputs) == 0) return;
  snprintf(gLastInputs, sizeof(gLastInputs), "%s", list);
  displaySendInputs(list);
}

void menuButtonsTick(uint32_t nowMs) {
  for (int i = 0; i < gBtnCount; i++) {
    BtnState& s = gBtn[i];
    if (!s.down) continue;
    bool held = digitalRead(s.pin) == LOW;
    if (!held) {
      if (!s.highSeen) {
        s.highSeen = true;
        s.highSinceMs = nowMs;
      }
      if (nowMs - s.highSinceMs >= kReleaseMs) {
        s.down = false;
        if (!s.longSent && !s.done) onShort(s, nowMs);
      }
      continue;
    }
    s.highSeen = false;
    if (s.done) continue;
    BtnRole role = roleOf(s.pin);
    uint32_t heldMs = nowMs - s.pressMs;
    uint32_t longMs = role == BtnRole::Sel ? kLongSelMs : kLongStepMs;
    if (!s.longSent) {
      if (heldMs >= longMs) {
        s.longSent = true;
        s.nextRepeatMs = nowMs + kRepeatMs;
        onLong(s, nowMs);
      }
    } else if (gOpen && (role == BtnRole::Minus || role == BtnRole::Plus) &&
               (int32_t)(nowMs - s.nextRepeatMs) >= 0) {
      s.nextRepeatMs += kRepeatMs;
      sendButton(role, "REPEAT", nowMs);
    }
  }

  if (!gOpen) return;
  if (nowMs - gLastActivityMs >= kIdleCloseMs) {
    close(true, "no button pressed for a minute");
    return;
  }
  sendInputs(nowMs);
}

bool menuJustClosed(uint32_t nowMs) {
  return gEverClosed && nowMs - gClosedMs < kJustClosedMs;
}

bool menuIsOpen() {
  return gOpen;
}

void menuCloseFromDisplay() {
  close(false, "by the display");
}
