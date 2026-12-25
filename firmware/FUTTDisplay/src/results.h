#pragma once
// Result log on the FAT partition (/results.jsonl) and optional upload to
// Google Sheets (tools/sheets/Code.gs).
//
// Every result is written to flash first and uploaded afterwards, one row
// at a time by a background task, with back-off when the upload fails, so
// nothing is lost when WiFi or Sheets is down and a slow answer never holds
// up the panel.
//
// Rows: rid, timestamp, mode, id, value, id2, value2, uncertain.
//   STANDARD    id = racer number, value = time, id2/value2 = "split"/split time
//   SPLIT       a split whose racer has not finished (or SPLITLIVE=1)
//   PARASLALOM  id/value = winner lane/time (or WIN), id2/value2 = loser lane/margin
//   SPEED       value = km/h
// rid is a number that never repeats on this display, so a row can never be
// added twice to the sheet even if an upload is retried.

#include <Arduino.h>

#include "evt_parse.h"

struct SheetConfig {
  bool enabled;
  String url;
  String secret;
};

extern SheetConfig gSheets;

void resultsInit();
void resultsOnEvent(const EvtInfo& evt);
void resultsTick(uint32_t nowMs);

long resultsTotal();
long resultsUploaded();
String resultsCsv();
void resultsResendAll();
void resultsClear();

void sheetsSave();
