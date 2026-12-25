#pragma once
// The display's own settings (not the master's), saved in flash.

#include <Arduino.h>

struct LocalSettings {
  int brightness;      // 0-255
  int rotation;        // 0-3
  long masterBaud;     // UART to the master
  bool showFlagged;    // also draw results whose identity is not confirmed (*)
  bool showRunning;    // running time of the racer closest to the finish, top row
  String apPassword;   // own access point, 8-63 characters (WPA2)
  String otaPassword;  // Arduino IDE asks for it when uploading over WiFi
};

extern LocalSettings gLocal;

void localSettingsLoad();
void localSettingsSave();

// WPA2 needs 8-63 characters.
bool localValidApPassword(const String& password);
