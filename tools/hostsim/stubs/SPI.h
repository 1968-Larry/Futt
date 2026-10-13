#pragma once
#include <stdint.h>
#define HSPI 2
class SPIClass {
 public:
  explicit SPIClass(uint8_t bus) { (void)bus; }
  void begin(int8_t sck, int8_t miso, int8_t mosi, int8_t ss) {
    (void)sck;
    (void)miso;
    (void)mosi;
    (void)ss;
  }
};
