#pragma once
// Serial text protocol between the master and the external display
// (UART1, 115200 baud). See docs/display-api.md for the full protocol.
//
// Incoming lines are queued and handled a few per loop, so a burst (the
// display resending all its saved settings after RDY) is never dropped.

#include <stdint.h>

void displayLinkInit();
void displayLinkTick();

void displaySendReady();                  // RDY,MASTER
void displaySendEvent(const char* line);  // EVT,<line>
void displaySendDebug(const char* line);  // DBG,<line>
void displayPushQueueCount(int count);    // QUE,<n>
// RUN,<ms>[,<number>] / RUN,-: running time of the racer closest to the
// finish. tag as from formatRacerTag().
void displayPushRunning(bool running, uint32_t elapsedMs, const char* tag);
void displayPushPeerStatus(const uint8_t* mac, bool online,
                           uint16_t batteryMv);                // CLI,<mac>,<0|1>,<mV>
void displaySendMenu(bool open);                               // MENU,OPEN / MENU,CLOSE
void displaySendButton(const char* role, const char* action);  // BTN,<role>,<action>
void displaySendInputs(const char* list);                      // INP,<gpio,...|->
