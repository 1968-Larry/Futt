#include "net.h"

#include <ArduinoOTA.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_sntp.h>
#include <time.h>

#include "../display_config.h"
#include "local_settings.h"
#include "logbuf.h"

static WiFiManager gWifiManager;
static bool gOnlineServicesStarted = false;
static bool gNtpEverSynced = false;
static bool gNtpSyncEvent = false;

bool netConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String netAddress() {
  return netConnected() ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
}

// NTP, the WiFiManager admin page and ArduinoOTA, once a network is joined.
static void startOnlineServices() {
  if (gOnlineServicesStarted || !netConnected()) return;
  gOnlineServicesStarted = true;

  configTzTime(dcfg::kTimeZone, "pool.ntp.org", "time.google.com");
  logLine("WIFI", "Connected, IP " + WiFi.localIP().toString() + " - NTP started");

  gWifiManager.startWebPortal();
  logLine("WEB", "WiFi settings on port 8080");

  ArduinoOTA.setHostname(dcfg::kHostname);
  ArduinoOTA.setPassword(gLocal.otaPassword.c_str());
  ArduinoOTA.onStart([]() { logLine("OTA", "Upload starting"); });
  ArduinoOTA.onEnd([]() { logLine("OTA", "Upload done"); });
  ArduinoOTA.onError([](ota_error_t e) { logLine("OTA", "Error " + String((unsigned)e)); });
  ArduinoOTA.begin();
  logLine("OTA", String("Ready as ") + dcfg::kHostname);
}

bool netInit() {
  gWifiManager.setHttpPort(8080);
  gWifiManager.setConfigPortalBlocking(false);
  gWifiManager.setConfigPortalTimeout(0);
  bool connected = gWifiManager.autoConnect(dcfg::kApName, gLocal.apPassword.c_str());
  if (!connected) {
    logLine("WIFI", String("No saved network - own access point '") + dcfg::kApName +
                        "' and WiFi setup on port 8080");
  }
  startOnlineServices();
  return connected;
}

bool netTimeFromNtp() {
  return gNtpEverSynced;
}

bool netTakeNtpSync() {
  bool event = gNtpSyncEvent;
  gNtpSyncEvent = false;
  return event;
}

void netTick() {
  gWifiManager.process();  // required for the non-blocking portal
  startOnlineServices();
  if (gOnlineServicesStarted) {
    ArduinoOTA.handle();
    // Reading the status resets it, so COMPLETED is seen once per sync.
    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
      if (!gNtpEverSynced) logLine("WIFI", "Time set by NTP");
      gNtpEverSynced = true;
      gNtpSyncEvent = true;
    }
  }
}
