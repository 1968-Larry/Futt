#pragma once
#include <stdint.h>
enum OLEDDISPLAY_GEOMETRY { GEOMETRY_128_64 };
extern const uint8_t ArialMT_Plain_10[];
class SSD1306Wire {
 public:
  SSD1306Wire(uint8_t address, int sda, int scl, OLEDDISPLAY_GEOMETRY g) {
    (void)address;
    (void)sda;
    (void)scl;
    (void)g;
  }
  bool init() { return true; }
  void setContrast(uint8_t c) { (void)c; }
  void flipScreenVertically() {}
  void clear() {}
  void setFont(const uint8_t* font) { (void)font; }
  // The real library takes const String&; char arrays convert implicitly.
  void drawString(int16_t x, int16_t y, const char* text);
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
  }
  void display() { draws++; }
  void displayOff() {}
  int draws = 0;
  char rows[5][40] = {};
};
