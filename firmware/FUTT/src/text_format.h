#pragma once
// Text formatting shared by the display protocol, logs and the OLED.

#include <stddef.h>
#include <stdint.h>

#include "race_types.h"

// "SS.hh" below one minute, "MM:SS.hh" from one minute. Rounded to the
// nearest hundredth.
void formatRaceTime(uint32_t ms, char* out, size_t outLen);

// Paraslalom margin: "S.hh" without a leading zero, e.g. 340 ms -> "0.34".
void formatMargin(uint32_t ms, char* out, size_t outLen);

// " 22", " *22" when flagged, or "" when there is no identity (0:0).
void formatRacerTag(uint16_t major, uint16_t minor, bool flagged, char* out, size_t outLen);

// Tag identity for logs: "0001:0016 (#22)" - the hex form printed by
// beacon tools plus the decimal number shown on the display. "no tag"
// for 0:0.
void formatTagId(uint16_t major, uint16_t minor, char* out, size_t outLen);

// 12 upper-case hex characters, no separators. out must hold 13 bytes.
void macToStr(const uint8_t* mac, char* out);
bool macFromStr(const char* text, uint8_t* mac);
bool macEquals(const uint8_t* a, const uint8_t* b);

const char* statusName(ResultStatus status);
const char* matchModeName(MatchMode mode);
const char* timingModeName(TimingMode mode);
const char* roleName(Role role);
bool parseMatchMode(const char* text, MatchMode* out);
bool parseTimingMode(const char* text, TimingMode* out);

// OFF|CELL|CELLRISE|BUTTON
const char* inputUseName(InputUse use);
bool parseInputUse(const char* text, InputUse* out);

// Copies src into dst (always NUL-terminated, truncated if needed).
void copyText(char* dst, size_t dstLen, const char* src);
