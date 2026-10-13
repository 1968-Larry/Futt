#include "special_modes.h"

#include <stdio.h>

#include "display_link.h"
#include "logging.h"
#include "oled.h"
#include "para_engine.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "speed_engine.h"
#include "time_sync.h"

static ParaEngine gPara;
static SpeedEngine gSpeed;

static ParaConfig paraConfig() {
  ParaConfig c;
  c.dnfMs = cfg.paraDnfMs;
  c.cooldownMs = cfg.paraCooldownMs;
  c.laneAPin = (uint8_t)cfg.paraLaneA;
  c.laneBPin = (uint8_t)cfg.paraLaneB;
  return c;
}

static void sendParaResult(const ParaResult& r) {
  char line[40];
  formatParaResult(r, line, sizeof(line));
  if (r.timedOut) {
    logMsg(LogCat::Para, "Lane %c never finished within %lu ms - gap capped",
           r.winner == 'A' ? 'B' : 'A', (unsigned long)cfg.paraDnfMs);
  } else {
    logMsg(LogCat::Para, "Heat done: gap %lu ms (shown %lu ms), winner %c%s",
           (unsigned long)r.rawGapMs, (unsigned long)r.marginMs, r.winner,
           r.hasWinnerTime ? "" : ", no start recorded");
  }
  logMsg(LogCat::Para, "Result: %s", line);
  displaySendEvent(line);
  oledSetLastEvent(line);
}

void specialOnStart(uint32_t syncedMs, const char* source) {
  if (cfg.timingMode != TimingMode::Paraslalom) return;
  switch (gPara.start(syncedMs, paraConfig())) {
    case ParaStart::IgnoredCooldown:
      logMsg(LogCat::Para, "Start from %s ignored - within PARACOOLDOWN of the last heat", source);
      return;
    case ParaStart::StartedPreviousDiscarded:
      logMsg(LogCat::Para, "WARNING: new start before both lanes finished - previous heat dropped");
      break;
    case ParaStart::Started:
      break;
  }
  logMsg(LogCat::Para, "Heat started (%s) at synced time %lu ms", source, (unsigned long)syncedMs);
}

void specialOnPhotocell(uint32_t syncedMs, uint8_t pin) {
  if (cfg.timingMode == TimingMode::Paraslalom) {
    ParaResult r;
    switch (gPara.laneTrigger(syncedMs, pin, timeNow(), paraConfig(), &r)) {
      case ParaLane::NotALane:
        logMsg(LogCat::Para, "GPIO%u is not a paraslalom lane - ignored", pin);
        break;
      case ParaLane::IgnoredCooldown:
        logMsg(LogCat::Para, "GPIO%u ignored - within PARACOOLDOWN of the last heat", pin);
        break;
      case ParaLane::IgnoredRepeat:
        logMsg(LogCat::Para, "Lane on GPIO%u already finished this heat - ignored (bounce?)", pin);
        break;
      case ParaLane::Recorded:
        logMsg(LogCat::Para, "Lane %c finished at synced time %lu ms",
               pin == cfg.paraLaneA ? 'A' : 'B', (unsigned long)syncedMs);
        break;
      case ParaLane::Completed:
        sendParaResult(r);
        break;
    }
    return;
  }

  if (cfg.timingMode == TimingMode::Speed) {
    if (pin != cfg.speedGate1 && pin != cfg.speedGate2) {
      logMsg(LogCat::Speed, "GPIO%u is not a speed gate - ignored", pin);
      return;
    }
    uint32_t elapsed = 0;
    switch (gSpeed.trigger(syncedMs, pin, timeNow(), cfg.speedCooldownMs, &elapsed)) {
      case SpeedTrigger::IgnoredCooldown:
        logMsg(LogCat::Speed, "GPIO%u ignored - within SPEEDCOOLDOWN of the last measurement", pin);
        break;
      case SpeedTrigger::IgnoredSameGate:
        logMsg(LogCat::Speed, "Same gate triggered again - ignored (bounce?)");
        break;
      case SpeedTrigger::FirstGate:
        logMsg(LogCat::Speed, "Gate GPIO%u first at synced time %lu ms - waiting for the other",
               pin, (unsigned long)syncedMs);
        break;
      case SpeedTrigger::Measured: {
        char text[24];
        formatSpeed(cfg.speedDistDm, elapsed, text, sizeof(text));
        logMsg(LogCat::Speed, "Gate GPIO%u second: %lu ms over %lu dm = %s", pin,
               (unsigned long)elapsed, (unsigned long)cfg.speedDistDm, text);
        displaySendEvent(text);
        oledSetLastEvent(text);
        break;
      }
    }
  }
}

void specialTick(uint32_t nowSyncedMs) {
  if (cfg.timingMode == TimingMode::Paraslalom) {
    ParaResult r;
    if (gPara.checkTimeout(nowSyncedMs, paraConfig(), &r)) sendParaResult(r);
  } else if (cfg.timingMode == TimingMode::Speed) {
    uint8_t pin = 0;
    if (gSpeed.checkTimeout(nowSyncedMs, cfg.speedTimeoutMs, &pin)) {
      logMsg(LogCat::Speed, "Only gate GPIO%u triggered within %lu ms - measurement discarded", pin,
             (unsigned long)cfg.speedTimeoutMs);
    }
  }
}

bool hookTimingMode(uint32_t raw, char* err, size_t errLen) {
  (void)raw;
  (void)err;
  (void)errLen;
  // A heat or measurement in progress belongs to the old mode.
  uint32_t now = timeNow();
  gPara.reset(now);
  gSpeed.reset(now);
  return true;
}
