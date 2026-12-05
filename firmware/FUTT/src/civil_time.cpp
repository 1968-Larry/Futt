#include "civil_time.h"

#include <stdio.h>

static bool isLeap(uint16_t year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static uint8_t daysInMonth(uint16_t year, uint8_t month) {
  static const uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && isLeap(year)) return 29;
  return kDays[month - 1];
}

bool civilIsValid(const CivilTime& t) {
  if (t.year < 2000 || t.year > 2099) return false;
  if (t.month < 1 || t.month > 12) return false;
  if (t.day < 1 || t.day > daysInMonth(t.year, t.month)) return false;
  return t.hour <= 23 && t.minute <= 59 && t.second <= 59;
}

// Days since 1970-01-01 (Howard Hinnant's days_from_civil).
static int32_t daysFromCivil(int32_t y, uint32_t m, uint32_t d) {
  y -= m <= 2 ? 1 : 0;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  uint32_t yoe = (uint32_t)(y - era * 400);
  uint32_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

uint32_t civilToEpoch(const CivilTime& t) {
  uint32_t days = (uint32_t)daysFromCivil(t.year, t.month, t.day);
  return days * 86400UL + t.hour * 3600UL + t.minute * 60UL + t.second;
}

CivilTime civilFromEpoch(uint32_t epoch) {
  CivilTime t;
  uint32_t secs = epoch % 86400UL;
  t.hour = (uint8_t)(secs / 3600);
  t.minute = (uint8_t)((secs / 60) % 60);
  t.second = (uint8_t)(secs % 60);

  // civil_from_days
  int32_t z = (int32_t)(epoch / 86400UL) + 719468;
  int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  uint32_t doe = (uint32_t)(z - era * 146097);
  uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int32_t y = (int32_t)yoe + era * 400;
  uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  uint32_t mp = (5 * doy + 2) / 153;
  t.day = (uint8_t)(doy - (153 * mp + 2) / 5 + 1);
  t.month = (uint8_t)(mp < 10 ? mp + 3 : mp - 9);
  t.year = (uint16_t)(y + (t.month <= 2 ? 1 : 0));
  return t;
}

uint8_t civilWeekday(uint32_t epoch) {
  // 1970-01-01 was a Thursday (4).
  return (uint8_t)((epoch / 86400UL + 3) % 7 + 1);
}

void formatIsoUtc(uint32_t epoch, char* out, size_t outLen) {
  CivilTime t = civilFromEpoch(epoch);
  snprintf(out, outLen, "%04u-%02u-%02uT%02u:%02u:%02uZ", t.year, t.month, t.day, t.hour, t.minute,
           t.second);
}

// Reads exactly n digits.
static bool readDigits(const char*& p, int n, uint16_t* value) {
  uint16_t v = 0;
  for (int i = 0; i < n; i++) {
    if (p[i] < '0' || p[i] > '9') return false;
    v = (uint16_t)(v * 10 + (p[i] - '0'));
  }
  p += n;
  *value = v;
  return true;
}

static bool expect(const char*& p, char c) {
  if (*p != c) return false;
  p++;
  return true;
}

bool parseIsoUtc(const char* text, uint32_t* epoch) {
  if (text == nullptr) return false;
  const char* p = text;
  uint16_t y, mo, d, h, mi, s;
  if (!readDigits(p, 4, &y) || !expect(p, '-') || !readDigits(p, 2, &mo) || !expect(p, '-') ||
      !readDigits(p, 2, &d) || !expect(p, 'T') || !readDigits(p, 2, &h) || !expect(p, ':') ||
      !readDigits(p, 2, &mi) || !expect(p, ':') || !readDigits(p, 2, &s)) {
    return false;
  }
  if (*p == 'Z') p++;
  if (*p != '\0') return false;

  CivilTime t = {y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s};
  if (!civilIsValid(t)) return false;
  *epoch = civilToEpoch(t);
  return true;
}
