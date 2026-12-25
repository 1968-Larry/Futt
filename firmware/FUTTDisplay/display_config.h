#pragma once
// Build settings for the FUTT display (Adafruit Matrix Portal S3 + HUB75).

#include <stdint.h>

#define DISPLAY_FW_VERSION "1.10.0"

namespace dcfg {

// A START/SPLIT battery below this (mV) is shown as low: a red status dot
// and LOW in the menu and on the web page. Same mark as the units use.
static const int kBatteryLowMv = 3450;


// 64x32 HUB75 panel with an FM6126A driver and 1/4 scan (FOUR_SCAN_32PX_HIGH).
// Change the scan type in panel.cpp if your panel differs.
static const int kPanelWidth = 64;
static const int kPanelHeight = 32;

// Dedicated UART to the FUTT master (UART1).
static const uint8_t kMasterRxPin = 8;
static const uint8_t kMasterTxPin = 18;
static const long kDefaultMasterBaud = 115200;

// Network names. The access point is used when no saved WiFi is reachable.
static const char* const kApName = "FUTT-Display";
static const char* const kHostname = "futt-display";

// Default password for the access point and for uploads over WiFi (OTA).
// Both are changed on the web page and kept in flash; this value is only
// used until then, and again after the display's flash is erased.
static const char* const kDefaultPassword = "password";

// Time zone for result timestamps (POSIX TZ string; Sweden).
static const char* const kTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";

}  // namespace dcfg
