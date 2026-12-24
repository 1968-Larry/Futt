#include "battery.h"

#include <Arduino.h>

#include "../hw_config.h"
#include "board.h"
#include "logging.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "esp_sleep.h"
#endif

static bool gStarted = false;
static int gEnableLevel = LOW;  // GPIO37 level that switches the divider on
static uint32_t gNextMs = 0;
static uint16_t gMv = 0;
static float gSmoothMv = 0;
static int gEmptyCount = 0;
static bool gWarned = false;

static uint16_t readOnce(int enableLevel) {
  digitalWrite(hwcfg::kBatteryCtrlPin, enableLevel);
  delay(2);  // let the divider settle
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(hwcfg::kBatteryAdcPin);
  digitalWrite(hwcfg::kBatteryCtrlPin, enableLevel == LOW ? HIGH : LOW);  // divider off
  return (uint16_t)((float)(sum / 8) * hwcfg::kBatteryDivider);
}

static uint16_t measure() {
  return readOnce(gEnableLevel);
}

void batteryInit() {
  pinMode(hwcfg::kBatteryCtrlPin, OUTPUT);
  analogSetPinAttenuation(hwcfg::kBatteryAdcPin, ADC_11db);
  // The board revision decides which level switches the divider on; the
  // wrong one reads (close to) nothing, so take the level that reads more.
  uint16_t low = readOnce(LOW);
  uint16_t high = readOnce(HIGH);
  gEnableLevel = high > low ? HIGH : LOW;
  gMv = high > low ? high : low;
  gSmoothMv = gMv;
  if (gMv < hwcfg::kBatteryNoneMv) gMv = 0;
  gStarted = true;
  gNextMs = millis() + hwcfg::kBatteryEveryMs;
  if (gMv == 0) {
    logMsg(LogCat::System, "Battery: none found (USB or 5 V only)");
  } else {
    logMsg(LogCat::System, "Battery: %u mV (%d %%), divider on with GPIO%u %s", gMv,
           batteryPercent(gMv), hwcfg::kBatteryCtrlPin, gEnableLevel == HIGH ? "high" : "low");
  }
}

static void sleepForever() {
  logMsg(LogCat::System,
         "Battery empty (%u mV) - going to deep sleep. Charge it, then press RST "
         "or switch off and on.",
         gMv);
  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  oled.drawString(0, 12, "BATTERY EMPTY");
  oled.drawString(0, 30, "Charge it, then press RST");
  oled.display();
  delay(3000);
  oled.displayOff();
  radio.sleep();
  digitalWrite(hwcfg::kVextPin, HIGH);  // OLED rail off
#if defined(ARDUINO_ARCH_ESP32)
  esp_deep_sleep_start();  // no wake-up source: only RST or power
#endif
}

void batteryTick(uint32_t nowMs) {
  if (!gStarted || (int32_t)(nowMs - gNextMs) < 0) return;
  gNextMs = nowMs + hwcfg::kBatteryEveryMs;
  uint16_t raw = measure();
  if (raw < hwcfg::kBatteryNoneMv) {
    gMv = 0;
    gEmptyCount = 0;
    return;
  }
  gSmoothMv = gSmoothMv < hwcfg::kBatteryNoneMv ? raw : gSmoothMv * 0.7f + raw * 0.3f;
  gMv = (uint16_t)gSmoothMv;

  if (gMv < hwcfg::kBatteryLowMv) {
    if (!gWarned)
      logMsg(LogCat::System, "WARNING: battery low (%u mV, %d %%)", gMv, batteryPercent(gMv));
    gWarned = true;
  } else if (gMv > hwcfg::kBatteryLowMv + 100) {
    gWarned = false;  // charged again
  }

  // Empty for a minute in a row (not a short dip while sending): sleep.
  gEmptyCount = gMv < hwcfg::kBatteryEmptyMv ? gEmptyCount + 1 : 0;
  if (gEmptyCount >= hwcfg::kBatteryEmptyReadings) sleepForever();
}

uint16_t batteryMv() {
  return gMv;
}

int batteryPercent(uint16_t mv) {
  if (mv == 0) return -1;
  static const uint16_t kMv[] = {3300, 3400, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
  static const uint8_t kPct[] = {0, 4, 8, 15, 30, 50, 65, 80, 90, 100};
  if (mv <= kMv[0]) return 0;
  for (int i = 1; i < 10; i++) {
    if (mv <= kMv[i]) {
      return kPct[i - 1] + (int)(mv - kMv[i - 1]) * (kPct[i] - kPct[i - 1]) / (kMv[i] - kMv[i - 1]);
    }
  }
  return 100;
}
