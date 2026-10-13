// Paraslalom and speed engines.

#include "para_engine.h"
#include "speed_engine.h"
#include "test_main.h"

static ParaConfig paraCfg() {
  ParaConfig c;
  c.dnfMs = 500;
  c.cooldownMs = 10000;
  c.laneAPin = 5;
  c.laneBPin = 7;
  return c;
}

TEST(para_normal_heat) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  CHECK(e.start(100000, c) == ParaStart::Started);
  CHECK(e.laneTrigger(114000, 5, 114000, c, &r) == ParaLane::Recorded);
  CHECK(e.laneTrigger(114340, 7, 114340, c, &r) == ParaLane::Completed);
  CHECK_EQ(r.winner, 'A');
  CHECK(r.hasWinnerTime);
  CHECK_EQ(r.winnerElapsedMs, 14000);
  CHECK_EQ(r.marginMs, 340);
  char line[32];
  formatParaResult(r, line, sizeof(line));
  CHECK_STR(line, "A 14.00 B +0.34");
}

TEST(para_b_wins_and_gap_capped) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  e.start(0, c);
  e.laneTrigger(20000, 5, 20000, c, &r);
  CHECK(e.laneTrigger(15000, 7, 20001, c, &r) == ParaLane::Completed);
  CHECK_EQ(r.winner, 'B');
  CHECK_EQ(r.rawGapMs, 5000);
  CHECK_EQ(r.marginMs, 500);
}

TEST(para_exact_tie_goes_to_a) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  e.start(0, c);
  e.laneTrigger(14000, 7, 14000, c, &r);
  e.laneTrigger(14000, 5, 14000, c, &r);
  CHECK_EQ(r.winner, 'A');
  CHECK_EQ(r.marginMs, 0);
}

TEST(para_without_start_shows_win) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  e.laneTrigger(14000, 5, 14000, c, &r);
  e.laneTrigger(14100, 7, 14100, c, &r);
  char line[32];
  formatParaResult(r, line, sizeof(line));
  CHECK_STR(line, "A WIN B +0.10");
}

TEST(para_timeout_and_cooldown) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  e.start(0, c);
  e.laneTrigger(14000, 7, 14000, c, &r);
  CHECK(!e.checkTimeout(14499, c, &r));
  CHECK(e.checkTimeout(14500, c, &r));
  CHECK_EQ(r.winner, 'B');
  CHECK(r.timedOut);
  CHECK_EQ(r.marginMs, 500);
  CHECK_EQ(r.winnerElapsedMs, 14000);
  // Cooldown: a late trigger and a new start are ignored for 10 s.
  CHECK(e.laneTrigger(15000, 5, 15000, c, &r) == ParaLane::IgnoredCooldown);
  CHECK(e.start(20000, c) == ParaStart::IgnoredCooldown);
  CHECK(e.start(24500, c) == ParaStart::Started);
}

TEST(para_repeat_lane_and_restart) {
  ParaEngine e;
  ParaConfig c = paraCfg();
  ParaResult r;
  e.start(0, c);
  e.laneTrigger(14000, 5, 14000, c, &r);
  CHECK(e.laneTrigger(14050, 5, 14050, c, &r) == ParaLane::IgnoredRepeat);
  CHECK(e.laneTrigger(14050, 6, 14050, c, &r) == ParaLane::NotALane);
  CHECK(e.start(15000, c) == ParaStart::StartedPreviousDiscarded);
  CHECK(!e.laneFinished('A'));
}

TEST(speed_measurement_both_directions) {
  SpeedEngine e;
  uint32_t elapsed = 0;
  CHECK(e.trigger(1000, 7, 1000, 2000, &elapsed) == SpeedTrigger::FirstGate);
  CHECK(e.trigger(1100, 7, 1100, 2000, &elapsed) == SpeedTrigger::IgnoredSameGate);
  CHECK(e.trigger(1200, 5, 1200, 2000, &elapsed) == SpeedTrigger::Measured);
  CHECK_EQ(elapsed, 200);
  char text[24];
  formatSpeed(20, elapsed, text, sizeof(text));
  CHECK_STR(text, "36.0 km/h");
  CHECK(e.trigger(2000, 5, 2000, 2000, &elapsed) == SpeedTrigger::IgnoredCooldown);
  CHECK(e.trigger(3300, 5, 3300, 2000, &elapsed) == SpeedTrigger::FirstGate);
}

TEST(speed_timeout) {
  SpeedEngine e;
  uint32_t elapsed;
  uint8_t pin = 0;
  e.trigger(1000, 5, 1000, 0, &elapsed);
  CHECK(!e.checkTimeout(10999, 10000, &pin));
  CHECK(e.checkTimeout(11000, 10000, &pin));
  CHECK_EQ(pin, 5);
  CHECK(!e.pending());
}
