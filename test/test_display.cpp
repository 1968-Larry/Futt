// Display firmware: EVT line parsing and split/finish pairing.

#include "evt_parse.h"
#include "split_pairer.h"
#include "test_main.h"

TEST(evt_race_time) {
  CHECK(isRaceTime("38.09"));
  CHECK(isRaceTime("01:23.46"));
  CHECK(isRaceTime("100:00.00"));
  CHECK(!isRaceTime("8.09"));
  CHECK(!isRaceTime("38.0"));
  CHECK(!isRaceTime("1:23.46"));
  CHECK(!isRaceTime("01:2.46"));
  CHECK(!isRaceTime("ab.cd"));
  CHECK(!isRaceTime(""));
}

TEST(evt_finish_and_split) {
  EvtInfo e = parseEvt("38.09 *20");
  CHECK(e.kind == EvtKind::Finish);
  CHECK_STR(e.time.c_str(), "38.09");
  CHECK_STR(e.tag.c_str(), "20");
  CHECK(e.flagged);

  e = parseEvt("01:02.03");
  CHECK(e.kind == EvtKind::Finish);
  CHECK_STR(e.tag.c_str(), "");
  CHECK(!e.flagged);

  e = parseEvt("S 22.85 20");
  CHECK(e.kind == EvtKind::Split);
  CHECK_STR(e.time.c_str(), "22.85");
  CHECK_STR(e.tag.c_str(), "20");
  CHECK(!e.flagged);

  CHECK(parseEvt("+01.67").kind == EvtKind::Diff);
  CHECK(parseEvt("-00.12").kind == EvtKind::Diff);
  CHECK(parseEvt("38.09 x2").kind == EvtKind::Other);
}

TEST(evt_paraslalom_speed_other) {
  EvtInfo e = parseEvt("A 14.00 B +0.34");
  CHECK(e.kind == EvtKind::Paraslalom);
  CHECK_STR(e.lane.c_str(), "A");
  CHECK_STR(e.time.c_str(), "14.00");
  CHECK_STR(e.lane2.c_str(), "B");
  CHECK_STR(e.margin.c_str(), "0.34");

  e = parseEvt("B WIN A +0.50");
  CHECK(e.kind == EvtKind::Paraslalom);
  CHECK_STR(e.time.c_str(), "WIN");
  CHECK(parseEvt("A 14.00 A +0.34").kind == EvtKind::Other);

  e = parseEvt("36.0 km/h");
  CHECK(e.kind == EvtKind::Speed);
  CHECK_STR(e.time.c_str(), "36.0");

  CHECK(parseEvt("Flash").kind == EvtKind::Other);
  CHECK(parseEvt("master").kind == EvtKind::Other);
  CHECK(parseEvt("").kind == EvtKind::Other);
}

TEST(pairer_recap_attaches_to_finish) {
  SplitPairer p;
  EvtInfo split, flushed;
  bool didFlush = true;
  CHECK(!p.onSplit(parseEvt("S 22.85 20"), 1000, &flushed));
  CHECK(p.onFinish(parseEvt("40.10 20"), 1010, &split, &flushed, &didFlush));
  CHECK(!didFlush);
  CHECK_STR(split.time.c_str(), "22.85");
  CHECK(!p.tick(5000, &flushed));
}

TEST(pairer_live_split_times_out) {
  SplitPairer p;
  EvtInfo flushed;
  p.onSplit(parseEvt("S 22.85 20"), 1000, &flushed);
  CHECK(!p.tick(1000 + SplitPairer::kRecapWindowMs, &flushed));
  CHECK(p.tick(1001 + SplitPairer::kRecapWindowMs, &flushed));
  CHECK_STR(flushed.tag.c_str(), "20");
  CHECK(!p.tick(9000, &flushed));
}

TEST(pairer_other_racer_is_flushed) {
  SplitPairer p;
  EvtInfo split, flushed;
  bool didFlush = false;
  p.onSplit(parseEvt("S 08.09 *99"), 1000, &flushed);
  CHECK(!p.onFinish(parseEvt("17.19 *22"), 1100, &split, &flushed, &didFlush));
  CHECK(didFlush);
  CHECK_STR(flushed.tag.c_str(), "99");

  // A second split while one is held pushes the first one out.
  p.onSplit(parseEvt("S 10.00 1"), 2000, &flushed);
  CHECK(p.onSplit(parseEvt("S 11.00 2"), 2100, &flushed));
  CHECK_STR(flushed.tag.c_str(), "1");

  // Same number but a different confirmation flag is not the recap.
  p.tick(9000, &flushed);
  p.onSplit(parseEvt("S 10.00 5"), 10000, &flushed);
  CHECK(!p.onFinish(parseEvt("20.00 *5"), 10010, &split, &flushed, &didFlush));
  CHECK(didFlush);
}
