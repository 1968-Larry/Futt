// FUTT display - Free Universal Training Timer
// Results display on an Adafruit Matrix Portal S3 with a 64x32 HUB75 panel,
// connected to the FUTT master over a serial link (docs/display-api.md).
// MIT License, see LICENSE.
//
// Board: Adafruit Matrix Portal S3, partition scheme
// "TinyUF2 8MB (2MB APP/3.7MB FATFS)" (results are stored on the FAT
// partition). Build settings are in display_config.h; the code is in src/.

#include "display_config.h"
#include "src/local_settings.h"
#include "src/logbuf.h"
#include "src/master_link.h"
#include "src/master_settings.h"
#include "src/menu.h"
#include "src/net.h"
#include "src/panel.h"
#include "src/results.h"
#include "src/web_ui.h"

// Lines typed on USB serial are handled as if they came from the master,
// e.g. "EVT,38.09 22", for testing without a master.
static String gUsbLine;

static void pollUsbSerial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (gUsbLine.length() > 0) {
        Serial.println();
        linkHandleLine(gUsbLine);
        gUsbLine = "";
      }
    } else if (c == 8 || c == 127) {
      if (gUsbLine.length() > 0) {
        gUsbLine.remove(gUsbLine.length() - 1);
        Serial.print("\b \b");
      }
    } else if (c >= 32 && c <= 126) {
      gUsbLine += c;
      Serial.print(c);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  logLine("SYS", "FUTT display " DISPLAY_FW_VERSION " starting");

  localSettingsLoad();
  msLoad();

  // The master sends RDY,MASTER once when it starts; listen before anything
  // slow so it is not missed.
  linkInit(gLocal.masterBaud);

  if (!panelInit(gLocal.brightness, gLocal.rotation)) {
    logLine("SYS", "ERROR: panel init failed");
  }
  panelBootMessage("FUTT " DISPLAY_FW_VERSION, "STARTING...");

  resultsInit();
  bool online = netInit();
  panelBootMessage(online ? "WIFI OK" : String("AP: ") + dcfg::kApName, netAddress());
  webInit();

  // In case RDY,MASTER came before we listened: compare settings now. A
  // master that is not running yet will send RDY,MASTER later.
  linkRequestVersion();
  linkSyncSettings();
  linkRequestCourse();  // racers may be on course if only the display restarted
  logLine("SYS", "Ready");
}

void loop() {
  uint32_t now = millis();
  linkTick(now);
  webTick();
  netTick();
  resultsTick(now);
  menuTick(now);
  pollUsbSerial();
  delay(2);
}
