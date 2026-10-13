#pragma once
// Fixed hardware and radio configuration. Everything here is a property of
// the physical build or must be identical on every unit, which is why none
// of it is a live setting.

#include <stdint.h>

namespace hwcfg {

// The one unit whose WiFi MAC matches this becomes the master (finish
// station). It must exactly match the "My ID" line printed at boot.
static const char* const kMasterMacStr = "70AF09D43BC0";

// START vs SPLIT is chosen with a jumper: floating = START, GND = SPLIT.
static const uint8_t kSplitRolePin = 47;

// PRG/BOOT button. On START/SPLIT it simulates a photocell trigger.
static const uint8_t kButtonPin = 0;
static const uint32_t kButtonDebounceMs = 200;

// Photocell inputs (falling edge, internal pull-up). GPIO0 is not in the
// list because it is the PRG button.
static const uint8_t kPhotocellPins[] = {2, 3, 4, 5, 6, 7, 38, 39};
static const int kNumPhotocellPins = sizeof(kPhotocellPins) / sizeof(kPhotocellPins[0]);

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

// Dedicated UART to the external display (master only). GPIO41/42 are the
// JTAG pins, not the OLED pins (the OLED is on 17/18).
static const uint8_t kDisplayTxPin = 42;
static const uint8_t kDisplayRxPin = 41;
static const uint32_t kDisplayBaud = 115200;

// Only BLE advertisements with this manufacturer company ID are treated as
// race tags. Our tags send 0xFFFF; if another device with the same ID ever
// shows up, filter on the iBeacon UUID instead.
static const bool kFilterByCompanyId = true;
static const uint16_t kBeaconCompanyId = 0xFFFF;

// USB serial log. The master mirrors every log line to the display as
// DBG,<line> regardless of this flag.
static const bool kUsbLogEnabled = true;

}  // namespace hwcfg
