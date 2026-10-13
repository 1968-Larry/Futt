#pragma once
// Board bring-up for the Heltec WiFi LoRa 32 V3 and the shared hardware
// objects (radio, OLED), defined once here so every module can use them.

#include <Arduino.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>

extern SX1262 radio;
extern SSD1306Wire oled;
extern HardwareSerial DisplaySerial;  // UART1 to the external display (master)

// Powers the external rail and initializes the OLED. Call first.
void hwInitBoard();

// Starts the radio with the fixed PHY settings and the given TX power.
// Returns the RadioLib status code (RADIOLIB_ERR_NONE on success).
int hwInitRadio(int8_t txPowerDbm);

void hwReadMac(uint8_t* mac);

// Restarts the chip after flushing the serial ports.
void hwRestart();
