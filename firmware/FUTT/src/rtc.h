#pragma once
// Optional DS3231 real-time clock on the master (hwcfg::kRtcSdaPin/SclPin).
// It keeps UTC. Read at boot and every hwcfg::kRtcLogIntervalMs (each read
// is logged); in between the time is carried forward with millis(), so
// asking for it never touches the I2C bus.
//
// The race clock is still the master's millis() (see time_sync). The RTC
// only gives wall-clock time: for the OLED, the logs and the display.

#include <stddef.h>
#include <stdint.h>

void rtcInit();  // master only; probes the bus and logs what it found
void rtcTick(uint32_t nowMs);

bool rtcPresent();
// False while the oscillator-stop flag is set: the clock lost power or has
// never been set, so the time it shows is meaningless.
bool rtcValid();

// Current UTC time in seconds since 1970. False if there is no RTC.
bool rtcNow(uint32_t* epoch);

// Reads the chip now (not the carried-forward time). False on bus error.
bool rtcReadNow(uint32_t* epoch);

// Sets the clock and clears the oscillator-stop flag. False on bus error.
bool rtcSet(uint32_t epoch);

// Local time ("HH:MM:SS", hwcfg::kTimeZone) for the OLED. False if there is
// no valid time to show.
bool rtcLocalHms(char* out, size_t outLen);
