#pragma once
#include <stdint.h>
struct GFXfont;
struct HUB75_I2S_CFG {
  struct i2s_pins {
    int8_t r1, g1, b1, r2, g2, b2, a, b, c, d, e, lat, oe, clk;
  };
  enum shift_driver { SHIFTREG = 0, FM6124, FM6126A, ICN2038S, MBI5124, SM5266P };
  HUB75_I2S_CFG(uint16_t w, uint16_t h, uint16_t chain, i2s_pins p)
      : mx_width(w), mx_height(h), chain_length(chain), gpio(p) {}
  void setPixelColorDepthBits(uint8_t bits) { (void)bits; }
  uint16_t mx_width, mx_height, chain_length;
  i2s_pins gpio;
  shift_driver driver = SHIFTREG;
  bool clkphase = true;
  uint8_t latch_blanking = 1;
  bool double_buff = false;
  uint16_t min_refresh_rate = 60;
};
class MatrixPanel_I2S_DMA {
 public:
  explicit MatrixPanel_I2S_DMA(const HUB75_I2S_CFG& cfg) { (void)cfg; }
  bool begin() { return true; }
  void setBrightness8(uint8_t b) { brightness = b; }
  uint8_t brightness = 0;
};
