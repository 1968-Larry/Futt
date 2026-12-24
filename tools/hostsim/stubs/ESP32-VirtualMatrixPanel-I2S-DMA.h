#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "ESP32-HUB75-MatrixPanel-I2S-DMA.h"
#include "WString.h"
enum PANEL_CHAIN_TYPE { CHAIN_NONE, CHAIN_TOP_LEFT_DOWN };
enum PANEL_SCAN_RATE { NORMAL_TWO_SCAN, FOUR_SCAN_32PX_HIGH };
class VirtualMatrixPanel;
extern VirtualMatrixPanel* gLastPanel;  // simulation: the panel the firmware created
class VirtualMatrixPanel {
 public:
  VirtualMatrixPanel(MatrixPanel_I2S_DMA& d, int rows, int cols, int w, int h, PANEL_CHAIN_TYPE t) {
    (void)d;
    (void)rows;
    (void)cols;
    (void)w;
    (void)h;
    (void)t;
    gLastPanel = this;
  }
  void setPhysicalPanelScanRate(PANEL_SCAN_RATE r) { (void)r; }
  void clearScreen() {}
  void fillScreen(uint16_t c) {
    (void)c;
    frame.clear();
  }
  void setRotation(int r) { rotation = r; }
  void setTextSize(int s) { (void)s; }
  void setTextWrap(bool w) { (void)w; }
  void setTextColor(uint16_t c) { (void)c; }
  void setFont(const GFXfont* f) { (void)f; }
  void setCursor(int x, int y) {
    (void)x;
    (void)y;
  }
  void print(const String& s) { frame.push_back(s.str()); }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)c;
  }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  }
  void flipDMABuffer() { shown = frame; }
  int rotation = 0;
  std::vector<std::string> frame;
  std::vector<std::string> shown;  // text drawn in the last completed frame
};
