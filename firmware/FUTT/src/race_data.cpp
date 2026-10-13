#include "race_data.h"

bool splitContradictsLabel(const ExpectedRacer& racer) {
  return racer.hasSplit && racer.split.present && racer.split.confident && racer.hasBeacon &&
         (racer.split.major != racer.major || racer.split.minor != racer.minor);
}

int ExpectedQueue::add(const ExpectedRacer& racer, bool* droppedOldest) {
  *droppedOldest = false;
  if (items_.full()) {
    items_.removeAt(0);
    *droppedOldest = true;
  }
  // Starts normally arrive in order, so this almost always appends. If a
  // delayed frame arrives late it is still placed by its start time.
  int index = items_.count();
  while (index > 0 && items_[index - 1].startSyncedMs > racer.startSyncedMs) index--;
  items_.insertAt(index, racer);
  return index;
}

int ExpectedQueue::oldestWithoutSplit() const {
  for (int i = 0; i < items_.count(); i++) {
    if (!items_[i].hasSplit) return i;
  }
  return -1;
}

int ExpectedQueue::findStale(uint32_t nowMs, uint32_t maxAgeMs) const {
  for (int i = 0; i < items_.count(); i++) {
    if ((uint32_t)(nowMs - items_[i].queuedAtMs) > maxAgeMs) return i;
  }
  return -1;
}

bool PersonalBestStore::find(uint16_t major, uint16_t minor, uint32_t* bestMs) const {
  for (int i = 0; i < bests_.count(); i++) {
    if (bests_[i].major == major && bests_[i].minor == minor) {
      *bestMs = bests_[i].bestMs;
      return true;
    }
  }
  return false;
}

bool PersonalBestStore::update(uint16_t major, uint16_t minor, uint32_t elapsedMs) {
  for (int i = 0; i < bests_.count(); i++) {
    if (bests_[i].major == major && bests_[i].minor == minor) {
      if (elapsedMs < bests_[i].bestMs) bests_[i].bestMs = elapsedMs;
      return true;
    }
  }
  PersonalBest entry;
  entry.major = major;
  entry.minor = minor;
  entry.bestMs = elapsedMs;
  return bests_.append(entry);
}
