#include "panel.h"

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#include <Fonts/TomThumb.h>

#include "../display_config.h"
#include "logbuf.h"

static MatrixPanel_I2S_DMA* gDma = nullptr;
static VirtualMatrixPanel* gPanel = nullptr;

static const int kRows = 4;
static const int kRowHeight = 8;
static String gRows[kRows];
static String gRunning;

static bool gMenuShown = false;
static String gMenuText[kMenuLines];
static MenuColor gMenuColor[kMenuLines];
static int gMenuCount = 0;

static ClientState gClients = ClientState::None;
static int gRacers = 0;
static bool gShowRacers = true;

bool panelInit(int brightness, int rotation) {
  // Matrix Portal S3 HUB75 wiring.
  HUB75_I2S_CFG::i2s_pins pins = {42, 41, 40, 38, 39, 37, 45, 36, 48, 35, -1, 47, 14, 2};

  // The 1/4-scan panel is driven as a double-width, half-height panel and
  // remapped by VirtualMatrixPanel.
  HUB75_I2S_CFG config(dcfg::kPanelWidth * 2, dcfg::kPanelHeight / 2, 1, pins);
  config.driver = HUB75_I2S_CFG::FM6126A;
  config.clkphase = false;
  config.latch_blanking = 1;
  config.double_buff = true;
  config.min_refresh_rate = 200;
  config.setPixelColorDepthBits(5);

  gDma = new MatrixPanel_I2S_DMA(config);
  if (!gDma->begin()) return false;
  gDma->setBrightness8(brightness);

  gPanel = new VirtualMatrixPanel(*gDma, 1, 1, dcfg::kPanelWidth, dcfg::kPanelHeight,
                                  CHAIN_TOP_LEFT_DOWN);
  gPanel->setPhysicalPanelScanRate(FOUR_SCAN_32PX_HIGH);
  gPanel->clearScreen();
  gPanel->setRotation(rotation);
  gPanel->setTextSize(1);
  gPanel->setTextWrap(false);
  return true;
}

void panelSetBrightness(int brightness) {
  if (gDma != nullptr) gDma->setBrightness8(brightness);
}

void panelSetRotation(int rotation) {
  if (gPanel != nullptr) gPanel->setRotation(rotation);
}

void panelBootMessage(const String& line1, const String& line2) {
  if (gPanel == nullptr) return;
  gPanel->fillScreen(0);
  gPanel->setFont(&TomThumb);
  gPanel->setTextColor(gPanel->color565(0, 255, 0));
  gPanel->setCursor(1, 6);
  gPanel->print(line1);
  gPanel->setTextColor(gPanel->color565(120, 200, 0));
  gPanel->setCursor(1, 14);
  gPanel->print(line2);
  gPanel->setFont(nullptr);
  gPanel->flipDMABuffer();
}

// Paraslalom rows are coloured by meaning: winner ("A 14.05", "B WIN")
// green, loser ("B +0.87") red.
static int paraRowClass(const String& text) {
  if (text.length() < 3 || text.charAt(1) != ' ') return 0;
  char lane = text.charAt(0);
  if (lane != 'A' && lane != 'B') return 0;
  return text.charAt(2) == '+' ? 2 : 1;
}

static void drawStatusColumn() {
  const int x = dcfg::kPanelWidth - 2;
  uint16_t color = 0;
  if (gClients == ClientState::All) color = gPanel->color565(0, 255, 0);
  if (gClients == ClientState::Partial) color = gPanel->color565(255, 140, 0);
  if (gClients == ClientState::LowBattery) color = gPanel->color565(255, 0, 0);
  gPanel->fillRect(x, 0, 2, 2, color);

  if (!gShowRacers) return;
  for (int i = 0; i < gRacers; i++) {
    int top = dcfg::kPanelHeight - 2 - i * 4;
    if (top < 4) break;  // keep the client indicator free
    gPanel->fillRect(x, top, 2, 2, gPanel->color565(255, 255, 255));
  }
}

static uint16_t menuColor(MenuColor c) {
  switch (c) {
    case MenuColor::Title:
      return gPanel->color565(255, 200, 0);
    case MenuColor::Value:
      return gPanel->color565(0, 255, 0);
    case MenuColor::Pending:
      return gPanel->color565(255, 140, 0);
    case MenuColor::Good:
      return gPanel->color565(0, 200, 255);
    case MenuColor::Bad:
      return gPanel->color565(255, 40, 40);
    case MenuColor::Hint:
      return gPanel->color565(100, 100, 100);
    default:
      return gPanel->color565(255, 255, 255);
  }
}

static void drawMenu() {
  gPanel->fillScreen(0);
  gPanel->setFont(&TomThumb);
  for (int i = 0; i < gMenuCount; i++) {
    if (gMenuText[i].length() == 0) continue;
    gPanel->setTextColor(menuColor(gMenuColor[i]));
    gPanel->setCursor(0, 6 + i * 6);
    gPanel->print(gMenuText[i]);
  }
  gPanel->setFont(nullptr);
  gPanel->flipDMABuffer();
}

static void redraw() {
  if (gPanel == nullptr) return;
  if (gMenuShown) {
    drawMenu();
    return;
  }
  gPanel->setFont(nullptr);
  gPanel->fillScreen(0);
  static const uint8_t kAge[kRows][3] = {
      {0, 255, 0}, {100, 200, 0}, {200, 100, 0}, {100, 100, 100}};
  int top = 0;  // first panel row for results
  if (gRunning.length() > 0) {
    gPanel->setTextColor(gPanel->color565(255, 255, 255));
    gPanel->setCursor(0, 0);
    gPanel->print(gRunning);
    top = 1;
  }
  for (int row = 0; row + top < kRows; row++) {
    if (gRows[row].length() == 0) continue;
    int cls = paraRowClass(gRows[row]);
    uint16_t color;
    if (cls == 1) {
      color = gPanel->color565(0, 255, 0);
    } else if (cls == 2) {
      color = gPanel->color565(255, 40, 40);
    } else {
      color = gPanel->color565(kAge[row][0], kAge[row][1], kAge[row][2]);
    }
    gPanel->setTextColor(color);
    gPanel->setCursor(0, (row + top) * kRowHeight);
    gPanel->print(gRows[row]);
  }
  drawStatusColumn();
  gPanel->flipDMABuffer();
}

void panelAddLine(const String& text) {
  for (int i = kRows - 1; i > 0; i--) gRows[i] = gRows[i - 1];
  gRows[0] = text;
  redraw();
}

void panelSetRunning(const String& text) {
  if (text == gRunning) return;
  gRunning = text;
  if (!gMenuShown) redraw();
}

void panelSetStatus(ClientState clients, int racersOnCourse, bool showRacers) {
  if (clients == gClients && racersOnCourse == gRacers && showRacers == gShowRacers) return;
  gClients = clients;
  gRacers = racersOnCourse;
  gShowRacers = showRacers;
  redraw();
}

void panelShowMenu(const String* lines, const MenuColor* colors, int count) {
  if (count > kMenuLines) count = kMenuLines;
  bool same = gMenuShown && count == gMenuCount;
  for (int i = 0; i < count && same; i++) {
    same = gMenuText[i] == lines[i] && gMenuColor[i] == colors[i];
  }
  if (same) return;
  for (int i = 0; i < count; i++) {
    gMenuText[i] = lines[i];
    gMenuColor[i] = colors[i];
  }
  gMenuCount = count;
  gMenuShown = true;
  redraw();
}

void panelHideMenu() {
  if (!gMenuShown) return;
  gMenuShown = false;
  redraw();
}
