#include "menu.h"

#include "../display_config.h"
#include "local_settings.h"
#include "logbuf.h"
#include "master_link.h"
#include "master_settings.h"
#include "net.h"
#include "panel.h"

static const uint32_t kIdleCloseMs = 30000;
static const uint32_t kMessageMs = 3000;
static const int kFastAfterRepeats = 10;  // held this many repeats: 10x steps

enum class ItemType : uint8_t { Clients, Course, Inputs, Wifi, Firmware, Setting, RunTime };

// Which timing modes an item is shown in.
static const uint8_t kStd = 1;
static const uint8_t kPara = 2;
static const uint8_t kSpeed = 4;
static const uint8_t kAll = kStd | kPara | kSpeed;

struct MenuItem {
  ItemType type;
  const char* label;    // at most 10 characters ("10/11 " goes before it)
  const char* setting;  // master setting name for ItemType::Setting
  uint8_t modes;
  uint32_t divisor;  // raw value / divisor is shown (1000: ms as s)
  uint8_t decimals;
  uint32_t step;  // raw units per press
  const char* unit;
};

static const MenuItem kItems[] = {
    {ItemType::Clients, "Clients", nullptr, kAll, 0, 0, 0, ""},
    {ItemType::Course, "Timing", nullptr, kAll, 0, 0, 0, ""},
    {ItemType::Inputs, "Inputs", nullptr, kAll, 0, 0, 0, ""},
    {ItemType::Wifi, "WiFi", nullptr, kAll, 0, 0, 0, ""},
    {ItemType::Firmware, "Firmware", nullptr, kAll, 0, 0, 0, ""},
    {ItemType::Setting, "Time mode", "TIMINGMODE", kAll, 0, 0, 0, ""},
    {ItemType::Setting, "Match mode", "MODE", kStd, 0, 0, 0, ""},
    {ItemType::Setting, "Start in", "STARTIN", kStd | kPara, 0, 0, 0, ""},
    {ItemType::Setting, "Min time", "MINTIME", kStd, 1000, 0, 1000, "s"},
    {ItemType::Setting, "Norm time", "NORMTIME", kStd, 1000, 0, 1000, "s"},
    {ItemType::Setting, "Max course", "EXPECTEDMAXAGE", kStd, 1000, 0, 10000, "s"},
    {ItemType::RunTime, "Run time", nullptr, kStd, 0, 0, 0, ""},  // the display's own
    {ItemType::Setting, "Lane A", "PARALANEA", kPara, 0, 0, 0, ""},
    {ItemType::Setting, "Lane B", "PARALANEB", kPara, 0, 0, 0, ""},
    {ItemType::Setting, "Max gap", "PARADNFMS", kPara, 1000, 1, 100, "s"},
    {ItemType::Setting, "Cooldown", "PARACOOLDOWN", kPara, 1000, 0, 1000, "s"},
    {ItemType::Setting, "Gate 1", "SPEEDGATE1", kSpeed, 0, 0, 0, ""},
    {ItemType::Setting, "Gate 2", "SPEEDGATE2", kSpeed, 0, 0, 0, ""},
    {ItemType::Setting, "Gate dist", "SPEEDDIST", kSpeed, 10, 1, 1, "m"},
    {ItemType::Setting, "Timeout", "SPEEDTIMEOUT", kSpeed, 1000, 0, 1000, "s"},
    {ItemType::Setting, "Cooldown", "SPEEDCOOLDOWN", kSpeed, 1000, 1, 500, "s"},
};
static const int kItemCount = sizeof(kItems) / sizeof(kItems[0]);

static bool gOpen = false;
static int gItem = 0;
static String gPending;  // edited raw value; empty = none
static int gRepeats = 0;
static uint32_t gLastActivityMs = 0;
static String gInputs = "-";
static String gMessage;
static bool gMessageBad = false;
static uint32_t gMessageUntilMs = 0;
static int gSavingIndex = -1;

static uint8_t currentModeBit() {
  int idx = msIndex("TIMINGMODE");
  String mode = idx >= 0 ? msValue(idx) : String("STANDARD");
  if (mode == "PARASLALOM") return kPara;
  if (mode == "SPEED") return kSpeed;
  return kStd;
}

static bool visible(int item) {
  const MenuItem& it = kItems[item];
  if ((it.modes & currentModeBit()) == 0) return false;
  return it.type != ItemType::Setting || msIndex(it.setting) >= 0;
}

static int visibleCount() {
  int n = 0;
  for (int i = 0; i < kItemCount; i++) {
    if (visible(i)) n++;
  }
  return n;
}

static int visiblePosition(int item) {
  int n = 0;
  for (int i = 0; i < item; i++) {
    if (visible(i)) n++;
  }
  return n + 1;
}

static void step(int direction) {
  int i = gItem;
  for (int tries = 0; tries < kItemCount; tries++) {
    i = (i + direction + kItemCount) % kItemCount;
    if (visible(i)) break;
  }
  gItem = i;
  gPending = "";
  gRepeats = 0;
  gMessage = "";
  if (kItems[gItem].type == ItemType::Clients) linkRequestPeers();
}

static String settingValue(const MenuItem& it) {
  if (it.type == ItemType::RunTime) {
    return gPending.length() > 0 ? gPending : String(gLocal.showRunning ? "ON" : "OFF");
  }
  int idx = msIndex(it.setting);
  if (idx < 0) return "";
  return gPending.length() > 0 ? gPending : msValue(idx);
}

// Inputs are shown by the socket they are wired to on the box (the
// timing PCB's default wiring) and only those are offered in the menu; the
// web page still offers every input GPIO.
struct InputName {
  const char* gpio;
  const char* name;
};
static const InputName kInputNames[] = {
    {"7", "ALGE 1"}, {"6", "ALGE 2"}, {"5", "ALGE 3"}, {"3", "Omron 1"}, {"2", "Omron 2"},
};
static const char* const kInputOptions = "7|6|5|3|2";
static const char* const kStartOptions = "0|7|6|5|3|2";

static bool isInputSetting(const MenuItem& it) {
  return strcmp(it.setting, "STARTIN") == 0 || strncmp(it.setting, "PARALANE", 8) == 0 ||
         strncmp(it.setting, "SPEEDGATE", 9) == 0;
}

static String inputName(const String& raw) {
  if (raw == "0") return "LoRa (START)";
  for (const InputName& n : kInputNames) {
    if (raw == n.gpio) return n.name;
  }
  return "GPIO" + raw;
}

static String formatValue(const MenuItem& it, const String& raw) {
  if (it.type == ItemType::RunTime) return raw;
  if (isInputSetting(it)) return inputName(raw);
  if (it.divisor == 0) return raw;
  double v = (double)raw.toInt() / (double)it.divisor;
  return String(v, (unsigned int)it.decimals) + " " + it.unit;
}

static void change(int direction) {
  const MenuItem& it = kItems[gItem];
  if (it.type == ItemType::RunTime) {
    // Two choices: either there is a change waiting or there is not.
    gPending = gPending.length() > 0 ? "" : (gLocal.showRunning ? "OFF" : "ON");
    gMessage = "";
    return;
  }
  int idx = msIndex(it.setting);
  if (idx < 0) return;
  String current = settingValue(it);
  String next;
  if (msKind(idx) == SettingKind::Choice) {
    String choices = msChoices(idx);
    if (isInputSetting(it)) {
      choices = strcmp(it.setting, "STARTIN") == 0 ? kStartOptions : kInputOptions;
    }
    int count = 1;
    for (unsigned i = 0; i < choices.length(); i++) {
      if (choices[i] == '|') count++;
    }
    int pos = 0;
    int start = 0;
    String opts[16];
    for (int k = 0; k < count && k < 16; k++) {
      int bar = choices.indexOf('|', start);
      opts[k] = bar < 0 ? choices.substring(start) : choices.substring(start, bar);
      if (opts[k] == current) pos = k;
      start = bar + 1;
    }
    if (count > 16) count = 16;
    next = opts[(pos + direction + count) % count];
  } else {
    long stepRaw = (long)it.step * (gRepeats >= kFastAfterRepeats ? 10 : 1);
    long v = current.toInt() + direction * stepRaw;
    if (v < 0) v = 0;
    next = String(v);
  }
  gPending = next == msValue(idx) ? String("") : next;
  gMessage = "";
}

static void save(uint32_t nowMs) {
  const MenuItem& it = kItems[gItem];
  if (it.type == ItemType::RunTime) {
    gLocal.showRunning = gPending == "ON";
    localSettingsSave();
    logLine("MENU", "Running time " + gPending);
    gPending = "";
    gMessage = "Saved";
    gMessageBad = false;
    gMessageUntilMs = nowMs + kMessageMs;
    return;
  }
  int idx = msIndex(it.setting);
  if (idx < 0) return;
  String value = msNormalize(idx, gPending);
  logLine("MENU", String(it.setting) + ": " + msValue(idx) + " -> " + value);
  msStore(idx, value);
  linkSendSetting(idx);
  gPending = "";
  gSavingIndex = idx;
  gMessage = "Sending...";
  gMessageBad = false;
  gMessageUntilMs = nowMs + kMessageMs;
}

static void closeMenu(bool tellMaster, const char* why) {
  if (!gOpen) return;
  gOpen = false;
  gPending = "";
  gSavingIndex = -1;
  if (tellMaster) linkSendAction("MENU", 0);
  logLine("MENU", String("Closed (") + why + ")");
  panelHideMenu();
}

static void render(uint32_t nowMs) {
  String lines[kMenuLines];
  MenuColor colors[kMenuLines] = {MenuColor::Title, MenuColor::Text, MenuColor::Text,
                                  MenuColor::Text, MenuColor::Hint};
  const MenuItem& it = kItems[gItem];
  lines[0] = String(visiblePosition(gItem)) + "/" + String(visibleCount()) + " " + it.label;

  switch (it.type) {
    case ItemType::Clients: {
      int n = linkPeerCount();
      int online = 0;
      for (int i = 0; i < n; i++) {
        if (linkPeer(i).online) online++;
      }
      lines[1] = String(online) + " of " + String(n) + " online";
      for (int i = 0; i < n && i < 2; i++) {
        const PeerRow& p = linkPeer(i);
        lines[2 + i] = p.role + " " + (p.online ? "ON" : "OFF");
        if (p.batteryMv > 0) lines[2 + i] += " " + String(batteryPercent(p.batteryMv)) + "%";
        bool low = p.batteryMv > 0 && p.batteryMv < dcfg::kBatteryLowMv;
        colors[2 + i] = p.online && !low ? MenuColor::Value : MenuColor::Bad;
      }
      if (n == 0) lines[2] = "none known";
      lines[4] = "SEL next  -/+ go";
      break;
    }
    case ItemType::Course: {
      int tm = msIndex("TIMINGMODE");
      int mm = msIndex("MODE");
      int si = msIndex("STARTIN");
      uint8_t mode = currentModeBit();
      lines[1] = tm >= 0 ? msValue(tm) : String("?");
      colors[1] = MenuColor::Value;
      String start =
          si >= 0 && msValue(si) != "0" ? "Start " + inputName(msValue(si)) : String("Start LoRa");
      if (mode == kStd) {
        lines[2] = "Match " + (mm >= 0 ? msValue(mm) : String("?"));
        lines[3] = "On course " + String(linkRacersOnCourse());
        lines[4] = start;
        colors[4] = MenuColor::Text;
      } else if (mode == kPara) {
        lines[2] = start;
        lines[4] = "SEL next  -/+ go";
      } else {
        lines[4] = "SEL next  -/+ go";
      }
      break;
    }
    case ItemType::Inputs:
      lines[1] = "Active (live):";
      lines[2] = gInputs == "-" ? String("none") : gInputs;
      lines[2].replace(",", " ");
      colors[2] = gInputs == "-" ? MenuColor::Text : MenuColor::Value;
      lines[4] = "SEL next  -/+ go";
      break;
    case ItemType::Wifi:
      lines[1] = netConnected() ? "Connected" : String("AP ") + dcfg::kApName;
      colors[1] = netConnected() ? MenuColor::Value : MenuColor::Pending;
      lines[2] = netAddress();
      lines[4] = "SEL next  -/+ go";
      break;
    case ItemType::Firmware:
      lines[1] = "Master " + (linkMasterVersion().length() > 0 ? linkMasterVersion() : String("?"));
      lines[2] = "Display " DISPLAY_FW_VERSION;
      lines[4] = "SEL next  -/+ go";
      break;
    case ItemType::Setting:
    case ItemType::RunTime: {
      bool pending = gPending.length() > 0;
      lines[1] = String("> ") + formatValue(it, settingValue(it));
      colors[1] = pending ? MenuColor::Pending : MenuColor::Value;
      if (gMessage.length() > 0 && (int32_t)(nowMs - gMessageUntilMs) < 0) {
        lines[2] = gMessage;
        colors[2] = gMessageBad ? MenuColor::Bad : MenuColor::Good;
      }
      lines[3] = pending ? "hold SEL: save" : "-/+ change";
      lines[4] = pending ? "SEL: undo, next" : "hold SEL: close";
      break;
    }
  }
  for (String& l : lines) {
    if (l.length() > 16) l = l.substring(0, 16);
  }
  panelShowMenu(lines, colors, kMenuLines);
}

void menuOnOpen() {
  gOpen = true;
  gItem = 0;
  gPending = "";
  gMessage = "";
  gSavingIndex = -1;
  gLastActivityMs = millis();
  linkRequestPeers();
  logLine("MENU", "Opened");
  render(millis());
}

void menuOnClose() {
  closeMenu(false, "by the master");
}

void menuOnButton(const String& role, const String& action) {
  if (!gOpen) return;
  uint32_t now = millis();
  gLastActivityMs = now;
  bool isSetting =
      kItems[gItem].type == ItemType::Setting || kItems[gItem].type == ItemType::RunTime;
  if (role == "SEL") {
    if (action == "SHORT") {
      step(1);
    } else if (action == "LONG") {
      if (isSetting && gPending.length() > 0) {
        save(now);
      } else {
        closeMenu(true, "hold SEL");
        return;
      }
    }
  } else if (role == "MINUS" || role == "PLUS") {
    int dir = role == "PLUS" ? 1 : -1;
    if (action == "REPEAT") {
      gRepeats++;
    } else {
      gRepeats = 0;
    }
    if (isSetting) {
      change(dir);
    } else if (action != "REPEAT") {
      step(dir);
    }
  }
  render(now);
}

void menuOnInputs(const String& list) {
  gInputs = list;
  if (gOpen && kItems[gItem].type == ItemType::Inputs) render(millis());
}

void menuOnAck(int settingIndex, bool ok, const String& message) {
  if (!gOpen || settingIndex != gSavingIndex) return;
  gSavingIndex = -1;
  gMessage = ok ? String("Saved") : "ERR " + message;
  gMessageBad = !ok;
  gMessageUntilMs = millis() + kMessageMs;
  render(millis());
}

void menuTick(uint32_t nowMs) {
  if (!gOpen) return;
  if (nowMs - gLastActivityMs >= kIdleCloseMs) {
    closeMenu(true, "30 s without a button press");
    return;
  }
  render(nowMs);  // cheap: the panel only redraws when a line changed
}

bool menuIsOpen() {
  return gOpen;
}
