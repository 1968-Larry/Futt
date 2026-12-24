#pragma once
#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "SPI.h"

#define RADIOLIB_ERR_NONE 0
#define RADIOLIB_ERR_CRC_MISMATCH (-7)

class Module {
 public:
  Module(uint32_t cs, uint32_t irq, uint32_t rst, uint32_t gpio, SPIClass& spi) {
    (void)cs;
    (void)irq;
    (void)rst;
    (void)gpio;
    (void)spi;
  }
};

class SX1262 {
 public:
  SX1262(Module* module) { (void)module; }
  int16_t begin(float freq, float bw, uint8_t sf, uint8_t cr, uint8_t syncWord, int8_t power);
  int16_t setCRC(uint8_t len) {
    (void)len;
    return RADIOLIB_ERR_NONE;
  }
  void setDio1Action(void (*func)(void)) { dio1 = func; }
  int16_t startReceive() { return RADIOLIB_ERR_NONE; }
  int16_t sleep() { return RADIOLIB_ERR_NONE; }
  int16_t transmit(const uint8_t* data, size_t len, uint8_t addr = 0);
  size_t getPacketLength(bool update = true) {
    (void)update;
    return rx.size();
  }
  int16_t readData(uint8_t* data, size_t len);
  float getRSSI() { return -42.0f; }
  float getSNR() { return 9.5f; }
  int16_t setOutputPower(int8_t power);
  uint32_t getTimeOnAir(size_t len);

  // Simulation side
  void (*dio1)(void) = nullptr;
  std::vector<uint8_t> rx;
  std::vector<std::vector<uint8_t>> sent;
  int8_t power = 0;
  bool failPower = false;
};
