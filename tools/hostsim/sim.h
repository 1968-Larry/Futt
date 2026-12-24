#pragma once
// Control surface of the host simulation: a fake clock, pins, radio, BLE
// and display UART that scenarios drive and inspect.

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <string>
#include <vector>

namespace sim {

extern uint32_t nowMs;
extern bool restarted;
// ArduinoOTA.handle() throws when true, so a scenario can see that the
// master entered its OTA loop. The display calls handle() every pass.
extern bool otaHandleThrows;

void setMac(const uint8_t* mac);
void setPinLevel(uint8_t pin, int level);
// ADC reading in mV at the pin (the battery divider's output on GPIO1).
extern uint32_t gAnalogMv[64];
void fallingEdge(uint8_t pin);  // runs the pin's interrupt handler

// Hands a raw frame to the radio and raises DIO1.
void receive(const std::vector<uint8_t>& frame);
std::vector<std::vector<uint8_t>>& sentFrames();

// Delivers one iBeacon advertisement to the scan callback.
void bleAdvert(uint16_t major, uint16_t minor, int rssi, uint16_t companyId = 0xFFFF);

// Display UART
void displayInput(const std::string& line);
std::vector<std::string>& displayOutput();

// Fake DS3231 on the RTC I2C bus (stubs/Wire.h). Set before appSetup().
extern bool rtcAttached;
static const int kRtcRegCount = 19;
extern uint8_t rtcRegs[kRtcRegCount];

// Display: the next sntp_get_sync_status() reports a completed NTP sync.
extern bool ntpSyncPending;

// Setup portal (stubs/WiFiManager.h): the AP name it opened, and a form
// submit (field id -> value) delivered on the next process().
extern std::string portalApName;
extern bool portalSubmit;
extern std::map<std::string, std::string> portalValues;

void setQuiet(bool quiet);  // suppress USB serial echo

}  // namespace sim
