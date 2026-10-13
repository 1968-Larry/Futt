// FUTT BLE signal tester for Heltec WiFi LoRa 32 V3. MIT License.
//
// A standalone tool, separate from the timing firmware: flash it on a
// spare board to check tag range, antenna orientation or shielding. It
// shows a live RSSI reading per tag on the OLED and on USB serial, so you
// can move things around and watch the numbers change.
//
// Per tag (up to kMaxTracked at a time): latest RSSI, smoothed RSSI (same
// smoothing as the timing firmware's default RSSIALPHA), min/max since the
// last reset, and time since last heard. Press PRG to reset min/max.
//
// Only iBeacon advertisements with company ID kCompanyId are shown, like in
// the timing firmware. Set kFilterByCompanyId to false to see all iBeacons.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <SSD1306Wire.h>

static const bool kFilterByCompanyId = true;
static const uint16_t kCompanyId = 0xFFFF;
static const int kMaxTracked = 5;
static const uint32_t kForgetAfterMs = 5000;
static const float kRssiAlpha = 0.3f;
static const uint32_t kSerialIntervalMs = 500;
static const uint32_t kOledIntervalMs = 300;
static const uint8_t kButtonPin = 0;
static const uint8_t kVextPin = 36;
static const uint8_t kOledResetPin = 21;

SSD1306Wire oled(0x3C, 17, 18, GEOMETRY_128_64);

struct Tracked {
  bool inUse;
  uint16_t major;
  uint16_t minor;
  float smoothed;
  int raw;
  int minRssi;
  int maxRssi;
  uint32_t lastSeenMs;
};

// Written by the BLE task, read by the loop: guarded by a spinlock.
static portMUX_TYPE gLock = portMUX_INITIALIZER_UNLOCKED;
static Tracked gTracked[kMaxTracked];

static uint32_t gLastSerialMs = 0;
static uint32_t gLastOledMs = 0;
static bool gLastButton = HIGH;

static Tracked* findOrAddLocked(uint16_t major, uint16_t minor) {
  int freeSlot = -1;
  for (int i = 0; i < kMaxTracked; i++) {
    if (gTracked[i].inUse && gTracked[i].major == major && gTracked[i].minor == minor) {
      return &gTracked[i];
    }
    if (!gTracked[i].inUse && freeSlot < 0) freeSlot = i;
  }
  if (freeSlot < 0) return nullptr;  // full until a tag is forgotten
  Tracked& t = gTracked[freeSlot];
  t.inUse = true;
  t.major = major;
  t.minor = minor;
  t.raw = 0;
  t.smoothed = 0;
  t.minRssi = 0;
  t.maxRssi = 0;
  t.lastSeenMs = 0;  // 0 = no reading yet
  return &t;
}

// iBeacon manufacturer data: [0-1] company ID (little endian), [2] 0x02,
// [3] 0x15, [4-19] UUID, [20-21] major, [22-23] minor (big endian).
class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (!dev->haveManufacturerData()) return;
    std::string md = dev->getManufacturerData();
    if (md.length() < 25) return;
    const uint8_t* d = (const uint8_t*)md.data();
    if (kFilterByCompanyId && (uint16_t)(d[0] | (d[1] << 8)) != kCompanyId) return;
    if (d[2] != 0x02 || d[3] != 0x15) return;
    uint16_t major = (uint16_t)((d[20] << 8) | d[21]);
    uint16_t minor = (uint16_t)((d[22] << 8) | d[23]);
    int rssi = dev->getRSSI();
    uint32_t now = millis();

    portENTER_CRITICAL(&gLock);
    Tracked* t = findOrAddLocked(major, minor);
    if (t != nullptr) {
      if (t->lastSeenMs == 0) {
        t->smoothed = rssi;
        t->minRssi = rssi;
        t->maxRssi = rssi;
      } else {
        t->smoothed = kRssiAlpha * rssi + (1.0f - kRssiAlpha) * t->smoothed;
        if (rssi < t->minRssi) t->minRssi = rssi;
        if (rssi > t->maxRssi) t->maxRssi = rssi;
      }
      t->raw = rssi;
      t->lastSeenMs = now == 0 ? 1 : now;
    }
    portEXIT_CRITICAL(&gLock);
  }
};

static void initBoard() {
  Serial.begin(115200);
  pinMode(kVextPin, OUTPUT);
  digitalWrite(kVextPin, LOW);  // power the OLED (dim without it)
  delay(50);
  pinMode(kOledResetPin, OUTPUT);
  digitalWrite(kOledResetPin, HIGH);
  delay(1);
  digitalWrite(kOledResetPin, LOW);
  delay(20);
  digitalWrite(kOledResetPin, HIGH);
  oled.init();
  oled.setContrast(255);
  oled.flipScreenVertically();
}

void setup() {
  initBoard();
  pinMode(kButtonPin, INPUT_PULLUP);

  Serial.println("========================================");
  Serial.println("BLE signal tester - press PRG to reset min/max");
  Serial.println("========================================");

  NimBLEDevice::init("");
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(new ScanCallbacks(), true);  // report every advertisement
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  bool started = scan->start(0, false, true);  // 0 = scan forever
  Serial.printf("BLE scan %s\n", started ? "started" : "FAILED to start");

  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  oled.drawString(0, 0, "BLE signal tester");
  oled.drawString(0, 12, "Scanning...");
  oled.display();
}

void loop() {
  uint32_t now = millis();

  bool button = digitalRead(kButtonPin);
  bool resetPressed = button == LOW && gLastButton == HIGH;
  gLastButton = button;

  // Work on a snapshot so nothing slow happens under the lock.
  Tracked snap[kMaxTracked];
  portENTER_CRITICAL(&gLock);
  for (int i = 0; i < kMaxTracked; i++) {
    Tracked& t = gTracked[i];
    if (t.inUse && (uint32_t)(now - t.lastSeenMs) > kForgetAfterMs && t.lastSeenMs <= now) {
      t.inUse = false;
    }
    if (resetPressed && t.inUse) {
      t.minRssi = t.raw;
      t.maxRssi = t.raw;
    }
    snap[i] = t;
  }
  portEXIT_CRITICAL(&gLock);
  if (resetPressed) Serial.println("Min/max reset");

  if (now - gLastSerialMs >= kSerialIntervalMs) {
    gLastSerialMs = now;
    bool any = false;
    for (int i = 0; i < kMaxTracked; i++) {
      const Tracked& t = snap[i];
      if (!t.inUse) continue;
      any = true;
      Serial.printf("%04X:%04X (#%u)  rssi=%-4d smoothed=%-6.1f min=%-4d max=%-4d age=%lums\n",
                    t.major, t.minor, t.minor, t.raw, t.smoothed, t.minRssi, t.maxRssi,
                    (unsigned long)(now - t.lastSeenMs));
    }
    if (!any) Serial.println("(no tags in range)");
  }

  if (now - gLastOledMs >= kOledIntervalMs) {
    gLastOledMs = now;
    oled.clear();
    oled.setFont(ArialMT_Plain_10);
    oled.drawString(0, 0, "BLE signal tester");
    int y = 14;
    bool any = false;
    for (int i = 0; i < kMaxTracked && y < 64; i++) {
      const Tracked& t = snap[i];
      if (!t.inUse) continue;
      any = true;
      char line[32];
      snprintf(line, sizeof(line), "#%u: %d (min%d max%d)", t.minor, t.raw, t.minRssi, t.maxRssi);
      oled.drawString(0, y, line);
      // Bar: -100..-40 dBm over 0..100 px
      int width = map(constrain(t.raw, -100, -40), -100, -40, 0, 100);
      oled.drawRect(0, y + 11, 102, 6);
      oled.fillRect(1, y + 12, width, 4);
      y += 20;
    }
    if (!any) oled.drawString(0, 14, "No tags in range");
    oled.display();
  }

  delay(10);
}
