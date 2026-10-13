#pragma once
// Settings survive restarts: every setting (except those flagged
// kSettingNoPersist) is saved to flash a few seconds after the last
// change and restored at boot. The saved block carries a fingerprint of
// the settings table, so a firmware with a different table starts from
// defaults instead of loading values into the wrong settings.

#include <stdint.h>

// Restores saved settings into cfg (no hooks). Call at boot before any
// table is allocated or the radio is started.
void persistLoad();

void persistMarkDirty(uint32_t nowMs);
void persistTick(uint32_t nowMs);  // saves once changes have settled
void persistSaveNow();             // e.g. right before a restart

// Erases the saved settings. The caller restarts the unit afterwards.
void persistFactoryReset();
