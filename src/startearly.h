/* SPDX-License-Identifier: GPL-3.0-only
 * The launcher's start while the card is not there yet (trial). */
#ifndef STARTEARLY_H
#define STARTEARLY_H
#include <stdbool.h>
/* Asked for by ZYPEROS_GATE, a FIFO the start's scripts open once the card is
 * mounted and theirs: until then the graphics' libraries are loaded and the
 * display's start waits for the panel, on threads of their own. Nothing of
 * the card is touched before the gate opens. */
void start_early(void (*first)(void));
/* The system's own partition, open to write, where what the next start's first
 * home is drawn from lies behind the image; -1 on an image that keeps no room
 * for it (START_ROOM), or whose end reaches into it, and at a charger's start */
int start_state_open(void);
/* This start came the early way, home there or not */
bool start_early_was(void);
/* The start's scripts have this launcher (launch.sh): always so when they
 * started it, and later than the home when the first program did */
bool start_scripts_have(void);
/* This start proved itself: the next one of this image may be a fast one
 * (startword.h). Written once for an image; nothing on a slot on trial.
 * died: the one before ended in the kernel before its home, so the word is
 * taken back instead, at once. The word itself waits for start_icons_over:
 * a fast start draws the home from the icons' pixels, and an image has none
 * before its first launcher made them. false: not yet, ask again */
bool start_word_give(bool died);
/* This image has no word yet and may be given one by this start: not on a
 * slot on trial, at a charger's start, or after its last failed one */
bool start_word_due(void);
/* The icons' pixels are made, or cannot be: a start without them still has
 * the PNGs, so an image whose pixels fail does not start plain for ever */
void start_icons_over(void);
/* SDL_CreateThread, or one of the threads made before the graphics' driver is
 * loaded: a new thread waits for the system's loader until the driver is in.
 * The main thread only: nothing guards the count of the ones taken */
struct SDL_Thread *start_early_thread(int (*fn)(void *), const char *name, void *ctx);
/* The ones nobody took end */
void start_early_threads_end(void);
/* This thread's priority in an early start, as nice counts it */
void start_early_first(int nice_value);
/* The display started by start_early: joined here; false when it was not */
bool start_early_video(bool *ok);
/* This start is an early one and its first picture is not on the panel yet */
bool start_early_on(void);
/* A moment of the start on the kernel's clock, "zyt: NAME ms" */
void start_early_mark(const char *name);
#endif
