#include "settings.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"
#include "race_types.h"
#include "settings_table.h"
#include "text_format.h"

static SettingChangeListener gChangeListener = nullptr;

int settingCount() {
  return kSettingCount;
}

const SettingDef& settingAt(int index) {
  return kSettings[index];
}

const SettingDef* settingFind(const char* name) {
  for (int i = 0; i < kSettingCount; i++) {
    if (strcmp(kSettings[i].name, name) == 0) return &kSettings[i];
  }
  return nullptr;
}

const SettingDef* settingFindWire(uint8_t wireId) {
  for (int i = 0; i < kSettingCount; i++) {
    if (kSettings[i].wireId == wireId) return &kSettings[i];
  }
  return nullptr;
}

static uint32_t floatBits(float f) {
  uint32_t raw;
  memcpy(&raw, &f, sizeof(raw));
  return raw;
}

static float bitsToFloat(uint32_t raw) {
  float f;
  memcpy(&f, &raw, sizeof(f));
  return f;
}

uint32_t settingGetRaw(const SettingDef& def) {
  switch (def.type) {
    case SettingType::UInt:
      return *static_cast<uint32_t*>(def.field);
    case SettingType::Int:
      return (uint32_t) * static_cast<int32_t*>(def.field);
    case SettingType::Float:
      return floatBits(*static_cast<float*>(def.field));
    case SettingType::Bool:
      return *static_cast<bool*>(def.field) ? 1u : 0u;
    case SettingType::MatchModeT:
      return (uint32_t) * static_cast<MatchMode*>(def.field);
    case SettingType::TimingModeT:
      return (uint32_t) * static_cast<TimingMode*>(def.field);
    case SettingType::InputUseT:
      return (uint32_t) * static_cast<InputUse*>(def.field);
  }
  return 0;
}

void settingStoreRaw(const SettingDef& def, uint32_t raw) {
  switch (def.type) {
    case SettingType::UInt:
      *static_cast<uint32_t*>(def.field) = raw;
      break;
    case SettingType::Int:
      *static_cast<int32_t*>(def.field) = (int32_t)raw;
      break;
    case SettingType::Float:
      *static_cast<float*>(def.field) = bitsToFloat(raw);
      break;
    case SettingType::Bool:
      *static_cast<bool*>(def.field) = raw != 0;
      break;
    case SettingType::MatchModeT:
      *static_cast<MatchMode*>(def.field) = (MatchMode)raw;
      break;
    case SettingType::TimingModeT:
      *static_cast<TimingMode*>(def.field) = (TimingMode)raw;
      break;
    case SettingType::InputUseT:
      *static_cast<InputUse*>(def.field) = (InputUse)raw;
      break;
  }
}

void settingsLoadDefaults() {
  for (int i = 0; i < kSettingCount; i++) {
    const SettingDef& def = kSettings[i];
    uint32_t raw =
        def.type == SettingType::Float ? floatBits(def.defaultFloat) : (uint32_t)def.defaultValue;
    settingStoreRaw(def, raw);
  }
}

bool settingValidateRaw(const SettingDef& def, uint32_t raw, char* err, size_t errLen) {
  switch (def.type) {
    case SettingType::UInt:
    case SettingType::Int: {
      int64_t v = def.type == SettingType::UInt ? (int64_t)raw : (int64_t)(int32_t)raw;
      if (v < def.minValue || v > def.maxValue) {
        snprintf(err, errLen, "must be between %ld and %ld", (long)def.minValue,
                 (long)def.maxValue);
        return false;
      }
      break;
    }
    case SettingType::Float: {
      float f = bitsToFloat(raw);
      // The negated comparison also rejects NaN.
      if (!(f >= def.minFloat && f <= def.maxFloat)) {
        snprintf(err, errLen, "must be between %.2f and %.2f", (double)def.minFloat,
                 (double)def.maxFloat);
        return false;
      }
      break;
    }
    case SettingType::Bool:
      if (raw > 1) {
        snprintf(err, errLen, "expected 0 or 1");
        return false;
      }
      break;
    case SettingType::MatchModeT:
      if (raw > (uint32_t)MatchMode::NoChip) {
        snprintf(err, errLen, "expected STRICT|HYBRID|NOCHIP");
        return false;
      }
      break;
    case SettingType::TimingModeT:
      if (raw > (uint32_t)TimingMode::Speed) {
        snprintf(err, errLen, "expected STANDARD|PARASLALOM|SPEED");
        return false;
      }
      break;
    case SettingType::InputUseT:
      if (raw > (uint32_t)InputUse::Button) {
        snprintf(err, errLen, "expected OFF|CELL|CELLRISE|BUTTON");
        return false;
      }
      break;
  }
  if (def.check != nullptr && !def.check(raw, err, errLen)) return false;
  return true;
}

// Whole-string integer parse; rejects empty strings, trailing garbage and
// values outside the 32-bit range.
static bool parseInteger(const char* text, int64_t* out) {
  if (text == nullptr || *text == '\0') return false;
  errno = 0;
  char* end = nullptr;
  long long v = strtoll(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0') return false;
  if (v < -2147483648LL || v > 4294967295LL) return false;
  *out = (int64_t)v;
  return true;
}

static bool parseDecimal(const char* text, float* out) {
  if (text == nullptr || *text == '\0') return false;
  char* end = nullptr;
  float v = strtof(text, &end);
  if (end == text || *end != '\0') return false;
  *out = v;
  return true;
}

bool settingParse(const SettingDef& def, const char* text, uint32_t* raw, char* err,
                  size_t errLen) {
  switch (def.type) {
    case SettingType::UInt:
    case SettingType::Int: {
      int64_t v;
      if (!parseInteger(text, &v)) {
        snprintf(err, errLen, "expected a whole number");
        return false;
      }
      if (v < def.minValue || v > def.maxValue) {
        snprintf(err, errLen, "must be between %ld and %ld", (long)def.minValue,
                 (long)def.maxValue);
        return false;
      }
      *raw = (uint32_t)v;  // two's complement for negative Int values
      break;
    }
    case SettingType::Float: {
      float f;
      if (!parseDecimal(text, &f)) {
        snprintf(err, errLen, "expected a number");
        return false;
      }
      *raw = floatBits(f);
      break;
    }
    case SettingType::Bool:
      if (strcmp(text, "0") == 0) {
        *raw = 0;
      } else if (strcmp(text, "1") == 0) {
        *raw = 1;
      } else {
        snprintf(err, errLen, "expected 0 or 1");
        return false;
      }
      break;
    case SettingType::MatchModeT: {
      MatchMode m;
      if (!parseMatchMode(text, &m)) {
        snprintf(err, errLen, "expected STRICT|HYBRID|NOCHIP");
        return false;
      }
      *raw = (uint32_t)m;
      break;
    }
    case SettingType::TimingModeT: {
      TimingMode m;
      if (!parseTimingMode(text, &m)) {
        snprintf(err, errLen, "expected STANDARD|PARASLALOM|SPEED");
        return false;
      }
      *raw = (uint32_t)m;
      break;
    }
    case SettingType::InputUseT: {
      InputUse u;
      if (!parseInputUse(text, &u)) {
        snprintf(err, errLen, "expected OFF|CELL|CELLRISE|BUTTON");
        return false;
      }
      *raw = (uint32_t)u;
      break;
    }
  }
  return settingValidateRaw(def, *raw, err, errLen);
}

void settingFormat(const SettingDef& def, uint32_t raw, char* out, size_t outLen) {
  switch (def.type) {
    case SettingType::UInt:
      snprintf(out, outLen, "%lu", (unsigned long)raw);
      break;
    case SettingType::Int:
      snprintf(out, outLen, "%ld", (long)(int32_t)raw);
      break;
    case SettingType::Float:
      snprintf(out, outLen, "%.2f", (double)bitsToFloat(raw));
      break;
    case SettingType::Bool:
      snprintf(out, outLen, "%u", raw != 0 ? 1u : 0u);
      break;
    case SettingType::MatchModeT:
      copyText(out, outLen, matchModeName((MatchMode)raw));
      break;
    case SettingType::TimingModeT:
      copyText(out, outLen, timingModeName((TimingMode)raw));
      break;
    case SettingType::InputUseT:
      copyText(out, outLen, inputUseName((InputUse)raw));
      break;
  }
}

void settingFormatCurrent(const SettingDef& def, char* out, size_t outLen) {
  settingFormat(def, settingGetRaw(def), out, outLen);
}

bool settingApply(const SettingDef& def, uint32_t raw, bool* changed, char* err, size_t errLen) {
  *changed = false;
  if (!settingValidateRaw(def, raw, err, errLen)) return false;
  if (def.apply != nullptr && !def.apply(raw, err, errLen)) return false;
  uint32_t before = settingGetRaw(def);
  settingStoreRaw(def, raw);
  *changed = settingGetRaw(def) != before;
  if (*changed && gChangeListener != nullptr) gChangeListener(def);
  return true;
}

bool settingSetByName(const char* name, const char* text, char* err, size_t errLen) {
  const SettingDef* def = settingFind(name);
  if (def == nullptr) {
    snprintf(err, errLen, "unknown setting name");
    return false;
  }
  uint32_t raw;
  if (!settingParse(*def, text, &raw, err, errLen)) return false;
  bool changed;
  return settingApply(*def, raw, &changed, err, errLen);
}

void settingsSetChangeListener(SettingChangeListener listener) {
  gChangeListener = listener;
}

int settingsSyncedCount() {
  int n = 0;
  for (int i = 0; i < kSettingCount; i++) {
    if (kSettings[i].flags & kSettingSync) n++;
  }
  return n;
}

uint16_t settingsSyncHash() {
  return settingsSyncHashOf(nullptr);
}

uint16_t settingsSyncHashOf(const uint32_t* rawByIndex) {
  uint32_t crc = 0;
  for (int i = 0; i < kSettingCount; i++) {
    const SettingDef& def = kSettings[i];
    if (!(def.flags & kSettingSync)) continue;
    uint32_t raw = rawByIndex != nullptr ? rawByIndex[i] : settingGetRaw(def);
    uint8_t buf[5];
    buf[0] = def.wireId;
    buf[1] = (uint8_t)raw;
    buf[2] = (uint8_t)(raw >> 8);
    buf[3] = (uint8_t)(raw >> 16);
    buf[4] = (uint8_t)(raw >> 24);
    crc = crc32Update(crc, buf, sizeof(buf));
  }
  return (uint16_t)(crc ^ (crc >> 16));
}

uint32_t settingsSchemaHash() {
  uint32_t crc = 0;
  for (int i = 0; i < kSettingCount; i++) {
    const SettingDef& def = kSettings[i];
    crc = crc32Update(crc, (const uint8_t*)def.name, strlen(def.name));
    uint8_t meta[3] = {(uint8_t)def.type, def.wireId, (uint8_t)(def.flags & kSettingNoPersist)};
    crc = crc32Update(crc, meta, sizeof(meta));
  }
  return crc;
}
