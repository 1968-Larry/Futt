#pragma once
// Host stand-in for the ESP32 TwoWire with a fake DS3231 at 0x68 that is
// present when sim::rtcAttached is set. Its registers do not tick.
#include <stddef.h>
#include <stdint.h>

#include "sim.h"

class TwoWire {
 public:
  explicit TwoWire(uint8_t bus) { (void)bus; }
  bool begin(int sda, int scl, uint32_t frequency) {
    (void)sda;
    (void)scl;
    (void)frequency;
    return true;
  }
  void beginTransmission(uint8_t address) {
    address_ = address;
    txLen_ = 0;
  }
  size_t write(uint8_t b) {
    if (txLen_ < sizeof(tx_)) tx_[txLen_++] = b;
    return 1;
  }
  uint8_t endTransmission(bool sendStop = true) {
    (void)sendStop;
    if (!present(address_)) return 2;  // address NACK
    if (txLen_ > 0) {
      ptr_ = tx_[0];
      for (size_t i = 1; i < txLen_; i++) sim::rtcRegs[ptr_++ % sim::kRtcRegCount] = tx_[i];
    }
    return 0;
  }
  size_t requestFrom(uint16_t address, size_t size, bool sendStop) {
    (void)sendStop;
    return present((uint8_t)address) ? size : 0;
  }
  int read() { return sim::rtcRegs[ptr_++ % sim::kRtcRegCount]; }

 private:
  static bool present(uint8_t address) { return address == 0x68 && sim::rtcAttached; }
  uint8_t address_ = 0;
  uint8_t tx_[32] = {};
  size_t txLen_ = 0;
  uint8_t ptr_ = 0;
};
