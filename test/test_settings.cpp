// Settings registry and table.

#include <stdio.h>

#include "settings.h"
#include "settings_table.h"
#include "test_hooks_stub.h"
#include "test_main.h"

// The CFG dump order the display has always received; new settings may
// only be appended after it.
static const char* const kDumpOrder[] = {
    "MODE",
    "MINTIME",
    "NORMTIME",
    "RESULTMULT",
    "GUESSMULT",
    "SPLITLIVE",
    "SHOWDIFF",
    "TXPOWER",
    "PEERTIMEOUT",
    "ACKTIMEOUT",
    "ACKJITTER",
    "MAXRETRIES",
    "SYNCINTERVAL",
    "DEBOUNCE",
    "BEACONTIMEOUT",
    "CROSSWINDOW",
    "CONFMARGIN",
    "STARTRSSIMIN",
    "SPLITRSSIMIN",
    "FINISHRSSIMIN",
    "SPLITACKDELAY",
    "DNFSUSPECT",
    "ORPHANDEBOUNCE",
    "STARTBOUNCE",
    "IDENTWAIT",
    "EXPECTEDMAXAGE",
    "RSSIALPHA",
    "LOOPWARN",
    "HEAPLOG",
    "DISPLAYMIN",
    "PRUNEBEACON",
    "PRUNEEXPECTED",
    "MAXBEACONS",
    "MAXPEERS",
    "MAXEXPECTEDRACERS",
    "MAXRESULTS",
    "MAXPERSONALBESTS",
    "TIMINGMODE",
    "PARADNFMS",
    "PARACOOLDOWN",
    "PARALANEA",
    "PARALANEB",
    "SPEEDGATE1",
    "SPEEDGATE2",
    "SPEEDDIST",
    "SPEEDTIMEOUT",
    "SPEEDCOOLDOWN",
    "SUPERDEBUGTIMEOUT",
    "SUPERDEBUGPEERWAIT",
    "CONSENSUSLABEL",
    "IN2",
    "IN3",
    "IN4",
    "IN5",
    "IN6",
    "IN7",
    "IN38",
    "IN39",
    "IN40",
    "STARTIN",
    "REARM",
};

static void reset() {
  settingsLoadDefaults();
  settingsSetChangeListener(nullptr);
  gHookLog.calls = 0;
  gHookLog.lastHook = 0;
  gHookLog.failNext = false;
}

static const char* current(const char* name) {
  static char buf[32];
  const SettingDef* def = settingFind(name);
  if (def == nullptr) return "<missing>";
  settingFormatCurrent(*def, buf, sizeof(buf));
  return buf;
}

TEST(table_order_and_unique_ids) {
  int listed = 0;
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    CHECK(def.wireId != 0);
    for (int j = i + 1; j < settingCount(); j++) {
      CHECK(def.wireId != settingAt(j).wireId);
      CHECK(strcmp(def.name, settingAt(j).name) != 0);
    }
    if (def.flags & kSettingHidden) continue;
    const int expected = (int)(sizeof(kDumpOrder) / sizeof(kDumpOrder[0]));
    if (listed < expected) CHECK_STR(def.name, kDumpOrder[listed]);
    listed++;
  }
  CHECK_EQ(listed, (int)(sizeof(kDumpOrder) / sizeof(kDumpOrder[0])));
}

TEST(defaults_are_valid_and_as_documented) {
  reset();
  char err[64];
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    bool ok = settingValidateRaw(def, settingGetRaw(def), err, sizeof(err));
    if (!ok) printf("  default of %s invalid: %s\n", def.name, err);
    CHECK(ok);
  }
  CHECK_STR(current("MODE"), "HYBRID");
  CHECK_STR(current("MINTIME"), "10000");
  CHECK_STR(current("RESULTMULT"), "5.00");
  CHECK_STR(current("STARTRSSIMIN"), "-80");
  CHECK_STR(current("IN2"), "CELL");
  CHECK_STR(current("IN4"), "OFF");
  CHECK_STR(current("IN39"), "BUTTON");
  CHECK_STR(current("IN40"), "BUTTON");
  CHECK_STR(current("FINISHRSSIMIN"), "-90");
  CHECK_STR(current("RSSIALPHA"), "0.30");
  CHECK_STR(current("MAXEXPECTEDRACERS"), "5");
  CHECK_STR(current("TIMINGMODE"), "STANDARD");
  CHECK_STR(current("PARALANEA"), "5");
  CHECK_STR(current("SPEEDDIST"), "20");
  CHECK_STR(current("SUPERDEBUG"), "1");
  CHECK_STR(current("CONSENSUSLABEL"), "1");
}

TEST(set_parses_strictly) {
  reset();
  char err[64];
  CHECK(settingSetByName("MINTIME", "15000", err, sizeof(err)));
  CHECK_EQ(cfg.minTimeMs, 15000);
  CHECK(!settingSetByName("MINTIME", "15s", err, sizeof(err)));
  CHECK_STR(err, "expected a whole number");
  CHECK(!settingSetByName("MINTIME", "", err, sizeof(err)));
  CHECK(!settingSetByName("MINTIME", "-1", err, sizeof(err)));
  CHECK_STR(err, "must be between 0 and 3600000");
  CHECK_EQ(cfg.minTimeMs, 15000);

  CHECK(settingSetByName("STARTRSSIMIN", "-75", err, sizeof(err)));
  CHECK_EQ(cfg.startRssiMinDbm, -75);

  CHECK(settingSetByName("GUESSMULT", "2.5", err, sizeof(err)));
  CHECK_STR(current("GUESSMULT"), "2.50");
  CHECK(!settingSetByName("GUESSMULT", "abc", err, sizeof(err)));
  CHECK(!settingSetByName("RSSIALPHA", "0", err, sizeof(err)));
  CHECK(!settingSetByName("RSSIALPHA", "nan", err, sizeof(err)));

  CHECK(settingSetByName("SPLITLIVE", "0", err, sizeof(err)));
  CHECK(!cfg.splitLive);
  CHECK(!settingSetByName("SPLITLIVE", "2", err, sizeof(err)));
  CHECK_STR(err, "expected 0 or 1");

  CHECK(settingSetByName("MODE", "STRICT", err, sizeof(err)));
  CHECK(cfg.mode == MatchMode::Strict);
  CHECK(!settingSetByName("MODE", "strict", err, sizeof(err)));
  CHECK_STR(err, "expected STRICT|HYBRID|NOCHIP");

  CHECK(!settingSetByName("NOSUCH", "1", err, sizeof(err)));
  CHECK_STR(err, "unknown setting name");
}

TEST(pin_settings_cross_checks) {
  reset();
  char err[64];
  CHECK(!settingSetByName("PARALANEA", "7", err, sizeof(err)));
  CHECK_STR(err, "must differ from PARALANEB");
  CHECK(!settingSetByName("PARALANEA", "8", err, sizeof(err)));
  CHECK_STR(err, "must be one of the wired photocell GPIOs");
  CHECK(settingSetByName("PARALANEA", "39", err, sizeof(err)));
  CHECK_EQ(cfg.paraLaneA, 39);
  CHECK(!settingSetByName("SPEEDGATE2", "5", err, sizeof(err)));
  CHECK_STR(err, "must differ from SPEEDGATE1");
}

static int gChanges = 0;
static void countChange(const SettingDef&) {
  gChanges++;
}

TEST(hooks_and_change_listener) {
  reset();
  settingsSetChangeListener(countChange);
  gChanges = 0;
  char err[64];
  CHECK(settingSetByName("TXPOWER", "10", err, sizeof(err)));
  CHECK_EQ(gHookLog.lastHook, kHookTxPower);
  CHECK_EQ(gHookLog.lastRaw, 10);
  CHECK_EQ(gChanges, 1);

  // Same value again: hook runs (e.g. TIMINGMODE resets engines) but
  // nothing changed.
  CHECK(settingSetByName("TXPOWER", "10", err, sizeof(err)));
  CHECK_EQ(gHookLog.calls, 2);
  CHECK_EQ(gChanges, 1);

  // A failing hook rejects the value.
  gHookLog.failNext = true;
  CHECK(!settingSetByName("TXPOWER", "12", err, sizeof(err)));
  CHECK_STR(err, "stub failure");
  CHECK_EQ(cfg.txPowerDbm, 10);
  CHECK_EQ(gChanges, 1);

  CHECK(settingSetByName("TIMINGMODE", "SPEED", err, sizeof(err)));
  CHECK_EQ(gHookLog.lastHook, kHookTimingMode);
  CHECK(cfg.timingMode == TimingMode::Speed);
  settingsSetChangeListener(nullptr);
}

TEST(sync_hash_tracks_only_synced_settings) {
  reset();
  char err[64];
  uint16_t base = settingsSyncHash();
  CHECK(settingSetByName("MINTIME", "20000", err, sizeof(err)));  // master only
  CHECK_EQ(settingsSyncHash(), base);
  CHECK(settingSetByName("CONFMARGIN", "6", err, sizeof(err)));
  CHECK(settingsSyncHash() != base);
  CHECK(settingSetByName("CONFMARGIN", "5", err, sizeof(err)));
  CHECK_EQ(settingsSyncHash(), base);
  CHECK_EQ(settingsSyncedCount(), 32);  // 22 + the nine IN<gpio> inputs + REARM
}

TEST(raw_round_trip_through_wire_ids) {
  reset();
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    CHECK(settingFindWire(def.wireId) == &def);
    uint32_t raw = settingGetRaw(def);
    settingStoreRaw(def, raw);
    CHECK_EQ(settingGetRaw(def), raw);
  }
  CHECK(settingFindWire(0) == nullptr);
  CHECK(settingFindWire(200) == nullptr);
}

TEST(validate_raw_rejects_out_of_range) {
  reset();
  char err[64];
  const SettingDef* mode = settingFind("MODE");
  CHECK(!settingValidateRaw(*mode, 7, err, sizeof(err)));
  const SettingDef* power = settingFind("TXPOWER");
  CHECK(!settingValidateRaw(*power, (uint32_t)(int32_t)-20, err, sizeof(err)));
  CHECK(settingValidateRaw(*power, (uint32_t)(int32_t)-5, err, sizeof(err)));
}

TEST(table_fits_work_buffers) {
  CHECK(settingCount() <= kMaxSettingCount);
}

TEST(input_use_settings) {
  reset();
  char err[64];
  CHECK(settingSetByName("IN4", "CELLRISE", err, sizeof(err)));
  CHECK(cfg.inputUse[2] == InputUse::CellRise);
  CHECK_STR(current("IN4"), "CELLRISE");
  CHECK(settingSetByName("IN40", "CELL", err, sizeof(err)));
  CHECK(cfg.inputUse[8] == InputUse::Cell);
  CHECK(settingSetByName("IN2", "OFF", err, sizeof(err)));
  CHECK_STR(current("IN2"), "OFF");
  CHECK(!settingSetByName("IN3", "ALGE", err, sizeof(err)));
  CHECK_STR(err, "expected OFF|CELL|CELLRISE|BUTTON");
  CHECK(settingFind("IN0") == nullptr);
  const SettingDef* def = settingFind("IN39");
  CHECK(def != nullptr && (def->flags & kSettingSync));
  char e2[64];
  CHECK(!settingValidateRaw(*def, 4, e2, sizeof(e2)));
}

TEST(start_in_setting) {
  reset();
  char err[64];
  CHECK_STR(current("STARTIN"), "0");
  CHECK(settingSetByName("STARTIN", "5", err, sizeof(err)));
  CHECK_EQ((int)cfg.startIn, 5);
  CHECK(!settingSetByName("STARTIN", "8", err, sizeof(err)));
  CHECK_STR(err, "must be 0 (LoRa) or one of the wired input GPIOs");
  CHECK(settingSetByName("STARTIN", "0", err, sizeof(err)));
}
