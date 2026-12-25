#pragma once
// Master, standard timing: the queue of racers on course, matching finish
// triggers to them, results and personal bests.
//
// Racers never overtake each other on the course, so queue position is
// the ground truth. Tags are used to confirm who is who:
//  - START reports the tag it believes left; that labels the queue entry.
//  - SPLIT stamps the oldest racer without a split time. A confident tag
//    reading there that contradicts the label is remembered.
//  - At the finish the queued racer whose own tag is present (at
//    >= FINISHRSSIMIN) is taken; otherwise (HYBRID/NOCHIP) the racer is
//    guessed from queue order.
// A result is OK only if the finish confirmed the label and nothing
// contradicted it. Flagged results (UNCERTAIN, ESTIMATED) are shown with
// "*" before the number, never update or compare against a personal best,
// and - with CONSENSUSLABEL - carry the tag that split and finish agreed
// on when that differs from START's label.

#include <stdint.h>

#include "protocol.h"
#include "race_data.h"

bool finishInit();

void finishOnStartCrossing(const CrossingBody& body);
void finishOnSplitCrossing(const CrossingBody& body);
void finishOnTrigger(uint32_t syncedMs, uint8_t pin);  // master's own photocell
void finishTick(uint32_t nowMs);

// The racer closest to the finish did not finish: take them off the course
// without a result, so the next finish goes to the right racer.
void finishStrikeFirst();
// Tells the display who is on course (QUE and RUN).
void finishPushCourse();

int finishQueueCount();
const ResultStore& finishResults();
