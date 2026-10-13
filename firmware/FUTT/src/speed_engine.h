#pragma once
// Speed measurement (TIMINGMODE=SPEED, master only): the time between two
// photocell gates SPEEDDIST decimeters apart, shown as km/h with one
// decimal. Direction independent: whichever gate fires first starts the
// measurement. Nothing is stored.
//
// Pure logic: all times are in the master's synced clock and passed in.

#include <stddef.h>
#include <stdint.h>

enum class SpeedTrigger : uint8_t {
  FirstGate,  // measurement started, waiting for the other gate
  Measured,   // *elapsedMs filled in
  IgnoredCooldown,
  IgnoredSameGate,  // the first gate fired again (bounce)
};

class SpeedEngine {
 public:
  SpeedEngine();

  // pin must already be known to be one of the two gates.
  SpeedTrigger trigger(uint32_t syncedMs, uint8_t pin, uint32_t nowSyncedMs, uint32_t cooldownMs,
                       uint32_t* elapsedMs);

  // Returns true (and the gate that fired) when a pending measurement has
  // waited longer than timeoutMs; it is then discarded.
  bool checkTimeout(uint32_t nowSyncedMs, uint32_t timeoutMs, uint8_t* firstPin);

  // Drops any pending measurement and starts the cooldown.
  void reset(uint32_t nowSyncedMs);

  bool pending() const { return pending_; }

 private:
  bool pending_;
  uint32_t firstMs_;
  uint8_t firstPin_;
  bool hasLastEnd_;
  uint32_t lastEndMs_;
};

float speedKmh(uint32_t distanceDm, uint32_t elapsedMs);

// "36.0 km/h"
void formatSpeed(uint32_t distanceDm, uint32_t elapsedMs, char* out, size_t outLen);
