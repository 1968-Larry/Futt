#include "evt_parse.h"

static bool allDigits(const String& s, unsigned from, unsigned to) {
  if (from >= to) return false;
  for (unsigned i = from; i < to; i++) {
    if (!isDigit(s.charAt(i))) return false;
  }
  return true;
}

bool isRaceTime(const String& text) {
  int dot = text.indexOf('.');
  if (dot < 0 || (unsigned)dot + 3 != text.length()) return false;
  if (!allDigits(text, dot + 1, text.length())) return false;
  int colon = text.indexOf(':');
  if (colon < 0) return dot == 2 && allDigits(text, 0, 2);
  return colon >= 2 && dot == colon + 3 && allDigits(text, 0, colon) &&
         allDigits(text, colon + 1, dot);
}

// " 22" / " *22" / "" -> tag and flag. Returns false if it is not a tag.
static bool parseTag(const String& text, String* tag, bool* flagged) {
  String t = text;
  *flagged = t.startsWith("*");
  if (*flagged) t = t.substring(1);
  if (!allDigits(t, 0, t.length())) return false;
  *tag = t;
  return true;
}

// "<time>[ <tag>]"
static bool parseTimeAndTag(const String& text, EvtInfo* info) {
  int sp = text.indexOf(' ');
  String time = sp < 0 ? text : text.substring(0, sp);
  if (!isRaceTime(time)) return false;
  info->time = time;
  if (sp < 0) return true;
  return parseTag(text.substring(sp + 1), &info->tag, &info->flagged);
}

static bool parseParaslalom(const String& text, EvtInfo* info) {
  int sp1 = text.indexOf(' ');
  int sp2 = sp1 < 0 ? -1 : text.indexOf(' ', sp1 + 1);
  int sp3 = sp2 < 0 ? -1 : text.indexOf(' ', sp2 + 1);
  if (sp3 < 0 || text.indexOf(' ', sp3 + 1) >= 0) return false;
  String win = text.substring(0, sp1);
  String value = text.substring(sp1 + 1, sp2);
  String lose = text.substring(sp2 + 1, sp3);
  String margin = text.substring(sp3 + 1);
  bool winOk = win == "A" || win == "B";
  bool loseOk = (lose == "A" || lose == "B") && lose != win;
  if (!winOk || !loseOk || !margin.startsWith("+")) return false;
  if (value != "WIN" && !isRaceTime(value)) return false;
  info->lane = win;
  info->time = value;
  info->lane2 = lose;
  info->margin = margin.substring(1);
  return true;
}

EvtInfo parseEvt(const String& text) {
  EvtInfo info;
  info.kind = EvtKind::Other;
  info.flagged = false;

  if (text.endsWith(" km/h")) {
    String value = text.substring(0, text.length() - 5);
    value.trim();
    if (value.length() > 0) {
      info.kind = EvtKind::Speed;
      info.time = value;
    }
    return info;
  }
  if (text.startsWith("S ")) {
    if (parseTimeAndTag(text.substring(2), &info)) info.kind = EvtKind::Split;
    return info;
  }
  if (text.startsWith("+") || text.startsWith("-")) {
    if (isRaceTime(text.substring(1))) {
      info.kind = EvtKind::Diff;
      info.time = text;
    }
    return info;
  }
  if (parseParaslalom(text, &info)) {
    info.kind = EvtKind::Paraslalom;
    return info;
  }
  EvtInfo finish;
  finish.kind = EvtKind::Other;
  finish.flagged = false;
  if (parseTimeAndTag(text, &finish)) {
    finish.kind = EvtKind::Finish;
    return finish;
  }
  return info;
}
