#pragma once
// WiFi, network time and firmware update over WiFi.
//
// WiFiManager runs non-blocking: without a reachable saved network the
// display opens its own access point (dcfg::kApName, password
// gLocal.apPassword) at once and keeps
// working; entering a network in the portal (port 8080) connects in the
// background. NTP and ArduinoOTA start once a network is joined.

#include <Arduino.h>

// Returns true if a saved network was joined right away.
bool netInit();
void netTick();

bool netConnected();
String netAddress();  // own IP, or the access point's IP

// True once NTP has set the clock since boot.
bool netTimeFromNtp();
// True once after each completed NTP sync (the first, then about hourly).
bool netTakeNtpSync();
