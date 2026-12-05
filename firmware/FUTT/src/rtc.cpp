#include "rtc.h"

#include <Arduino.h>
#include <Wire.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../hw_config.h"
#include "civil_time.h"
#include "logging.h"

static const uint8_t kAddress = 0x68;
static const uint8_t kRegSeconds = 0x00;
static const uint8_t kRegControl = 0x0E;
static const uint8_t kRegStatus = 0x0F;
static const uint8_t kControlEosc = 0x80;  // set = oscillator stops on battery
static const uint8_t kStatusOsf = 0x80;    // oscillator stopped since last cleared

// Bus 1; the OLED uses bus 0 on its own pins.
static TwoWire gWire(1);

static bool gPresent = false;
static bool gValid = false;
static uint32_t gBaseEpoch = 0;  // RTC time at the last read
static uint32_t gBaseMs = 0;     // millis() at the last read
static uint32_t gLastReadMs = 0;

static uint8_t toBcd(uint8_t v) {
  return (uint8_t)(((v / 10) << 4) | (v % 10));
}

static uint8_t fromBcd(uint8_t v) {
  return (uint8_t)((v >> 4) * 10 + (v & 0x0F));
}

static bool readRegs(uint8_t reg, uint8_t* buf, size_t n) {
  gWire.beginTransmission(kAddress);
  gWire.write(reg);
  if (gWire.endTransmission(false) != 0) return false;
  if (gWire.requestFrom((uint16_t)kAddress, n, true) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)gWire.read();
  return true;
}

static bool writeRegs(uint8_t reg, const uint8_t* buf, size_t n) {
  gWire.beginTransmission(kAddress);
  gWire.write(reg);
  for (size_t i = 0; i < n; i++) gWire.write(buf[i]);
  return gWire.endTransmission(true) == 0;
}

// Reads time and status. *valid is false if the oscillator-stop flag is set
// or the registers do not hold a real date.
static bool readChip(uint32_t* epoch, bool* valid) {
  uint8_t r[7];
  uint8_t status;
  if (!readRegs(kRegSeconds, r, sizeof(r)) || !readRegs(kRegStatus, &status, 1)) return false;

  CivilTime t;
  t.second = fromBcd(r[0] & 0x7F);
  t.minute = fromBcd(r[1] & 0x7F);
  if (r[2] & 0x40) {  // 12-hour mode (we always write 24-hour)
    uint8_t h = fromBcd(r[2] & 0x1F) % 12;
    t.hour = (uint8_t)((r[2] & 0x20) ? h + 12 : h);
  } else {
    t.hour = fromBcd(r[2] & 0x3F);
  }
  t.day = fromBcd(r[4] & 0x3F);
  t.month = fromBcd(r[5] & 0x1F);
  t.year = (uint16_t)(2000 + fromBcd(r[6]));

  bool dateOk = civilIsValid(t);
  *epoch = dateOk ? civilToEpoch(t) : 0;
  *valid = dateOk && !(status & kStatusOsf);
  return true;
}

static void logTime(const char* what) {
  char iso[24];
  formatIsoUtc(gBaseEpoch, iso, sizeof(iso));
  char local[12];
  if (gValid && rtcLocalHms(local, sizeof(local))) {
    logMsg(LogCat::Clock, "%s %s (local %s)", what, iso, local);
  } else {
    logMsg(LogCat::Clock, "%s %s - NOT SET (oscillator stopped or never set)", what, iso);
  }
}

// Reads the chip and moves the carried-forward base. Logs on failure.
static bool refresh(uint32_t nowMs) {
  gLastReadMs = nowMs;
  uint32_t epoch;
  bool valid;
  if (!readChip(&epoch, &valid)) {
    logMsg(LogCat::Clock, "ERROR: DS3231 read failed");
    return false;
  }
  gBaseEpoch = epoch;
  gBaseMs = nowMs;
  gValid = valid;
  return true;
}

void rtcInit() {
  setenv("TZ", hwcfg::kTimeZone, 1);
  tzset();

  gWire.begin(hwcfg::kRtcSdaPin, hwcfg::kRtcSclPin, hwcfg::kRtcI2cHz);
  gWire.beginTransmission(kAddress);
  gPresent = gWire.endTransmission(true) == 0;
  if (!gPresent) {
    logMsg(LogCat::Clock, "No DS3231 found (SDA GPIO%u, SCL GPIO%u) - running without RTC",
           hwcfg::kRtcSdaPin, hwcfg::kRtcSclPin);
    return;
  }
  if (refresh(millis())) logTime("DS3231 found:");
}

void rtcTick(uint32_t nowMs) {
  if (!gPresent) return;
  if ((uint32_t)(nowMs - gLastReadMs) < hwcfg::kRtcLogIntervalMs) return;
  if (refresh(nowMs)) logTime("Time:");
}

bool rtcPresent() {
  return gPresent;
}

bool rtcValid() {
  return gPresent && gValid;
}

bool rtcNow(uint32_t* epoch) {
  if (!gPresent) return false;
  *epoch = gBaseEpoch + (uint32_t)(millis() - gBaseMs) / 1000;
  return true;
}

bool rtcReadNow(uint32_t* epoch) {
  if (!gPresent || !refresh(millis())) return false;
  *epoch = gBaseEpoch;
  return true;
}

bool rtcSet(uint32_t epoch) {
  if (!gPresent) return false;
  CivilTime t = civilFromEpoch(epoch);
  if (!civilIsValid(t)) return false;
  uint8_t r[7] = {
      toBcd(t.second),     toBcd(t.minute), toBcd(t.hour),  // bit 6 clear = 24-hour
      civilWeekday(epoch), toBcd(t.day),    toBcd(t.month), toBcd((uint8_t)(t.year - 2000))};
  if (!writeRegs(kRegSeconds, r, sizeof(r))) return false;

  // Keep the oscillator running on battery, then clear the stop flag.
  uint8_t control, status;
  if (!readRegs(kRegControl, &control, 1) || !readRegs(kRegStatus, &status, 1)) return false;
  if (control & kControlEosc) {
    control &= (uint8_t)~kControlEosc;
    if (!writeRegs(kRegControl, &control, 1)) return false;
  }
  status &= (uint8_t)~kStatusOsf;
  if (!writeRegs(kRegStatus, &status, 1)) return false;

  return refresh(millis());
}

bool rtcLocalHms(char* out, size_t outLen) {
  uint32_t epoch;
  if (!rtcValid() || !rtcNow(&epoch)) return false;
  time_t t = (time_t)epoch;
  struct tm local;
  if (localtime_r(&t, &local) == nullptr) return false;
  return strftime(out, outLen, "%H:%M:%S", &local) > 0;
}
