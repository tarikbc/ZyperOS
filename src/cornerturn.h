/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Battery Icon > Both (DESIGN.md 11.12): the battery's charge and
 * its time left taking turns in the top bar's corner, in the place each has
 * alone. Asked for on the Discord as "Battery percentage + Time left?";
 * how they turn is what I chose on 2026-12-11, from each way drawn moving:
 *
 *   - a timer, on every screen with the top bar: the home and the shelves,
 *     the menus over them, every screen over a paused game, MP4;
 *   - each one shows for hold-corner (5 s), counted from the start of its
 *     turn;
 *   - a fade: the one there goes out over fade-out (200 ms, linear), and
 *     then the other comes in over as long;
 *   - the room glides: the words' room goes from the one's width to the
 *     other's in move (160 ms, out) as the turn starts, and the marks left
 *     of it (and the song's room in the header's middle) slide with it.
 *     Not the wider of the two kept still: the corner is as wide as what it
 *     shows;
 *   - low, it keeps turning (both in warning, as the words are at 10%);
 *   - on the cable, the charge turns with the time to full, or with "On
 *     hold" at the Charge Limit; "Charged" stands alone, as 100% says the
 *     same;
 *   - before there is a time, the percentage alone, still: the turns start
 *     when the time comes.
 *
 * The caller says what the corner can show this frame - one face or two,
 * each a key (what it is: the percentage, a time, On hold) and its width -
 * and this says which to draw, at what opacity, how wide the room is, and
 * when it changes by itself. A face that stays the same thing (the time
 * going from 3 h 20 min to 3 h 15 min, its width with it) is not a turn:
 * its room follows it at once, as the corner's words always have. When
 * what can be shown changes (the cable in or out, the time arriving), the
 * face that was there stays if it still can, the one in its place if not,
 * and its 5 s start over, with no motion.
 *
 * The timer counts the corner's own time on the screen. Every screen with
 * the top bar draws a frame at least once a second (src/pace.h's
 * heartbeat), and the turns ask for one at the next turn's moment; so a
 * frame that comes longer than a hold after the last one comes after a
 * time with no top bar - a game, a port, the screen asleep. The face there
 * then starts its 5 s over, as if the timer had held while the game ran:
 * a player coming back sees it whole, not a turn in the first frame.
 *
 * Plain C, no SDL and no clock of its own: the caller gives the
 * millisecond clock (a uint32_t that wraps, as plat_now_ms is), so
 * tools/cornerturn-check.c holds every rule on a clock it steps. */
#ifndef ZYPEROS_CORNERTURN_H
#define ZYPEROS_CORNERTURN_H

#include <stdbool.h>
#include <stdint.h>

/* The most faces that take turns: the charge and the time */
#define CTURN_FACES 2
/* No frame of its own needed: one face, or none */
#define CTURN_NEVER UINT32_MAX

/* One thing the corner can show: what it is (the caller's, its corner_kind)
 * and its width in units */
typedef struct {
	int key;
	int w;
} cturn_face;

typedef struct {
	bool     on;                 /* it has had a frame */
	int      n;                  /* the faces at the last frame */
	int      key[CTURN_FACES];   /* ...and what each was */
	int      i;                  /* the face there, or coming in */
	int      out;                /* the face going out in a turn, -1 none */
	uint32_t at;                 /* when face i's turn started */
	uint32_t seen;               /* the last frame */
	int      w_from;             /* the room's width when the turn started */
} cturn;

/* What to draw this frame */
typedef struct {
	/* The face going out (-1 for none) and the face there or coming in,
	 * indices into the faces given (-1 for none, with no faces) */
	int      face_out, face_in;
	/* Their opacity, 0 to 255 */
	int      alpha_out, alpha_in;
	/* The words' room, in units */
	int      room;
	/* Milliseconds until it changes by itself: 0 while a turn moves (every
	 * frame), the time to the next turn at rest, CTURN_NEVER for one face */
	uint32_t wait;
} cturn_frame;

/* Forgets the turns: the next frame starts at the first face, whole. For a
 * corner that is not on Both, or has nothing to show. */
void cturn_reset(cturn *t);

/* One frame at `now`: `n` faces (0 to CTURN_FACES) in turn order, the
 * charge first. Fills *out. */
void cturn_step(cturn *t, uint32_t now, const cturn_face *f, int n, cturn_frame *out);

/* The frame `ms` after the faces came, on a clock of its own: forgets the
 * turns and steps them as the screen would, a frame at each turn's moment.
 * For a shot of one moment in the turns (--status turn=MS). */
void cturn_at(cturn *t, uint32_t ms, const cturn_face *f, int n, cturn_frame *out);

#endif
