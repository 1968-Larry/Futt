#include "text_format.h"

#include <stdio.h>
#include <string.h>

void formatRaceTime(uint32_t ms, char* out, size_t outLen) {
  // Integer rounding to hundredths so 59 996 ms becomes "01:00.00".
  uint32_t hundredthsTotal = (ms + 5u) / 10u;
  unsigned hundredths = (unsigned)(hundredthsTotal % 100u);
  uint32_t totalSeconds = hundredthsTotal / 100u;
  unsigned long minutes = (unsigned long)(totalSeconds / 60u);
  unsigned long seconds = (unsigned long)(totalSeconds % 60u);
  if (minutes > 0) {
    snprintf(out, outLen, "%02lu:%02lu.%02u", minutes, seconds, hundredths);
  } else {
    snprintf(out, outLen, "%02lu.%02u", seconds, hundredths);
  }
}

void formatMargin(uint32_t ms, char* out, size_t outLen) {
  uint32_t hundredthsTotal = (ms + 5u) / 10u;
  snprintf(out, outLen, "%lu.%02u", (unsigned long)(hundredthsTotal / 100u),
           (unsigned)(hundredthsTotal % 100u));
}

void formatRacerTag(uint16_t major, uint16_t minor, bool flagged, char* out, size_t outLen) {
  if (major == 0 && minor == 0) {
    if (outLen > 0) out[0] = '\0';
    return;
  }
  snprintf(out, outLen, flagged ? " *%u" : " %u", (unsigned)minor);
}

void formatTagId(uint16_t major, uint16_t minor, char* out, size_t outLen) {
  if (major == 0 && minor == 0) {
    snprintf(out, outLen, "no tag");
    return;
  }
  snprintf(out, outLen, "%04X:%04X (#%u)", (unsigned)major, (unsigned)minor, (unsigned)minor);
}

void macToStr(const uint8_t* mac, char* out) {
  snprintf(out, 13, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool macFromStr(const char* text, uint8_t* mac) {
  if (text == nullptr || strlen(text) != 12) return false;
  for (int i = 0; i < 6; i++) {
    int hi = hexNibble(text[i * 2]);
    int lo = hexNibble(text[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    mac[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

bool macEquals(const uint8_t* a, const uint8_t* b) {
  return memcmp(a, b, 6) == 0;
}

const char* statusName(ResultStatus status) {
  switch (status) {
    case ResultStatus::Ok:
      return "OK";
    case ResultStatus::Uncertain:
      return "UNCERTAIN";
    case ResultStatus::Estimated:
      return "ESTIMATED";
    case ResultStatus::NoChip:
      return "NOCHIP";
    case ResultStatus::NoStart:
      return "NOSTART";
  }
  return "OK";
}

const char* matchModeName(MatchMode mode) {
  switch (mode) {
    case MatchMode::Strict:
      return "STRICT";
    case MatchMode::Hybrid:
      return "HYBRID";
    case MatchMode::NoChip:
      return "NOCHIP";
  }
  return "HYBRID";
}

const char* timingModeName(TimingMode mode) {
  switch (mode) {
    case TimingMode::Standard:
      return "STANDARD";
    case TimingMode::Paraslalom:
      return "PARASLALOM";
    case TimingMode::Speed:
      return "SPEED";
  }
  return "STANDARD";
}

const char* roleName(Role role) {
  switch (role) {
    case Role::Start:
      return "START";
    case Role::Split:
      return "SPLIT";
    case Role::Finish:
      return "MASTER";
  }
  return "START";
}

bool parseMatchMode(const char* text, MatchMode* out) {
  if (strcmp(text, "STRICT") == 0) {
    *out = MatchMode::Strict;
    return true;
  }
  if (strcmp(text, "HYBRID") == 0) {
    *out = MatchMode::Hybrid;
    return true;
  }
  if (strcmp(text, "NOCHIP") == 0) {
    *out = MatchMode::NoChip;
    return true;
  }
  return false;
}

bool parseTimingMode(const char* text, TimingMode* out) {
  if (strcmp(text, "STANDARD") == 0) {
    *out = TimingMode::Standard;
    return true;
  }
  if (strcmp(text, "PARASLALOM") == 0) {
    *out = TimingMode::Paraslalom;
    return true;
  }
  if (strcmp(text, "SPEED") == 0) {
    *out = TimingMode::Speed;
    return true;
  }
  return false;
}

static const char* const kInputUseNames[] = {"OFF", "CELL", "CELLRISE", "BUTTON"};

const char* inputUseName(InputUse use) {
  uint8_t i = (uint8_t)use;
  return i < 4 ? kInputUseNames[i] : "OFF";
}

bool parseInputUse(const char* text, InputUse* out) {
  for (uint8_t i = 0; i < 4; i++) {
    if (strcmp(text, kInputUseNames[i]) == 0) {
      *out = (InputUse)i;
      return true;
    }
  }
  return false;
}

void copyText(char* dst, size_t dstLen, const char* src) {
  if (dstLen == 0) return;
  size_t n = strlen(src);
  if (n >= dstLen) n = dstLen - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}
