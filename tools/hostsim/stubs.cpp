// Implementations of the host stand-ins declared in stubs/.

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#include <FFat.h>
#include <HTTPClient.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>

#include <map>
#include <random>
#include <stdexcept>

#include "sim.h"

namespace sim {
uint32_t nowMs = 1;
bool restarted = false;
bool otaHandleThrows = true;
bool rtcAttached = false;
bool ntpSyncPending = false;
std::string portalApName;
bool portalSubmit = false;
std::map<std::string, std::string> portalValues;
uint8_t rtcRegs[kRtcRegCount];
static uint8_t gMac[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
uint32_t gAnalogMv[64];
static int gPinLevel[64];
static bool gPinDriven[64];  // externally wired level, wins over the pull-up
static void (*gIsr[64])(void);
static void (*gIsrArg[64])(void*);
static void* gIsrArgValue[64];
static int gIsrMode[64];

// Runs the pin's interrupt for a change from `from` to `to`, as the mode
// it was attached with would.
static void edge(uint8_t pin, int from, int to) {
  if (from == to) return;
  int mode = gIsrMode[pin];
  bool fire = mode == CHANGE || (mode == FALLING && to == LOW) || (mode == RISING && to == HIGH);
  if (!fire) return;
  if (gIsr[pin] != nullptr) gIsr[pin]();
  if (gIsrArg[pin] != nullptr) gIsrArg[pin](gIsrArgValue[pin]);
}
static bool gQuiet = true;
static NimBLEScan gScan;

void setMac(const uint8_t* mac) {
  memcpy(gMac, mac, 6);
}
void setPinLevel(uint8_t pin, int level) {
  int from = gPinLevel[pin];
  gPinLevel[pin] = level;
  gPinDriven[pin] = true;
  edge(pin, from, level);
}
void fallingEdge(uint8_t pin) {
  // A short low pulse, unless a test already holds the pin low (then just
  // the handler, as before).
  if (gPinLevel[pin] == LOW) {
    if (gIsr[pin] != nullptr) gIsr[pin]();
    if (gIsrArg[pin] != nullptr) gIsrArg[pin](gIsrArgValue[pin]);
    return;
  }
  gPinLevel[pin] = LOW;
  edge(pin, HIGH, LOW);
  gPinLevel[pin] = HIGH;
  edge(pin, LOW, HIGH);
}
void bleAdvert(uint16_t major, uint16_t minor, int rssi, uint16_t companyId) {
  NimBLEAdvertisedDevice dev;
  uint8_t d[25] = {0};
  d[0] = (uint8_t)companyId;
  d[1] = (uint8_t)(companyId >> 8);
  d[2] = 0x02;
  d[3] = 0x15;
  for (int i = 0; i < 16; i++) d[4 + i] = (uint8_t)(0xA0 + i);
  d[20] = (uint8_t)(major >> 8);
  d[21] = (uint8_t)major;
  d[22] = (uint8_t)(minor >> 8);
  d[23] = (uint8_t)minor;
  d[24] = 0xC5;
  dev.mfg.assign((const char*)d, sizeof(d));
  dev.rssi = rssi;
  if (gScan.callbacks != nullptr) gScan.callbacks->onResult(&dev);
}
void setQuiet(bool quiet) {
  gQuiet = quiet;
}
}  // namespace sim

// ---------- Arduino core ----------

uint32_t millis() {
  return sim::nowMs;
}
static void (*gTaskFn)(void*) = nullptr;
static void* gTaskArg = nullptr;
static uint32_t gTaskDueMs = 0;
static bool gInTask = false;
static void (*gPanelTask)(void*) = nullptr;
int gPanelLockDepth = 0;
void delay(uint32_t ms) {
  sim::nowMs += ms;
  if (gPanelTask != nullptr) {
    try {
      gPanelTask(nullptr);
    } catch (const TaskYield&) {
    }
  }
  if (gTaskFn == nullptr || (int32_t)(sim::nowMs - gTaskDueMs) < 0) return;
  void (*fn)(void*) = gTaskFn;
  gTaskFn = nullptr;
  gInTask = true;
  fn(gTaskArg);
  gInTask = false;
}
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char* name, uint32_t stack, void* arg,
                                   unsigned priority, TaskHandle_t* handle, BaseType_t core) {
  if (strcmp(name, "panel") == 0) {
    gPanelTask = fn;
    return pdPASS;
  }
  (void)stack;
  (void)priority;
  (void)handle;
  (void)core;
  if (gTaskFn != nullptr) return 0;  // one at a time is enough here
  gTaskFn = fn;
  gTaskArg = arg;
  gTaskDueMs = sim::nowMs + gHttpLatencyMs;
  return pdPASS;
}
uint32_t analogReadMilliVolts(uint8_t pin) {
  return sim::gAnalogMv[pin];
}

void pinMode(uint8_t pin, uint8_t mode) {
  if (mode == INPUT_PULLUP && !sim::gPinDriven[pin]) sim::gPinLevel[pin] = HIGH;
}
void digitalWrite(uint8_t pin, uint8_t value) {
  sim::gPinLevel[pin] = value;
}
int digitalRead(uint8_t pin) {
  return sim::gPinLevel[pin];
}
void attachInterrupt(uint8_t pin, void (*isr)(void), int mode) {
  sim::gIsrMode[pin] = mode;
  sim::gIsr[pin] = isr;
}
void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode) {
  sim::gIsrMode[pin] = mode;
  sim::gIsrArg[pin] = isr;
  sim::gIsrArgValue[pin] = arg;
}
void detachInterrupt(uint8_t pin) {
  sim::gIsr[pin] = nullptr;
  sim::gIsrArg[pin] = nullptr;
  sim::gIsrArgValue[pin] = nullptr;
}
void noInterrupts() {}
void interrupts() {}
static std::mt19937 gRng(12345);
long random(long howBig) {
  return howBig <= 0 ? 0 : (long)(gRng() % (unsigned long)howBig);
}
long random(long lo, long hi) {
  return hi <= lo ? lo : lo + random(hi - lo);
}
void randomSeed(unsigned long seed) {
  gRng.seed((unsigned)seed);
}
uint32_t esp_random() {
  return (uint32_t)gRng();
}

EspClass ESP;
void EspClass::restart() {
  sim::restarted = true;
  throw std::runtime_error("ESP.restart()");
}
uint32_t EspClass::getFreeHeap() {
  return 200000;
}

int esp_read_mac(uint8_t* mac, esp_mac_type_t type) {
  (void)type;
  memcpy(mac, sim::gMac, 6);
  return 0;
}

// ---------- Serial ----------

HardwareSerial Serial(0);
HardwareSerial Serial1(1);
WiFiClass WiFi;
VirtualMatrixPanel* gLastPanel = nullptr;
WebServer* gLastWebServer = nullptr;
FFatFS FFat;
std::vector<std::string> gHttpPosts;
int gHttpNextCode = 302;
uint32_t gHttpLatencyMs = 0;

int HTTPClient::POST(const String& payload) {
  if (!gInTask) sim::nowMs += gHttpLatencyMs;
  gHttpPosts.push_back(payload.str());
  return gHttpNextCode;
}

void configTzTime(const char* tz, const char* s1, const char* s2, const char* s3) {
  (void)tz;
  (void)s1;
  (void)s2;
  (void)s3;
}

void HardwareSerial::begin(unsigned long baud, uint32_t config, int8_t rxPin, int8_t txPin) {
  (void)baud;
  (void)config;
  (void)rxPin;
  (void)txPin;
}
int HardwareSerial::available() {
  return (int)input.size();
}
int HardwareSerial::read() {
  if (input.empty()) return -1;
  int c = (unsigned char)input[0];
  input.erase(0, 1);
  return c;
}
void HardwareSerial::emit(const char* text) {
  for (const char* p = text; *p; p++) {
    if (*p == '\n') {
      if (!partial.empty() && partial.back() == '\r') partial.pop_back();
      lines.push_back(partial);
      if (uart_ == 0 && !sim::gQuiet) ::printf("    | %s\n", partial.c_str());
      partial.clear();
    } else {
      partial += *p;
    }
  }
}
size_t HardwareSerial::print(const char* text) {
  emit(text);
  return strlen(text);
}
size_t HardwareSerial::println(const char* text) {
  emit(text);
  emit("\n");
  return strlen(text) + 1;
}
size_t HardwareSerial::println() {
  emit("\n");
  return 1;
}
size_t HardwareSerial::printf(const char* fmt, ...) {
  char buf[512];
  va_list args;
  va_start(args, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  emit(buf);
  return n < 0 ? 0 : (size_t)n;
}

// ---------- Radio ----------

int16_t SX1262::begin(float freq, float bw, uint8_t sf, uint8_t cr, uint8_t syncWord, int8_t pwr) {
  (void)freq;
  (void)bw;
  (void)sf;
  (void)cr;
  (void)syncWord;
  power = pwr;
  return RADIOLIB_ERR_NONE;
}

// LoRa time on air, SF7 / BW125 / CR4-7 / explicit header / CRC / 8 preamble.
uint32_t SX1262::getTimeOnAir(size_t len) {
  const double tsymUs = 1024.0;
  int bits = 8 * (int)len + 16 - 4 * 7 + 8 + 20;
  int blocks = bits > 0 ? (bits + 19) / 20 : 0;
  double symbols = 8 + 4.25 + 8 + blocks * 7;
  return (uint32_t)(symbols * tsymUs);
}

int16_t SX1262::transmit(const uint8_t* data, size_t len, uint8_t addr) {
  (void)addr;
  sent.push_back(std::vector<uint8_t>(data, data + len));
  sim::nowMs += getTimeOnAir(len) / 1000;
  if (dio1 != nullptr) dio1();  // TxDone shares DIO1
  return RADIOLIB_ERR_NONE;
}

int16_t SX1262::readData(uint8_t* data, size_t len) {
  size_t n = len < rx.size() ? len : rx.size();
  memcpy(data, rx.data(), n);
  rx.clear();
  return RADIOLIB_ERR_NONE;
}

int16_t SX1262::setOutputPower(int8_t pwr) {
  if (failPower) return -13;
  power = pwr;
  return RADIOLIB_ERR_NONE;
}

// ---------- Display, BLE, OTA, NVS ----------

const uint8_t ArialMT_Plain_10[] = {0};
void SSD1306Wire::drawString(int16_t x, int16_t y, const char* text) {
  (void)x;
  int row = y / 12;
  if (row > 4) row = 4;
  snprintf(rows[row], sizeof(rows[row]), "%s", text);
}

NimBLEScan* NimBLEDevice::getScan() {
  return &sim::gScan;
}

ArduinoOTAClass ArduinoOTA;
void ArduinoOTAClass::handle() {
  if (sim::otaHandleThrows) throw std::runtime_error("OTA loop entered");
}

static std::map<std::string, std::string> gNvs;
bool Preferences::begin(const char* name, bool readOnly, const char* partition) {
  (void)partition;
  ns_ = name;
  readOnly_ = readOnly;
  if (!readOnly) return true;
  std::string prefix = ns_ + "/";
  for (const auto& kv : gNvs) {
    if (kv.first.compare(0, prefix.size(), prefix) == 0) return true;
  }
  return false;
}
bool Preferences::clear() {
  std::string prefix = ns_ + "/";
  for (auto it = gNvs.begin(); it != gNvs.end();) {
    it = it->first.compare(0, prefix.size(), prefix) == 0 ? gNvs.erase(it) : std::next(it);
  }
  return true;
}
size_t Preferences::getBytesLength(const char* key) {
  auto it = gNvs.find(full(key));
  return it == gNvs.end() ? 0 : it->second.size();
}
size_t Preferences::getBytes(const char* key, void* buf, size_t maxLen) {
  auto it = gNvs.find(full(key));
  if (it == gNvs.end() || it->second.size() > maxLen) return 0;
  memcpy(buf, it->second.data(), it->second.size());
  return it->second.size();
}
size_t Preferences::putBytes(const char* key, const void* value, size_t len) {
  if (readOnly_) return 0;
  gNvs[full(key)].assign((const char*)value, len);
  return len;
}
long long Preferences::getNum(const char* key, long long def) {
  auto it = gNvs.find(full(key));
  return it == gNvs.end() ? def : atoll(it->second.c_str());
}
size_t Preferences::putNum(const char* key, long long v) {
  if (readOnly_) return 0;
  gNvs[full(key)] = std::to_string(v);
  return sizeof(v);
}
String Preferences::getString(const char* key, const String& def) {
  auto it = gNvs.find(full(key));
  return it == gNvs.end() ? def : String(it->second);
}
size_t Preferences::putString(const char* key, const String& v) {
  if (readOnly_) return 0;
  gNvs[full(key)] = v.str();
  return v.length();
}
