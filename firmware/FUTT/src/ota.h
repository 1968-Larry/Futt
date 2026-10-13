#pragma once
// Firmware update over WiFi (SET,<seq>,OTAMODE,1 on the display link).
//
// Stops BLE (it shares the 2.4 GHz radio with WiFi), joins the saved WiFi
// network or opens the "FUTT-Update" setup portal, then waits for an
// ArduinoOTA upload as "futt-master". Timing is stopped until the
// unit is flashed (it restarts by itself) or power-cycled. Saved WiFi
// credentials are kept.

void otaEnter();  // never returns
