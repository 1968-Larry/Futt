#pragma once
// Web page on port 80: the display's own settings, the master's settings,
// result log and Google Sheets upload, master status, maintenance actions
// and the log. Reachable on the display's IP, or 192.168.4.1 when it runs
// its own access point.

void webInit();
void webTick();
