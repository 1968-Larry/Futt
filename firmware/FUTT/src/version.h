#pragma once

// Firmware version, shown on the OLED, in the boot banner and reported to
// the master by every client (see GET,<seq>,PEERS on the display link).
#define FW_VERSION_MAJOR 1
#define FW_VERSION_MINOR 11
#define FW_VERSION_PATCH 1
#define FW_VERSION_STRING "1.11.1"

// LoRa frame format version. It is the first byte of every frame. Units
// running a different value cannot understand each other, so ALL units
// (master, START, SPLIT) must run firmware with the same value. The high
// bit is set on purpose: frames from firmware before 1.5 start with a message type in the
// range 2..9, so they can never be mistaken for a current frame and are
// reported as "old firmware" instead.
#define LORA_PROTOCOL_VERSION 0xA3
