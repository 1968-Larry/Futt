#include "oled.h"

#include <stdio.h>
#include <string.h>

#include "../hw_config.h"
#include "battery.h"
#include "board.h"
#include "config_sync.h"
#include "device.h"
#include "peers.h"
#include "radio_link.h"
#include "rtc.h"
#include "settings_table.h"
#include "text_format.h"
#include "time_sync.h"
#include "version.h"

static const int kLines = 5;
static const int kLineLen = 32;

static char gLastEvent[kLineLen] = "No events yet";
static char gShown[kLines][kLineLen];
static bool gEverDrawn = false;
static uint32_t gLastDrawMs = 0;

void oledSetLastEvent(const char* text) {
  copyText(gLastEvent, sizeof(gLastEvent), text);
}

static void buildLines(char lines[kLines][kLineLen]) {
  snprintf(lines[0], kLineLen, "ID: %s V:%s", gDevice.id + 6, FW_VERSION_STRING);

  if (isMaster()) {
    char clock[12];
    if (rtcLocalHms(clock, sizeof(clock))) {
      snprintf(lines[1], kLineLen, "Role: MASTER  %s", clock);
    } else if (rtcPresent()) {
      snprintf(lines[1], kLineLen, "Role: MASTER  --:--:--");
    } else {
      snprintf(lines[1], kLineLen, "Role: MASTER");
    }
    snprintf(lines[2], kLineLen, "Clients online: %d", peersOnlineCount());
  } else {
    const char* cfgState = !timeMasterEverHeard()     ? ""
                           : configSyncClientInSync() ? " cfg OK"
                                                      : " cfg PENDING";
    snprintf(lines[1], kLineLen, "Role: %s%s", roleName(gDevice.role), cfgState);
    char batt[16] = "";
    uint16_t mv = batteryMv();
    if (mv > 0) {
      snprintf(batt, sizeof(batt), "  %s%u%%", mv < hwcfg::kBatteryLowMv ? "LOW " : "",
               (unsigned)batteryPercent(mv));
    }
    if (!timeMasterEverHeard()) {
      snprintf(lines[2], kLineLen, "NO MASTER FOUND%s", batt);
    } else {
      snprintf(lines[2], kLineLen, "Master: %s%s", peersMasterOnline() ? "ONLINE" : "OFFLINE",
               batt);
    }
  }

  if (radioReliableBusy()) {
    snprintf(lines[3], kLineLen, "Sending... (%u/%lu)", radioReliableAttempt(),
             (unsigned long)cfg.maxRetries);
  } else if (!timeIsSynced()) {
    snprintf(lines[3], kLineLen, "NOT SYNCED YET");
  } else {
    snprintf(lines[3], kLineLen, "Ready");
  }

  copyText(lines[4], kLineLen, gLastEvent);
}

void oledTick(uint32_t nowMs) {
  char lines[kLines][kLineLen];
  memset(lines, 0, sizeof(lines));  // compared byte for byte below
  buildLines(lines);
  if (gEverDrawn && memcmp(lines, gShown, sizeof(gShown)) == 0) return;
  if (gEverDrawn && (uint32_t)(nowMs - gLastDrawMs) < cfg.oledMinMs) return;

  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  static const int16_t kRowY[kLines] = {0, 12, 24, 36, 50};
  for (int i = 0; i < kLines; i++) oled.drawString(0, kRowY[i], lines[i]);
  oled.display();

  memcpy(gShown, lines, sizeof(gShown));
  gEverDrawn = true;
  gLastDrawMs = nowMs;
}
