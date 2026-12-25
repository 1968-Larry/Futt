#pragma once
// Serial link to the FUTT master (docs/display-api.md).
//
// Outgoing lines go through a queue and are sent a few milliseconds apart,
// so even a full settings push never overflows the master's command queue.
// Incoming lines are parsed here: results go to the panel and the result
// log, status pushes update the status column, replies update what the
// web page shows.

#include <Arduino.h>

#include "panel.h"

struct PeerRow {
  String mac;
  String role;
  bool online;
  String lastSeenMs;
  String firmware;
  String config;
  int batteryMv;  // 0 = none reported
};

// Rough state of charge for a Li-ion cell, 0-100, from the unit's mV.
int batteryPercent(int mv);

static const int kMaxPeerRows = 8;

void linkInit(long baud);
void linkSetBaud(long baud);
void linkTick(uint32_t nowMs);

// Handles one line as if it came from the master (also used for typing
// test lines on USB serial).
void linkHandleLine(const String& line);

// Reads the master's settings and sends the ones that differ from what the
// display has stored (runs automatically at start-up and after RDY,MASTER).
void linkSyncSettings();
// Sends every stored setting (e.g. to set up a replaced master).
void linkPushAllSettings();
void linkSendSetting(int index);

// Action commands (docs/display-api.md, "Action commands").
void linkSendAction(const char* name, int value);

void linkRequestVersion();
void linkRequestPeers();
void linkRequestCourse();  // racers on course and the running time

const String& linkMasterVersion();
int linkPeerCount();
const PeerRow& linkPeer(int index);
int linkRacersOnCourse();
ClientState linkClientState();
