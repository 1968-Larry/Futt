#include "unit_setup.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFiManager.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "../hw_config.h"
#include "board.h"
#include "civil_time.h"
#include "device.h"
#include "logging.h"
#include "protocol.h"
#include "rtc.h"
#include "text_format.h"

static const char* kNamespace = "futtunit";
static const char* kKeyRole = "role";
static const char* kKeyMaster = "master";    // set in the portal
static const char* kKeyLearned = "learned";  // heard in a time sync
static const char* kKeyPassword = "syspw";
static const size_t kMaxPassword = 32;

static RoleChoice gChoice = RoleChoice::Auto;
static char gMasterSet[13] = "";
static char gMasterLearned[13] = "";
static char gPassword[kMaxPassword + 1] = "";

static void readId(Preferences& prefs, const char* key, char* out) {
  String text = prefs.getString(key, "");
  uint8_t mac[6];
  if (text.length() == 12 && macFromStr(text.c_str(), mac)) {
    macToStr(mac, out);  // normalized upper case
  } else {
    out[0] = '\0';
  }
}

void unitSetupLoad() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return;  // nothing saved yet
  int32_t raw = prefs.getInt(kKeyRole, (int32_t)RoleChoice::Auto);
  gChoice = (raw >= 0 && raw <= (int32_t)RoleChoice::Split) ? (RoleChoice)raw : RoleChoice::Auto;
  readId(prefs, kKeyMaster, gMasterSet);
  readId(prefs, kKeyLearned, gMasterLearned);
  copyText(gPassword, sizeof(gPassword), prefs.getString(kKeyPassword, "").c_str());
  prefs.end();
}

RoleChoice unitSetupRoleChoice() {
  return gChoice;
}

const char* unitSetupSystemPassword() {
  return gPassword[0] != '\0' ? gPassword : kDefaultSystemPassword;
}

bool unitSetupHasOwnPassword() {
  return gPassword[0] != '\0';
}

bool unitSetupMasterId(uint8_t* mac) {
  if (gMasterSet[0] != '\0') return macFromStr(gMasterSet, mac);
  if (gMasterLearned[0] != '\0') return macFromStr(gMasterLearned, mac);
  return false;
}

bool unitSetupMasterIsLearned() {
  return gMasterSet[0] == '\0' && gMasterLearned[0] != '\0';
}

void unitSetupLearnMaster(const uint8_t* mac) {
  macToStr(mac, gMasterLearned);
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putString(kKeyLearned, gMasterLearned);
  prefs.end();
}

// ---------- Portal ----------

static void showLines(const char* l0, const char* l1, const char* l2, const char* l3,
                      const char* l4) {
  const char* lines[5] = {l0, l1, l2, l3, l4};
  static const int16_t kRowY[5] = {0, 12, 24, 36, 50};
  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  for (int i = 0; i < 5; i++) oled.drawString(0, kRowY[i], lines[i]);
  oled.display();
}

// Checks and stores what was entered. False (nothing stored) on bad input.
static bool saveFromPortal(const char* roleText, const char* masterText, const char* password,
                           char* err, size_t errLen) {
  RoleChoice choice;
  if (!parseRoleChoice(roleText, &choice)) {
    snprintf(err, errLen, "Bad role: %s", roleText);
    return false;
  }
  char master[13] = "";
  while (*masterText == ' ') masterText++;
  if (*masterText != '\0') {
    uint8_t mac[6];
    if (strlen(masterText) != 12 || !macFromStr(masterText, mac)) {
      snprintf(err, errLen, "Bad master ID: %s", masterText);
      return false;
    }
    macToStr(mac, master);
  }
  if (strlen(password) > kMaxPassword) {
    snprintf(err, errLen, "Password over %u chars", (unsigned)kMaxPassword);
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    snprintf(err, errLen, "Flash storage failed");
    return false;
  }
  prefs.putInt(kKeyRole, (int32_t)choice);
  prefs.putString(kKeyMaster, master);
  prefs.putString(kKeyLearned, "");  // a new master is learned again
  prefs.putString(kKeyPassword, password);
  prefs.end();
  frameSetPassword(password[0] != '\0' ? password : kDefaultSystemPassword);
  logMsg(LogCat::System, "Setup saved: role %s, master %s, system key %04X%s",
         roleChoiceName(choice), master[0] != '\0' ? master : "learned from the first time sync",
         frameKeyFingerprint(), password[0] != '\0' ? "" : " (default password)");
  return true;
}

static void runPortal() {
  char apName[24];
  snprintf(apName, sizeof(apName), "FUTT-Setup-%s", gDevice.id + 8);
  char wifiLine[32];
  snprintf(wifiLine, sizeof(wifiLine), "WiFi: %s", apName);
  char idLine[24];
  snprintf(idLine, sizeof(idLine), "ID: %s", gDevice.id);
  showLines("SETUP MODE", wifiLine, "Open 192.168.4.1", "Setup > Save", idLine);
  logMsg(LogCat::System, "Setup portal: join WiFi %s and open http://192.168.4.1", apName);

  char info[420];
  snprintf(info, sizeof(info),
           "<p>Unit ID <b>%s</b>, system key <b>%04X</b>.</p><p>Role: AUTO, MASTER, START or "
           "SPLIT. Master ID: the master's ID (12 hex characters), or empty to learn it from the "
           "master. System password: the same on every unit of this system (up to %u "
           "characters, empty = default); units with another password are ignored. All units "
           "with the same password show the same system key.</p>",
           gDevice.id, frameKeyFingerprint(), (unsigned)kMaxPassword);
  WiFiManagerParameter infoParam(info);
  WiFiManagerParameter roleParam("role", "Role", roleChoiceName(gChoice), 7);
  WiFiManagerParameter masterParam("master", "Master ID", gMasterSet, 12);
  WiFiManagerParameter passwordParam("syspw", "System password", gPassword, (int)kMaxPassword);

  // DS3231 present: offer to set it from the phone's clock. The script
  // keeps the field at the browser's UTC time and refreshes it on Save;
  // clearing the field leaves the clock alone.
  rtcInit();
  WiFiManagerParameter clockParam("clock", "Clock (UTC, from this phone; empty = leave as is)", "",
                                  20);
  WiFiManagerParameter clockScript(
      "<script>(function(){function t(){var c=document.getElementById('clock');"
      "if(c&&c.dataset.off!=='1')c.value=new Date().toISOString().slice(0,19)+'Z';}"
      "document.addEventListener('DOMContentLoaded',function(){var c=document.getElementById("
      "'clock');if(!c)return;c.addEventListener('input',function(){c.dataset.off='1';});t();"
      "setInterval(t,1000);var f=c.form;if(f)f.addEventListener('submit',t);});})();</script>");

  WiFiManager wm;
  wm.addParameter(&infoParam);
  wm.addParameter(&roleParam);
  wm.addParameter(&masterParam);
  wm.addParameter(&passwordParam);
  if (rtcPresent()) {
    wm.addParameter(&clockParam);
    wm.addParameter(&clockScript);
  }
  bool saved = false;
  wm.setSaveParamsCallback([&saved]() { saved = true; });
  std::vector<const char*> menu = {"param", "info", "exit"};
  wm.setMenu(menu);
  wm.setTitle("FUTT setup");
  wm.setConfigPortalBlocking(false);
  wm.startConfigPortal(apName);

  uint32_t startMs = millis();
  while (true) {
    wm.process();
    if (saved) {
      saved = false;
      char err[48];
      const char* clockText = rtcPresent() ? clockParam.getValue() : "";
      uint32_t clockEpoch = 0;
      bool setClock = clockText[0] != '\0';
      if (setClock && !parseIsoUtc(clockText, &clockEpoch)) {
        snprintf(err, sizeof(err), "Bad clock: %s", clockText);
      } else if (saveFromPortal(roleParam.getValue(), masterParam.getValue(),
                                passwordParam.getValue(), err, sizeof(err))) {
        if (setClock) {
          if (rtcSet(clockEpoch)) {
            logMsg(LogCat::Clock, "Clock set from the setup page: %s", clockText);
          } else {
            logMsg(LogCat::Clock, "ERROR: setting the clock failed");
          }
        }
        showLines("SETUP SAVED", "", "Restarting...", "", idLine);
        delay(1500);  // let the page answer first
        hwRestart();
      }
      logMsg(LogCat::System, "Setup not saved: %s", err);
      showLines("SETUP MODE", wifiLine, "Open 192.168.4.1", err, idLine);
    }
    if (!wm.getConfigPortalActive() ||
        (uint32_t)(millis() - startMs) >= hwcfg::kSetupPortalTimeoutMs) {
      logMsg(LogCat::System, "Setup portal closed - restarting unchanged");
      hwRestart();
    }
    delay(10);
  }
}

void unitSetupBootWindow() {
  pinMode(hwcfg::kButtonPin, INPUT_PULLUP);
  char roleLine[32];
  snprintf(roleLine, sizeof(roleLine), "Role setting: %s", roleChoiceName(gChoice));
  char keyLine[32];
  snprintf(keyLine, sizeof(keyLine), "System key: %04X%s", frameKeyFingerprint(),
           unitSetupHasOwnPassword() ? "" : " (default)");
  showLines("FUTT", "Press PRG for setup", "", roleLine, keyLine);

  int lowCount = 0;
  for (uint32_t waited = 0; waited < hwcfg::kSetupWindowMs; waited += 20) {
    lowCount = digitalRead(hwcfg::kButtonPin) == LOW ? lowCount + 1 : 0;
    if (lowCount >= 3) runPortal();  // never returns
    delay(20);
  }
  oled.clear();
  oled.display();
}
