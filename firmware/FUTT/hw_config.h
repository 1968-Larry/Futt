#pragma once
// Fixed hardware and radio configuration. Everything here is a property of
// the physical build or must be identical on every unit, which is why none
// of it is a live setting.

#include <stdint.h>

namespace hwcfg {

// With role AUTO (the default until a role is chosen in the setup portal,
// see src/unit_setup.h), the unit whose WiFi MAC matches this becomes the
// master (finish station). It must exactly match the "My ID" line printed
// at boot.
static const char* const kMasterMacStr = "70AF09D43BC0";

// How long the OLED offers the setup portal after power-on, and how long
// the portal stays open before the unit restarts as before.
static const uint32_t kSetupWindowMs = 1500;
static const uint32_t kSetupPortalTimeoutMs = 10UL * 60 * 1000;

// With role AUTO, START vs SPLIT is chosen with a jumper: floating =
// START, GND = SPLIT. Not read on the master, where GPIO47 is the display
// UART's RX, nor when a role is saved in the setup portal.
static const uint8_t kSplitRolePin = 47;

// PRG/BOOT button. On START/SPLIT it simulates a photocell trigger.
static const uint8_t kButtonPin = 0;
static const uint32_t kButtonDebounceMs = 200;

// Trigger inputs (internal pull-up). What each one is used for (off,
// photocell on the falling or rising edge, or button) is the live setting
// IN<gpio>, e.g. IN39=BUTTON. On the timing PCB GPIO7/6/5/4 come from opto
// module U1 and GPIO3/2/39/40 from U6; GPIO38 is for older units. GPIO0 is
// not in the list because it is always the PRG button.
// The order must match Config::inputUse and the IN rows in settings_table.cpp.
// Battery (START/SPLIT only, not the master for now). The Heltec V3
// measures VBAT through a 390k/100k divider on GPIO1, switched on by
// GPIO37 (active low on V3.0/3.1, active high on V3.2: both are tried).
static const uint8_t kBatteryAdcPin = 1;
static const uint8_t kBatteryCtrlPin = 37;
static const float kBatteryDivider = 4.9f;      // (390k + 100k) / 100k
static const uint16_t kBatteryNoneMv = 2500;    // below this: no battery (USB only)
static const uint16_t kBatteryLowMv = 3450;     // warn: about 10 % left
static const uint16_t kBatteryEmptyMv = 3250;   // deep sleep to save the cell
static const uint32_t kBatteryEveryMs = 10000;  // measure this often
static const int kBatteryEmptyReadings = 6;     // this many in a row (1 min)

static const uint8_t kInputPins[] = {2, 3, 4, 5, 6, 7, 38, 39, 40};
static const int kNumInputPins = sizeof(kInputPins) / sizeof(kInputPins[0]);

// Heltec WiFi LoRa 32 V3 board wiring.
static const uint8_t kVextPin = 36;  // LOW = external rail (OLED) powered
static const uint8_t kOledSdaPin = 17;
static const uint8_t kOledSclPin = 18;
static const uint8_t kOledResetPin = 21;
static const uint8_t kOledI2cAddress = 0x3C;

static const uint8_t kLoraNssPin = 8;
static const uint8_t kLoraSckPin = 9;
static const uint8_t kLoraMosiPin = 10;
static const uint8_t kLoraMisoPin = 11;
static const uint8_t kLoraResetPin = 12;
static const uint8_t kLoraBusyPin = 13;
static const uint8_t kLoraDio1Pin = 14;

// LoRa PHY. These must match on every unit, so they are not settings.
// Airtime at SF7/BW125/CR4-7: 22-byte frame ~92 ms, 33-byte frame ~121 ms
// (the exact values are printed at boot).
static const float kLoraFreqMhz = 868.0f;  // 915.0 in the US
static const float kLoraBandwidthKhz = 125.0f;
static const uint8_t kLoraSpreadingFactor = 7;
static const uint8_t kLoraCodingRate = 7;
static const uint8_t kLoraSyncWord = 0x12;

// Dedicated UART to the external display (master only), on the timing
// PCB's terminal U3 (pin 1 = GPIO48, pin 2 = GPIO47). GPIO47 is the SPLIT
// jumper on the other units; the master's role comes from its MAC, so it
// never reads the jumper.
//
// WORKAROUND (Dec 2026): on the first timing PCB GPIO47 does not follow
// its input (it reads low even when bridged to GPIO48), so the master
// cannot receive from the display there. RX is temporarily moved to
// GPIO45, the DS3231's SDA position on the PCB: wire the display's TX to
// the RTC's SDA pad and leave the DS3231 module out. GPIO45 is a strapping
// pin, but the Heltec V3's flash voltage is fixed in eFuse, so a high
// level at boot is harmless (the same as the RTC's pull-up). To undo: set
// kDisplayRxPin back to 47 and kRtcSdaPin back to 45.
static const uint8_t kDisplayTxPin = 48;
static const uint8_t kDisplayRxPin = 45;  // normally 47, see WORKAROUND above
static const uint32_t kDisplayBaud = 115200;

// DS3231 real-time clock (master only, optional). Its own I2C bus, separate
// from the OLED. The module's pull-ups hold GPIO45/46 high at boot; that is
// fine on boards whose flash voltage is fixed in eFuse (the Heltec V3 is),
// but GPIO46 high blocks USB download mode: unplug the RTC to flash over
// USB, or update over WiFi (OTA).
// WORKAROUND: SDA moved from 45 to the free GPIO42 while GPIO45 is the
// display RX (see above). Without a DS3231 wired to GPIO42/46 the master
// logs "No DS3231 found" and runs without RTC (time comes from the display).
static const uint8_t kRtcSdaPin = 42;  // normally 45
static const uint8_t kRtcSclPin = 46;
static const uint32_t kRtcI2cHz = 100000;
// How often the master re-reads the RTC and logs the time.
static const uint32_t kRtcLogIntervalMs = 60000;
// The RTC keeps UTC; this POSIX TZ string is only for the time on the OLED.
static const char* const kTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";

// Only BLE advertisements with this manufacturer company ID are treated as
// race tags. Our tags send 0xFFFF; if another device with the same ID ever
// shows up, filter on the iBeacon UUID instead.
static const bool kFilterByCompanyId = true;
static const uint16_t kBeaconCompanyId = 0xFFFF;

// USB serial log. The master mirrors every log line to the display as
// DBG,<line> regardless of this flag.
static const bool kUsbLogEnabled = true;

}  // namespace hwcfg
