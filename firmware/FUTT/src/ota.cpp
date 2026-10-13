#include "ota.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <WiFiManager.h>

#include <vector>

#include "ble_scan.h"
#include "display_link.h"
#include "logging.h"

void otaEnter() {
  // The display shows the newest line on top: "Flash" above "master".
  displaySendEvent("master");
  displaySendEvent("Flash");
  logMsg(LogCat::System,
         "Entering WiFi update mode - timing stopped until flashed or power-cycled");
  Serial.flush();

  bleStop();

  WiFiManager wm;
  std::vector<const char*> menu = {"wifi", "info",  "param",   "update", "close",
                                   "sep",  "erase", "restart", "exit"};
  wm.setMenu(menu);
  wm.setConfigPortalTimeout(0);  // wait as long as it takes
  wm.autoConnect("FUTT-Update");

  ArduinoOTA.setHostname("futt-master");
  ArduinoOTA.begin();
  while (true) {
    ArduinoOTA.handle();
    delay(10);
  }
}
