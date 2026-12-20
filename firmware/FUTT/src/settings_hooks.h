#pragma once
// Apply hooks referenced by the settings table. Each is called with the
// validated new value before it is stored (see SettingApplyFn). They are
// implemented by the modules that own the affected state; the host unit
// tests provide stand-ins.

#include <stddef.h>
#include <stdint.h>

bool hookTxPower(uint32_t raw, char* err, size_t errLen);          // radio_link.cpp
bool hookMaxBeacons(uint32_t raw, char* err, size_t errLen);       // ble_scan.cpp
bool hookMaxPeers(uint32_t raw, char* err, size_t errLen);         // peers.cpp
bool hookMaxExpected(uint32_t raw, char* err, size_t errLen);      // finish_station.cpp
bool hookMaxResults(uint32_t raw, char* err, size_t errLen);       // finish_station.cpp
bool hookMaxBests(uint32_t raw, char* err, size_t errLen);         // finish_station.cpp
bool hookTimingMode(uint32_t raw, char* err, size_t errLen);       // special_modes.cpp
bool hookSuperDebugLevel(uint32_t raw, char* err, size_t errLen);  // superdebug.cpp

// Cross-field checks for the pin settings (settings_table.cpp).
bool checkParaLaneA(uint32_t raw, char* err, size_t errLen);
bool checkParaLaneB(uint32_t raw, char* err, size_t errLen);
bool checkSpeedGate1(uint32_t raw, char* err, size_t errLen);
bool checkSpeedGate2(uint32_t raw, char* err, size_t errLen);
bool checkStartIn(uint32_t raw, char* err, size_t errLen);
