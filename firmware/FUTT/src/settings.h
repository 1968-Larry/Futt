#pragma once
// Live settings registry.
//
// Every setting is one row in a table (settings_table.cpp): its name on
// the display link, a stable wire id for LoRa config sync, its type, its
// allowed range and an optional hook. The same table drives SET/GET on
// the display link, the CFG dump, config sync to the clients and NVS
// persistence, so adding a setting is a one-line change.
//
// Values are moved around as a raw 32-bit word: integers as themselves,
// floats as their IEEE-754 bits, enums and bools as their numeric value.

#include <stddef.h>
#include <stdint.h>

enum class SettingType : uint8_t {
  UInt,         // uint32_t
  Int,          // int32_t
  Float,        // float, shown with two decimals
  Bool,         // bool, "0" or "1"
  MatchModeT,   // MatchMode, STRICT|HYBRID|NOCHIP
  TimingModeT,  // TimingMode, STANDARD|PARASLALOM|SPEED
  InputUseT,    // InputUse, OFF|CELL|CELLRISE|BUTTON
};

// Upper bound on the number of table rows, for fixed-size work buffers.
static const int kMaxSettingCount = 64;

// Setting flags
static const uint8_t kSettingSync = 0x01;       // also used by START/SPLIT, synced over LoRa
static const uint8_t kSettingHidden = 0x02;     // settable but not listed in the CFG dump
static const uint8_t kSettingNoPersist = 0x04;  // not saved to flash; back to default on boot

// Extra validation that depends on other settings (e.g. two lanes must
// differ). Called after the range check. Returns false with a message.
typedef bool (*SettingCheckFn)(uint32_t raw, char* err, size_t errLen);

// Called with the new value after validation and before it is stored.
// Returning false rejects the change (e.g. the radio refused a TX power).
typedef bool (*SettingApplyFn)(uint32_t raw, char* err, size_t errLen);

struct SettingDef {
  const char* name;
  uint8_t wireId;  // stable id in ConfigValues frames, unique, never reused
  SettingType type;
  uint8_t flags;
  void* field;           // the value inside the global Config
  int32_t defaultValue;  // default for every type except Float
  float defaultFloat;    // default for Float
  int32_t minValue;      // range for integer types
  int32_t maxValue;
  float minFloat;  // range for Float
  float maxFloat;
  SettingCheckFn check;  // may be null
  SettingApplyFn apply;  // may be null
};

// Restores every setting to its default (no hooks, no notification).
void settingsLoadDefaults();

int settingCount();
const SettingDef& settingAt(int index);
const SettingDef* settingFind(const char* name);
const SettingDef* settingFindWire(uint8_t wireId);

uint32_t settingGetRaw(const SettingDef& def);

// Writes the value without validation, hooks or change notification.
// Only for restoring saved values at boot.
void settingStoreRaw(const SettingDef& def, uint32_t raw);

// Text -> raw value with full validation (syntax, range, check function).
bool settingParse(const SettingDef& def, const char* text, uint32_t* raw, char* err, size_t errLen);

// Range and check-function validation of a raw value (e.g. from LoRa).
bool settingValidateRaw(const SettingDef& def, uint32_t raw, char* err, size_t errLen);

void settingFormat(const SettingDef& def, uint32_t raw, char* out, size_t outLen);
void settingFormatCurrent(const SettingDef& def, char* out, size_t outLen);

// Validates, runs the apply hook and stores. *changed tells whether the
// stored value actually changed; the change listener is called if so.
bool settingApply(const SettingDef& def, uint32_t raw, bool* changed, char* err, size_t errLen);

// SET from the display: lookup + parse + apply. err is "unknown setting
// name" when the name is not in the table.
bool settingSetByName(const char* name, const char* text, char* err, size_t errLen);

// Called after every setting whose value really changed.
typedef void (*SettingChangeListener)(const SettingDef& def);
void settingsSetChangeListener(SettingChangeListener listener);

// Number of settings flagged kSettingSync.
int settingsSyncedCount();

// 16-bit fingerprint of all synced settings' current values. Master and
// clients compare it to see whether a client runs the master's settings.
uint16_t settingsSyncHash();

// The same fingerprint for a candidate set of values: rawByIndex holds one
// raw value per table row (only the synced rows are read).
uint16_t settingsSyncHashOf(const uint32_t* rawByIndex);

// Fingerprint of the table layout (names and types). Saved settings are
// only restored when it matches, so a firmware with a changed table never
// loads values into the wrong fields.
uint32_t settingsSchemaHash();
