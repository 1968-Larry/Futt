#include "speed_engine.h"

#include <stdio.h>

SpeedEngine::SpeedEngine()
    : pending_(false), firstMs_(0), firstPin_(0), hasLastEnd_(false), lastEndMs_(0) {}

SpeedTrigger SpeedEngine::trigger(uint32_t syncedMs, uint8_t pin, uint32_t nowSyncedMs,
                                  uint32_t cooldownMs, uint32_t* elapsedMs) {
  if (hasLastEnd_ && lastEndMs_ <= syncedMs && (syncedMs - lastEndMs_) < cooldownMs) {
    return SpeedTrigger::IgnoredCooldown;
  }
  if (!pending_) {
    pending_ = true;
    firstMs_ = syncedMs;
    firstPin_ = pin;
    return SpeedTrigger::FirstGate;
  }
  if (pin == firstPin_) return SpeedTrigger::IgnoredSameGate;

  *elapsedMs = syncedMs >= firstMs_ ? syncedMs - firstMs_ : 0;
  reset(nowSyncedMs);
  return SpeedTrigger::Measured;
}

bool SpeedEngine::checkTimeout(uint32_t nowSyncedMs, uint32_t timeoutMs, uint8_t* firstPin) {
  if (!pending_) return false;
  if (firstMs_ > nowSyncedMs) return false;  // clock step guard
  if (nowSyncedMs - firstMs_ < timeoutMs) return false;
  *firstPin = firstPin_;
  reset(nowSyncedMs);
  return true;
}

void SpeedEngine::reset(uint32_t nowSyncedMs) {
  hasLastEnd_ = true;
  lastEndMs_ = nowSyncedMs;
  pending_ = false;
}

float speedKmh(uint32_t distanceDm, uint32_t elapsedMs) {
  if (elapsedMs == 0) elapsedMs = 1;
  float meters = (float)distanceDm / 10.0f;
  return meters / ((float)elapsedMs / 1000.0f) * 3.6f;
}

void formatSpeed(uint32_t distanceDm, uint32_t elapsedMs, char* out, size_t outLen) {
  snprintf(out, outLen, "%.1f km/h", (double)speedKmh(distanceDm, elapsedMs));
}
