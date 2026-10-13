#include "persist.h"

#include <Preferences.h>
#include <string.h>

#include "logging.h"
#include "settings.h"

static const char* kNamespace = "futt";
static const char* kKey = "settings";
static const uint32_t kMagic = 0x54494D31;  // "TIM1"
static const uint32_t kSaveDelayMs = 3000;

struct SavedSettings {
  uint32_t magic;
  uint32_t schemaHash;
  uint32_t count;
  uint32_t raw[kMaxSettingCount];
};

static bool gDirty = false;
static uint32_t gDirtySinceMs = 0;

static void fillBlock(SavedSettings* block) {
  memset(block, 0, sizeof(*block));
  block->magic = kMagic;
  block->schemaHash = settingsSchemaHash();
  block->count = (uint32_t)settingCount();
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    block->raw[i] = (def.flags & kSettingNoPersist) ? 0 : settingGetRaw(def);
  }
}

void persistLoad() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    logMsg(LogCat::Config, "No saved settings - using defaults");
    return;
  }
  SavedSettings block;
  size_t len = prefs.getBytesLength(kKey);
  bool ok = len == sizeof(block) && prefs.getBytes(kKey, &block, sizeof(block)) == sizeof(block);
  prefs.end();
  if (!ok) {
    logMsg(LogCat::Config, "No saved settings - using defaults");
    return;
  }
  if (block.magic != kMagic || block.schemaHash != settingsSchemaHash() ||
      block.count != (uint32_t)settingCount()) {
    logMsg(LogCat::Config, "Saved settings are from another firmware layout - using defaults");
    return;
  }

  // Store everything first so cross-checks (e.g. two lanes must differ)
  // see the final values, then validate. Any invalid value means the
  // block cannot be trusted as a whole.
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    if (!(def.flags & kSettingNoPersist)) settingStoreRaw(def, block.raw[i]);
  }
  char err[64];
  for (int i = 0; i < settingCount(); i++) {
    const SettingDef& def = settingAt(i);
    if (!settingValidateRaw(def, settingGetRaw(def), err, sizeof(err))) {
      logMsg(LogCat::Config, "WARNING: saved %s is invalid (%s) - all settings reset to defaults",
             def.name, err);
      settingsLoadDefaults();
      return;
    }
  }
  logMsg(LogCat::Config, "Saved settings restored");
}

void persistMarkDirty(uint32_t nowMs) {
  gDirty = true;
  gDirtySinceMs = nowMs;
}

void persistSaveNow() {
  gDirty = false;
  SavedSettings block;
  fillBlock(&block);

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    logMsg(LogCat::Config, "ERROR: could not open settings storage");
    return;
  }
  // Skip the flash write when nothing differs from what is stored.
  SavedSettings stored;
  bool same = prefs.getBytesLength(kKey) == sizeof(stored) &&
              prefs.getBytes(kKey, &stored, sizeof(stored)) == sizeof(stored) &&
              memcmp(&stored, &block, sizeof(block)) == 0;
  if (!same) {
    size_t written = prefs.putBytes(kKey, &block, sizeof(block));
    if (written == sizeof(block)) {
      logMsg(LogCat::Config, "Settings saved");
    } else {
      logMsg(LogCat::Config, "ERROR: saving settings failed");
    }
  }
  prefs.end();
}

void persistTick(uint32_t nowMs) {
  if (gDirty && (uint32_t)(nowMs - gDirtySinceMs) >= kSaveDelayMs) persistSaveNow();
}

void persistFactoryReset() {
  Preferences prefs;
  if (prefs.begin(kNamespace, false)) {
    prefs.clear();
    prefs.end();
  }
  gDirty = false;
  logMsg(LogCat::Config, "Saved settings erased - defaults after restart");
}
