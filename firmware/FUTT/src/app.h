#pragma once
// Top level: boot sequence, main loop and routing of received frames.

void appSetup();
void appLoop();

// A setting change that can only take effect after a restart (shrinking a
// table below what it holds) calls this; the display link restarts the
// unit right after acknowledging the SET.
void appRequestRestartAfterAck();
bool appTakeRestartRequest();
