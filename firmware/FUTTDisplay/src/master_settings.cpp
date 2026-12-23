#include "master_settings.h"

#include <Preferences.h>
#include <stdlib.h>

struct SettingDef {
  const char* name;
  SettingKind kind;
  const char* defaultValue;
  const char* group;
  const char* choices;
};

#define G_MATCH "Matching and results"
#define G_BEACON "Tags (BLE)"
#define G_RADIO "Radio (LoRa) and network"
#define G_CROSS "Crossings and photocells"
#define G_DIAG "Diagnostics"
#define G_CAP "Table sizes"
#define G_PARA "Paraslalom"
#define G_SPEED "Speed"
#define G_INPUT "Trigger inputs"
#define INPUT_CHOICES "OFF|CELL|CELLRISE|BUTTON"

static const SettingKind I = SettingKind::Integer;
static const SettingKind F = SettingKind::Decimal;
static const SettingKind C = SettingKind::Choice;

static const SettingDef kSettings[] = {
    {"MODE", C, "HYBRID", G_MATCH, "STRICT|HYBRID|NOCHIP"},
    {"MINTIME", I, "10000", G_MATCH, ""},
    {"NORMTIME", I, "120000", G_MATCH, ""},
    {"RESULTMULT", F, "5.00", G_MATCH, ""},
    {"GUESSMULT", F, "3.00", G_MATCH, ""},
    {"SPLITLIVE", C, "1", G_MATCH, "0|1"},
    {"SHOWDIFF", C, "1", G_MATCH, "0|1"},
    {"CONSENSUSLABEL", C, "1", G_MATCH, "0|1"},

    {"BEACONTIMEOUT", I, "5000", G_BEACON, ""},
    {"CROSSWINDOW", I, "3000", G_BEACON, ""},
    {"CONFMARGIN", I, "5", G_BEACON, ""},
    {"STARTRSSIMIN", I, "-80", G_BEACON, ""},
    {"SPLITRSSIMIN", I, "-70", G_BEACON, ""},
    {"FINISHRSSIMIN", I, "-90", G_BEACON, ""},
    {"RSSIALPHA", F, "0.30", G_BEACON, ""},

    {"TXPOWER", I, "17", G_RADIO, ""},
    {"PEERTIMEOUT", I, "90000", G_RADIO, ""},
    {"ACKTIMEOUT", I, "2000", G_RADIO, ""},
    {"ACKJITTER", I, "500", G_RADIO, ""},
    {"MAXRETRIES", I, "3", G_RADIO, ""},
    {"SYNCINTERVAL", I, "60000", G_RADIO, ""},
    {"SPLITACKDELAY", I, "150", G_RADIO, ""},

    {"DEBOUNCE", I, "200", G_CROSS, ""},
    {"REARM", I, "500", G_CROSS, ""},
    {"STARTBOUNCE", I, "2000", G_CROSS, ""},
    {"IDENTWAIT", I, "3000", G_CROSS, ""},
    {"STARTIN", C, "0", G_CROSS, "0|2|3|4|5|6|7|38|39|40"},
    {"DNFSUSPECT", I, "180000", G_CROSS, ""},
    {"ORPHANDEBOUNCE", I, "2000", G_CROSS, ""},
    {"EXPECTEDMAXAGE", I, "600000", G_CROSS, ""},

    {"LOOPWARN", I, "500", G_DIAG, ""},
    {"HEAPLOG", I, "10000", G_DIAG, ""},
    {"DISPLAYMIN", I, "1000", G_DIAG, ""},
    {"PRUNEBEACON", I, "300", G_DIAG, ""},
    {"PRUNEEXPECTED", I, "1000", G_DIAG, ""},
    {"SUPERDEBUGTIMEOUT", I, "600000", G_DIAG, ""},
    {"SUPERDEBUGPEERWAIT", I, "5000", G_DIAG, ""},

    {"MAXBEACONS", I, "20", G_CAP, ""},
    {"MAXPEERS", I, "8", G_CAP, ""},
    {"MAXEXPECTEDRACERS", I, "5", G_CAP, ""},
    {"MAXRESULTS", I, "40", G_CAP, ""},
    {"MAXPERSONALBESTS", I, "30", G_CAP, ""},

    {"TIMINGMODE", C, "STANDARD", G_PARA, "STANDARD|PARASLALOM|SPEED"},
    {"PARADNFMS", I, "500", G_PARA, ""},
    {"PARACOOLDOWN", I, "10000", G_PARA, ""},
    {"PARALANEA", C, "5", G_PARA, "2|3|4|5|6|7|38|39|40"},
    {"PARALANEB", C, "7", G_PARA, "2|3|4|5|6|7|38|39|40"},

    {"SPEEDGATE1", C, "5", G_SPEED, "2|3|4|5|6|7|38|39|40"},
    {"SPEEDGATE2", C, "7", G_SPEED, "2|3|4|5|6|7|38|39|40"},
    {"SPEEDDIST", I, "20", G_SPEED, ""},
    {"SPEEDTIMEOUT", I, "10000", G_SPEED, ""},
    {"SPEEDCOOLDOWN", I, "2000", G_SPEED, ""},

    {"IN2", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN3", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN4", C, "OFF", G_INPUT, INPUT_CHOICES},
    {"IN5", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN6", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN7", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN38", C, "CELL", G_INPUT, INPUT_CHOICES},
    {"IN39", C, "BUTTON", G_INPUT, INPUT_CHOICES},
    {"IN40", C, "BUTTON", G_INPUT, INPUT_CHOICES},
};

static const int kCount = (int)(sizeof(kSettings) / sizeof(kSettings[0]));

static String gValues[kCount];
static bool gAckFailed[kCount];
static String gAckMessage[kCount];

static const char* kNamespace = "mastercfg";

int msCount() {
  return kCount;
}
const char* msName(int i) {
  return kSettings[i].name;
}
const char* msGroup(int i) {
  return kSettings[i].group;
}
SettingKind msKind(int i) {
  return kSettings[i].kind;
}
const char* msChoices(int i) {
  return kSettings[i].choices;
}
const String& msValue(int i) {
  return gValues[i];
}

int msIndex(const String& name) {
  for (int i = 0; i < kCount; i++) {
    if (name == kSettings[i].name) return i;
  }
  return -1;
}

// NVS keys are limited to 15 characters.
static String nvsKey(int i) {
  String key = kSettings[i].name;
  return key.length() > 15 ? key.substring(0, 15) : key;
}

String msNormalize(int i, const String& raw) {
  String v = raw;
  v.trim();
  switch (kSettings[i].kind) {
    case SettingKind::Decimal: {
      char* end = nullptr;
      double d = strtod(v.c_str(), &end);
      if (v.length() == 0 || end == nullptr || *end != '\0') return v;  // the master rejects it
      char buf[24];
      snprintf(buf, sizeof(buf), "%.2f", d);
      return String(buf);
    }
    case SettingKind::Choice:
      v.toUpperCase();
      return v;
    case SettingKind::Integer:
      return v;  // passed as typed; the master checks it strictly
  }
  return v;
}

String msStore(int i, const String& raw) {
  gValues[i] = msNormalize(i, raw);
  Preferences prefs;
  prefs.begin(kNamespace, false);
  prefs.putString(nvsKey(i).c_str(), gValues[i]);
  prefs.end();
  return gValues[i];
}

void msSetAck(int i, bool ok, const String& message) {
  gAckFailed[i] = !ok;
  gAckMessage[i] = message;
}

bool msAckFailed(int i) {
  return gAckFailed[i];
}

const String& msAckMessage(int i) {
  return gAckMessage[i];
}

void msLoad() {
  Preferences prefs;
  prefs.begin(kNamespace, true);
  for (int i = 0; i < kCount; i++) {
    gValues[i] = prefs.getString(nvsKey(i).c_str(), kSettings[i].defaultValue);
    gAckFailed[i] = false;
    gAckMessage[i] = "";
  }
  prefs.end();
}
