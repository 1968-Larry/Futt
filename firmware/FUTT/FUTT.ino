// FUTT - Free Universal Training Timer
// Photocell training timer on Heltec WiFi LoRa 32 V3 (ESP32-S3 + SX1262).
// MIT License, see LICENSE.
//
// One firmware for all units; the role is chosen at boot:
//   MASTER (finish) - the unit whose MAC matches hwcfg::kMasterMacStr.
//                     Runs the timing logic and drives the external display.
//   SPLIT           - any other unit with GPIO47 grounded.
//   START           - any other unit.
//
// Settings for your build (master ID, pins) are in hw_config.h. The code
// itself is in src/ (the Arduino IDE compiles it but shows no tabs for it);
// src/app.cpp is the entry point. See README.md and docs/.

#include "src/app.h"

void setup() {
  appSetup();
}

void loop() {
  appLoop();
}
