#pragma once
#include <stdint.h>

#include <string>

class NimBLEAdvertisedDevice {
 public:
  bool haveManufacturerData() const { return !mfg.empty(); }
  std::string getManufacturerData(uint8_t index = 0) const {
    (void)index;
    return mfg;
  }
  int getRSSI() const { return rssi; }
  std::string mfg;
  int rssi = 0;
};

class NimBLEScanCallbacks {
 public:
  virtual ~NimBLEScanCallbacks() {}
  virtual void onResult(const NimBLEAdvertisedDevice* dev) { (void)dev; }
};

class NimBLEScan {
 public:
  void setScanCallbacks(NimBLEScanCallbacks* cb, bool wantDuplicates) {
    callbacks = cb;
    (void)wantDuplicates;
  }
  void setActiveScan(bool active) { (void)active; }
  void setInterval(uint16_t v) { (void)v; }
  void setWindow(uint16_t v) { (void)v; }
  bool start(uint32_t duration, bool isContinue, bool restart) {
    (void)duration;
    (void)isContinue;
    (void)restart;
    running = true;
    return true;
  }
  bool stop() {
    running = false;
    return true;
  }
  NimBLEScanCallbacks* callbacks = nullptr;
  bool running = false;
};

class NimBLEDevice {
 public:
  static bool init(const std::string& name) {
    (void)name;
    return true;
  }
  static NimBLEScan* getScan();
  static bool deinit(bool clearAll) {
    (void)clearAll;
    return true;
  }
};
