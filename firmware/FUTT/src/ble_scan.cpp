#include "ble_scan.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <new>

#include "../hw_config.h"
#include "logging.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "text_format.h"

struct TagEntry {
  uint8_t uuid[16];
  uint16_t major;
  uint16_t minor;
  int16_t rssi;
  uint32_t lastSeenMs;
  bool present;
  bool everSeen;
};

struct TagEvent {
  uint16_t major;
  uint16_t minor;
  int16_t rssi;
  bool again;  // seen again after having been gone
};

static portMUX_TYPE gLock = portMUX_INITIALIZER_UNLOCKED;
static TagEntry* gTags = nullptr;
static int gCapacity = 0;
static int gCount = 0;
static bool gTableFull = false;

static const int kEventSlots = 16;
static TagEvent gEvents[kEventSlots];
static int gEventCount = 0;
static bool gEventsLost = false;

static NimBLEScan* gScan = nullptr;
static uint32_t gLastPruneMs = 0;

// ---------- BLE task side ----------

static TagEntry* findOrAddLocked(const uint8_t* uuid, uint16_t major, uint16_t minor) {
  for (int i = 0; i < gCount; i++) {
    if (gTags[i].major == major && gTags[i].minor == minor &&
        memcmp(gTags[i].uuid, uuid, 16) == 0) {
      return &gTags[i];
    }
  }
  if (gCount >= gCapacity) {
    gTableFull = true;
    return nullptr;
  }
  TagEntry& t = gTags[gCount++];
  memcpy(t.uuid, uuid, 16);
  t.major = major;
  t.minor = minor;
  t.rssi = -127;
  t.lastSeenMs = 0;
  t.present = false;
  t.everSeen = false;
  return &t;
}

static void recordTag(const uint8_t* uuid, uint16_t major, uint16_t minor, int rssi) {
  uint32_t now = millis();
  float alpha = cfg.rssiAlpha;
  portENTER_CRITICAL(&gLock);
  TagEntry* t = findOrAddLocked(uuid, major, minor);
  if (t != nullptr) {
    if (!t->present) {
      if (gEventCount < kEventSlots) {
        TagEvent& e = gEvents[gEventCount++];
        e.major = major;
        e.minor = minor;
        e.rssi = (int16_t)rssi;
        e.again = t->everSeen;
      } else {
        gEventsLost = true;
      }
    }
    t->rssi =
        t->everSeen ? (int16_t)lroundf(alpha * rssi + (1.0f - alpha) * t->rssi) : (int16_t)rssi;
    t->present = true;
    t->everSeen = true;
    t->lastSeenMs = now;
  }
  portEXIT_CRITICAL(&gLock);
}

// iBeacon manufacturer data: [0-1] company ID (little endian), [2] 0x02,
// [3] 0x15, [4-19] UUID, [20-21] major (big endian), [22-23] minor (big
// endian), [24] measured power.
class TagScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (!dev->haveManufacturerData()) return;
    std::string md = dev->getManufacturerData();
    if (md.length() < 25) return;
    const uint8_t* d = (const uint8_t*)md.data();
    if (hwcfg::kFilterByCompanyId) {
      uint16_t company = (uint16_t)(d[0] | (d[1] << 8));
      if (company != hwcfg::kBeaconCompanyId) return;
    }
    if (d[2] != 0x02 || d[3] != 0x15) return;
    uint16_t major = (uint16_t)((d[20] << 8) | d[21]);
    uint16_t minor = (uint16_t)((d[22] << 8) | d[23]);
    recordTag(d + 4, major, minor, dev->getRSSI());
  }
};

// ---------- Main loop side ----------

static bool resizeTable(int capacity) {
  if (capacity < 1) capacity = 1;
  TagEntry* fresh = new (std::nothrow) TagEntry[capacity];
  if (fresh == nullptr) return false;
  portENTER_CRITICAL(&gLock);
  // Keep the most recently added tags if the table shrinks.
  int keep = gCount < capacity ? gCount : capacity;
  int first = gCount - keep;
  for (int i = 0; i < keep; i++) fresh[i] = gTags[first + i];
  TagEntry* old = gTags;
  gTags = fresh;
  gCapacity = capacity;
  gCount = keep;
  gTableFull = false;
  portEXIT_CRITICAL(&gLock);
  delete[] old;
  return true;
}

bool bleInit(int capacity) {
  if (!resizeTable(capacity)) return false;
  NimBLEDevice::init("");
  gScan = NimBLEDevice::getScan();
  // true: report every advertisement, not only the first per device.
  gScan->setScanCallbacks(new TagScanCallbacks(), true);
  gScan->setActiveScan(true);
  gScan->setInterval(100);
  gScan->setWindow(99);
  bool started = gScan->start(0, false, true);  // 0 = scan forever
  logMsg(LogCat::Beacon, "BLE scan %s", started ? "started" : "FAILED to start");
  return started;
}

void bleStop() {
  if (gScan != nullptr) gScan->stop();
  NimBLEDevice::deinit(true);
  gScan = nullptr;
}

int bleCandidates(uint32_t nowMs, uint32_t windowMs, Candidate* out, int outCap) {
  int n = 0;
  portENTER_CRITICAL(&gLock);
  for (int i = 0; i < gCount && n < outCap; i++) {
    const TagEntry& t = gTags[i];
    if (!t.everSeen) continue;
    uint32_t age = nowMs - t.lastSeenMs;
    if (t.lastSeenMs > nowMs) age = 0;  // updated after nowMs was read
    if (age > windowMs) continue;
    out[n].major = t.major;
    out[n].minor = t.minor;
    out[n].rssi = t.rssi;
    out[n].ageMs = age;
    n++;
  }
  portEXIT_CRITICAL(&gLock);
  return n;
}

bool bleTagSilentFor(uint16_t major, uint16_t minor, uint32_t nowMs, uint32_t silentMs) {
  bool silent = false;
  portENTER_CRITICAL(&gLock);
  for (int i = 0; i < gCount; i++) {
    if (gTags[i].major == major && gTags[i].minor == minor) {
      silent = gTags[i].lastSeenMs <= nowMs && (nowMs - gTags[i].lastSeenMs) > silentMs;
      break;
    }
  }
  portEXIT_CRITICAL(&gLock);
  return silent;
}

void bleTick(uint32_t nowMs) {
  TagEvent events[kEventSlots];
  int eventCount;
  bool lost;
  bool full;
  portENTER_CRITICAL(&gLock);
  eventCount = gEventCount;
  for (int i = 0; i < eventCount; i++) events[i] = gEvents[i];
  gEventCount = 0;
  lost = gEventsLost;
  gEventsLost = false;
  full = gTableFull;
  gTableFull = false;
  portEXIT_CRITICAL(&gLock);

  char tag[24];
  for (int i = 0; i < eventCount; i++) {
    formatTagId(events[i].major, events[i].minor, tag, sizeof(tag));
    logMsg(LogCat::Beacon, "%s %s (rssi=%d)", tag, events[i].again ? "SEEN AGAIN" : "SEEN",
           events[i].rssi);
  }
  if (lost) logMsg(LogCat::Beacon, "(some seen events were not logged)");
  if (full) {
    logMsg(LogCat::Beacon, "WARNING: tag table full (MAXBEACONS=%lu) - new tags ignored",
           (unsigned long)cfg.maxBeacons);
  }

  if ((uint32_t)(nowMs - gLastPruneMs) < cfg.pruneBeaconMs) return;
  gLastPruneMs = nowMs;

  struct Gone {
    uint16_t major;
    uint16_t minor;
    int16_t rssi;
    uint32_t silentMs;
  };
  static Gone gone[kMaxBeaconCapacity];
  int goneCount = 0;
  portENTER_CRITICAL(&gLock);
  for (int i = 0; i < gCount && goneCount < kMaxBeaconCapacity; i++) {
    TagEntry& t = gTags[i];
    if (!t.present || t.lastSeenMs > nowMs) continue;
    if (nowMs - t.lastSeenMs <= cfg.beaconTimeoutMs) continue;
    t.present = false;
    gone[goneCount].major = t.major;
    gone[goneCount].minor = t.minor;
    gone[goneCount].rssi = t.rssi;
    gone[goneCount].silentMs = nowMs - t.lastSeenMs;
    goneCount++;
  }
  portEXIT_CRITICAL(&gLock);
  for (int i = 0; i < goneCount; i++) {
    formatTagId(gone[i].major, gone[i].minor, tag, sizeof(tag));
    logMsg(LogCat::Beacon, "%s GONE (last heard %lu ms ago, rssi was %d)", tag,
           (unsigned long)gone[i].silentMs, gone[i].rssi);
  }
}

bool hookMaxBeacons(uint32_t raw, char* err, size_t errLen) {
  if (gTags == nullptr) return true;  // not started yet; bleInit uses cfg
  if (!resizeTable((int)raw)) {
    snprintf(err, errLen, "out of memory");
    return false;
  }
  return true;
}
