#pragma once
// Standard-mode race state on the master: the queue of racers on course,
// the result list and the personal bests. No Arduino dependencies.

#include <stdint.h>

#include "dyn_array.h"
#include "race_types.h"

// What a station reported about a tag when a racer passed it.
struct Observation {
  bool present;    // the station reported a tag at all
  bool confident;  // the station's identification was confident
  uint16_t major;
  uint16_t minor;
};

// One racer between start and finish. Queue position is the ground truth
// for who is who: racers cannot overtake each other on the course.
struct ExpectedRacer {
  uint16_t major;  // identity reported by START (0:0 = none)
  uint16_t minor;
  bool hasBeacon;
  bool startUncertain;     // START was not confident (diagnostics only)
  uint32_t queuedAtMs;     // master millis() when queued, for stale cleanup
  uint32_t startSyncedMs;  // start time in the master's clock
  bool hasSplit;
  uint32_t splitSyncedMs;
  Observation split;  // what the split station reported
};

// True when the split confidently saw a different tag than the one START
// reported. Position is never changed because of it, but the identity can
// no longer be called confirmed end to end.
bool splitContradictsLabel(const ExpectedRacer& racer);

class ExpectedQueue {
 public:
  bool setCapacity(int capacity) { return items_.resize(capacity); }
  int capacity() const { return items_.capacity(); }
  int count() const { return items_.count(); }
  ExpectedRacer& at(int i) { return items_[i]; }
  const ExpectedRacer& at(int i) const { return items_[i]; }

  // Adds a racer in start-time order (normally that is simply last). If the
  // queue is full the oldest entry is dropped first; *droppedOldest tells.
  int add(const ExpectedRacer& racer, bool* droppedOldest);
  void removeAt(int i) { items_.removeAt(i); }

  // Oldest racer that has not passed the split yet, or -1.
  int oldestWithoutSplit() const;

  // Index of the first entry queued more than maxAgeMs ago, or -1.
  int findStale(uint32_t nowMs, uint32_t maxAgeMs) const;

 private:
  DynArray<ExpectedRacer> items_;
};

struct ResultRow {
  uint16_t major;
  uint16_t minor;
  uint32_t startSyncedMs;
  uint32_t finishSyncedMs;
  ResultStatus status;
  bool hasStart;  // false for NOSTART
};

class ResultStore {
 public:
  bool setCapacity(int capacity) { return rows_.resize(capacity); }
  int capacity() const { return rows_.capacity(); }
  int count() const { return rows_.count(); }
  const ResultRow& at(int i) const { return rows_[i]; }
  // Appends a row, dropping the oldest when full.
  void add(const ResultRow& row) { rows_.pushDropOldest(row); }

 private:
  DynArray<ResultRow> rows_;
};

struct PersonalBest {
  uint16_t major;
  uint16_t minor;
  uint32_t bestMs;
};

class PersonalBestStore {
 public:
  bool setCapacity(int capacity) { return bests_.resize(capacity); }
  int capacity() const { return bests_.capacity(); }
  int count() const { return bests_.count(); }

  // Returns true and the best time if this tag has one.
  bool find(uint16_t major, uint16_t minor, uint32_t* bestMs) const;

  // Records a confirmed time. Returns false if the tag is new and the
  // table is full (the time is then not stored).
  bool update(uint16_t major, uint16_t minor, uint32_t elapsedMs);

 private:
  DynArray<PersonalBest> bests_;
};
