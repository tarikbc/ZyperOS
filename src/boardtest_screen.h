/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BOARDTEST_SCREEN_H
#define ZYPEROS_BOARDTEST_SCREEN_H

/* MENU > Help > Tests and Fixes (DESIGN.md 11.88): on a test build Test This
 * Build (src/testbuild_screen.h), then the signed tests in the card's Tests
 * folder. A test's page says what it does and shows its script and what it
 * sends; Start Test runs it. zyperos-tests (boardtest/) checks the test and
 * runs its script; src/boardtest.h reads what it says, and this draws it: a
 * step with its bar, a question with its answers, then the answers, kept on
 * the card or not.
 *
 * Nothing here waits for the helper: it is a child of the launcher's
 * (spawn_child), its status read once a frame. While a test runs
 * (boardtest_on) nothing else starts: the screen has a loop of its own, so no
 * screensaver, question or MP4 comes over it; Auto Off (long_task_busy), the
 * Downloads lanes, Sync and System Update's own look wait; the lights are the
 * test's (side_lights_hold). POWER and an empty battery stop it, and the
 * handheld goes off once everything is put back. */
#include "app.h"

#include <stdbool.h>

/* The row is there: a test build, or an image with a key to check a test
 * with, and any shot */
bool boardtest_here(void);

void boardtest_screen(app *a);

/* A test runs now */
bool boardtest_on(void);

/* The question about answers nobody has decided about is due: a journal is on
 * the card, of a test that was cut short or of one that was done as the
 * handheld went off. Asked over the shelf once none runs any more
 * (btest_running) */
bool boardtest_early_due(void);
void boardtest_early(app *a);

/* A host shot of one of the screens (--boardtest STATE); false for none of
 * that name */
bool boardtest_shot(app *a, const char *state);

#endif
