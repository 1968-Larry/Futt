// Queue, results, personal bests and the identification rules.

#include "identity.h"
#include "race_data.h"
#include "test_main.h"

static ExpectedRacer racer(uint16_t minor, uint32_t startMs, bool hasBeacon = true) {
  ExpectedRacer r;
  memset(&r, 0, sizeof(r));
  r.major = hasBeacon ? 1 : 0;
  r.minor = hasBeacon ? minor : 0;
  r.hasBeacon = hasBeacon;
  r.startSyncedMs = startMs;
  r.queuedAtMs = startMs;
  return r;
}

static Candidate cand(uint16_t minor, int16_t rssi) {
  Candidate c;
  c.major = 1;
  c.minor = minor;
  c.rssi = rssi;
  c.ageMs = 100;
  return c;
}

TEST(queue_keeps_start_order_and_drops_oldest) {
  ExpectedQueue q;
  CHECK(q.setCapacity(3));
  bool dropped;
  q.add(racer(1, 1000), &dropped);
  q.add(racer(3, 3000), &dropped);
  CHECK_EQ(q.add(racer(2, 2000), &dropped), 1);  // late frame lands in order
  CHECK(!dropped);
  CHECK_EQ(q.at(0).minor, 1);
  CHECK_EQ(q.at(1).minor, 2);
  CHECK_EQ(q.at(2).minor, 3);
  q.add(racer(4, 4000), &dropped);
  CHECK(dropped);
  CHECK_EQ(q.count(), 3);
  CHECK_EQ(q.at(0).minor, 2);
}

TEST(queue_split_and_stale_lookup) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(1, 1000), &dropped);
  q.add(racer(2, 2000), &dropped);
  CHECK_EQ(q.oldestWithoutSplit(), 0);
  q.at(0).hasSplit = true;
  CHECK_EQ(q.oldestWithoutSplit(), 1);
  q.at(1).hasSplit = true;
  CHECK_EQ(q.oldestWithoutSplit(), -1);
  CHECK_EQ(q.findStale(2500, 2000), -1);
  CHECK_EQ(q.findStale(2500, 1000), 0);
}

TEST(queue_capacity_shrink_keeps_newest) {
  ExpectedQueue q;
  q.setCapacity(4);
  bool dropped;
  for (int i = 1; i <= 4; i++) q.add(racer(i, i * 1000), &dropped);
  CHECK(q.setCapacity(2));
  CHECK_EQ(q.count(), 2);
  CHECK_EQ(q.at(0).minor, 3);
  CHECK(q.setCapacity(6));
  CHECK_EQ(q.count(), 2);
  CHECK_EQ(q.capacity(), 6);
}

TEST(results_drop_oldest) {
  ResultStore store;
  store.setCapacity(2);
  ResultRow row;
  memset(&row, 0, sizeof(row));
  for (int i = 1; i <= 3; i++) {
    row.minor = i;
    store.add(row);
  }
  CHECK_EQ(store.count(), 2);
  CHECK_EQ(store.at(0).minor, 2);
  CHECK_EQ(store.at(1).minor, 3);
}

TEST(personal_bests) {
  PersonalBestStore pb;
  pb.setCapacity(2);
  uint32_t best;
  CHECK(!pb.find(1, 22, &best));
  CHECK(pb.update(1, 22, 30000));
  CHECK(pb.update(1, 22, 35000));  // slower: kept at 30000
  CHECK(pb.find(1, 22, &best));
  CHECK_EQ(best, 30000);
  CHECK(pb.update(1, 22, 29000));
  CHECK(pb.find(1, 22, &best));
  CHECK_EQ(best, 29000);
  CHECK(pb.update(1, 23, 31000));
  CHECK(!pb.update(1, 24, 31000));  // full
}

// ---------- START / SPLIT identification ----------

static LocalIdInput localInput(const Candidate* c, int n, MatchMode mode = MatchMode::Hybrid) {
  LocalIdInput in;
  in.candidates = c;
  in.count = n;
  in.mode = mode;
  in.confidenceMarginDb = 5;
  in.rssiFloorDbm = -80;
  return in;
}

TEST(local_id_strongest_and_margin) {
  Candidate c[] = {cand(16, -75), cand(63, -55), cand(22, -62)};
  LocalIdResult r = identifyLocal(localInput(c, 3));
  CHECK(r.identified);
  CHECK_EQ(r.minor, 63);
  CHECK_EQ(r.margin, 7);
  CHECK(!r.uncertain);
}

TEST(local_id_close_runner_up_is_uncertain) {
  Candidate c[] = {cand(16, -58), cand(63, -55)};
  LocalIdResult r = identifyLocal(localInput(c, 2));
  CHECK_EQ(r.minor, 63);
  CHECK_EQ(r.margin, 3);
  CHECK(r.uncertain);
}

TEST(local_id_lone_weak_tag_is_uncertain) {
  Candidate c[] = {cand(16, -85)};
  LocalIdResult r = identifyLocal(localInput(c, 1));
  CHECK(r.identified);
  CHECK_EQ(r.margin, kNoMargin);
  CHECK(r.uncertain);
  Candidate strong[] = {cand(16, -60)};
  CHECK(!identifyLocal(localInput(strong, 1)).uncertain);
}

TEST(local_id_nochip_and_empty) {
  Candidate c[] = {cand(16, -50)};
  CHECK(!identifyLocal(localInput(c, 1, MatchMode::NoChip)).identified);
  CHECK(!identifyLocal(localInput(c, 0)).identified);
}

TEST(local_id_tie_first_wins) {
  Candidate c[] = {cand(16, -60), cand(63, -60)};
  LocalIdResult r = identifyLocal(localInput(c, 2));
  CHECK_EQ(r.minor, 16);
  CHECK_EQ(r.margin, 0);
  CHECK(r.uncertain);
}

// ---------- Finish ----------

struct BestTable {
  uint16_t minor;
  uint32_t best;
};

static bool lookupBest(void* ctx, uint16_t, uint16_t minor, uint32_t* best) {
  const BestTable* t = static_cast<const BestTable*>(ctx);
  for (; t->minor != 0; t++) {
    if (t->minor == minor) {
      *best = t->best;
      return true;
    }
  }
  return false;
}

static FinishInput finishInput(const Candidate* c, int n, const ExpectedQueue* q,
                               MatchMode mode = MatchMode::Hybrid) {
  FinishInput in;
  in.candidates = c;
  in.candidateCount = n;
  in.queue = q;
  in.dnfSuspect = nullptr;
  in.mode = mode;
  in.finishRssiMinDbm = -90;
  in.guessMultiplier = 3.0f;
  in.finishSyncedMs = 100000;
  in.bestLookup = nullptr;
  in.bestLookupCtx = nullptr;
  return in;
}

TEST(finish_matches_own_tag_even_out_of_order) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);
  q.add(racer(22, 20000), &dropped);
  Candidate c[] = {cand(22, -70)};
  FinishDecision d = decideFinish(finishInput(c, 1, &q));
  CHECK_EQ(d.slot, 1);
  CHECK(d.usedExpected);
  CHECK(!d.usedQueueGuess);
  CHECK(d.hasIdentity);
  CHECK_EQ(d.minor, 22);
  CHECK(finishStatus(d, MatchMode::Hybrid, &q.at(d.slot)) == ResultStatus::Ok);
}

TEST(finish_weak_tag_falls_back_to_guess) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);
  Candidate c[] = {cand(16, -95)};
  FinishDecision d = decideFinish(finishInput(c, 1, &q));
  CHECK_EQ(d.slot, 0);
  CHECK(d.usedQueueGuess);
  CHECK(!d.guessAmbiguous);
  CHECK_EQ(d.minor, 16);  // identity from the queue label
  CHECK(finishStatus(d, MatchMode::Hybrid, &q.at(0)) == ResultStatus::Estimated);
}

TEST(finish_strict_never_guesses) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);
  FinishDecision d = decideFinish(finishInput(nullptr, 0, &q, MatchMode::Strict));
  CHECK_EQ(d.slot, -1);
  CHECK(finishStatus(d, MatchMode::Strict, nullptr) == ResultStatus::NoStart);
}

TEST(finish_nochip_uses_order_without_identity) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);
  q.add(racer(22, 20000), &dropped);
  Candidate c[] = {cand(22, -50)};
  FinishDecision d = decideFinish(finishInput(c, 1, &q, MatchMode::NoChip));
  CHECK_EQ(d.slot, 0);
  CHECK(!d.hasIdentity);
  CHECK(finishStatus(d, MatchMode::NoChip, &q.at(0)) == ResultStatus::NoChip);
}

TEST(finish_empty_queue_is_nostart) {
  ExpectedQueue q;
  q.setCapacity(5);
  Candidate c[] = {cand(22, -50)};
  FinishDecision d = decideFinish(finishInput(c, 1, &q));
  CHECK_EQ(d.slot, -1);
  CHECK(finishStatus(d, MatchMode::Hybrid, nullptr) == ResultStatus::NoStart);
}

TEST(finish_guess_skips_silent_tags) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);
  q.add(racer(22, 20000), &dropped);
  bool dnf[] = {true, false};
  FinishInput in = finishInput(nullptr, 0, &q);
  in.dnfSuspect = dnf;
  FinishDecision d = decideFinish(in);
  CHECK_EQ(d.slot, 1);
  CHECK(!d.guessAmbiguous);

  bool allDnf[] = {true, true};
  in.dnfSuspect = allDnf;
  d = decideFinish(in);
  CHECK(d.allLookedDnf);
  CHECK(d.guessAmbiguous);
  CHECK_EQ(d.slot, 0);
}

TEST(finish_guess_uses_personal_best_plausibility) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(16, 10000), &dropped);  // implied 90 s
  q.add(racer(22, 70000), &dropped);  // implied 30 s
  BestTable bests[] = {{16, 20000}, {22, 25000}, {0, 0}};
  FinishInput in = finishInput(nullptr, 0, &q);
  in.bestLookup = lookupBest;
  in.bestLookupCtx = bests;
  FinishDecision d = decideFinish(in);
  CHECK(d.guessAmbiguous);
  CHECK_EQ(d.slot, 1);  // 90 s > 3 x 20 s, so 16 is skipped

  BestTable none[] = {{0, 0}};
  in.bestLookupCtx = none;
  CHECK_EQ(decideFinish(in).slot, 0);
}

TEST(split_contradiction_makes_uncertain) {
  ExpectedQueue q;
  q.setCapacity(5);
  bool dropped;
  q.add(racer(99, 10000), &dropped);
  ExpectedRacer& r = q.at(0);
  r.hasSplit = true;
  r.split.present = true;
  r.split.confident = true;
  r.split.major = 1;
  r.split.minor = 22;
  CHECK(splitContradictsLabel(r));

  Candidate c[] = {cand(99, -80)};
  FinishDecision d = decideFinish(finishInput(c, 1, &q));
  CHECK(d.usedExpected);
  CHECK(finishStatus(d, MatchMode::Hybrid, &r) == ResultStatus::Uncertain);

  r.split.confident = false;  // an unsure split is not a contradiction
  CHECK(!splitContradictsLabel(r));
  CHECK(finishStatus(d, MatchMode::Hybrid, &r) == ResultStatus::Ok);
}

TEST(consensus_identity_split_and_finish_agree) {
  ExpectedRacer r = racer(99, 10000);
  r.hasSplit = true;
  r.split.present = true;
  r.split.confident = true;
  r.split.major = 1;
  r.split.minor = 22;

  uint16_t major = 0, minor = 0;
  Candidate agree[] = {cand(99, -85), cand(22, -60)};
  CHECK(consensusIdentity(r, agree, 2, -90, &major, &minor));
  CHECK_EQ(minor, 22);

  Candidate weak[] = {cand(22, -95)};
  CHECK(!consensusIdentity(r, weak, 1, -90, &major, &minor));

  Candidate other[] = {cand(16, -60), cand(22, -70)};
  CHECK(!consensusIdentity(r, other, 2, -90, &major, &minor));

  CHECK(!consensusIdentity(r, nullptr, 0, -90, &major, &minor));

  r.split.minor = 99;  // no contradiction, nothing to fix
  CHECK(!consensusIdentity(r, agree, 2, -90, &major, &minor));
}
