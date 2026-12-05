#pragma once
// Calendar time without the C library: UTC date and time <-> seconds since
// 1970-01-01, and the ISO text used on the display link. Hardware
// independent, so it is unit tested on the host.

#include <stddef.h>
#include <stdint.h>

struct CivilTime {
  uint16_t year;   // 2000..2099
  uint8_t month;   // 1..12
  uint8_t day;     // 1..31
  uint8_t hour;    // 0..23
  uint8_t minute;  // 0..59
  uint8_t second;  // 0..59
};

// False if any field is out of range, including a day the month does not
// have (2026-02-29).
bool civilIsValid(const CivilTime& t);

// Seconds since 1970-01-01T00:00:00Z. t must be valid.
uint32_t civilToEpoch(const CivilTime& t);
CivilTime civilFromEpoch(uint32_t epoch);

// 1 = Monday ... 7 = Sunday.
uint8_t civilWeekday(uint32_t epoch);

// "YYYY-MM-DDTHH:MM:SSZ". out must hold at least 21 bytes.
void formatIsoUtc(uint32_t epoch, char* out, size_t outLen);

// Accepts "YYYY-MM-DDTHH:MM:SS" with an optional trailing "Z" (UTC either
// way), years 2000..2099.
bool parseIsoUtc(const char* text, uint32_t* epoch);
