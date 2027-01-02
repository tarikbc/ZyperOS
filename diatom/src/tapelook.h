/* A rewind's picture: the game's, as a video tape shows it searched.
 *
 * Drawn into a picture of its own, at the game's size (a small screen's
 * twice or three times that, so the words fit), and presented as any frame
 * is: so every port shows it, under the player's display mode and filter,
 * and none has a shader for it. It costs the main chip a millisecond or two
 * while the game stands still.
 *
 * What a tape does is from sources, not made up: noise bars, color that
 * slips and drains, a darker picture on search (camcorder manuals: Sanyo
 * VM-RZ1P, JVC GR-SZ5000); a top that flags, a foot that hooks over, strips
 * torn sideways, white dropouts (AV Artifact Atlas: time base error,
 * dropout); a picture that loses its vertical hold and rolls, the dark gap
 * between two pictures (45 of 525 lines) in it (repairfaq.org).
 *
 * Pure: the picture from its arguments and the time given, so
 * test/tapelook_test.c draws it with no port. */
#ifndef DIATOM_TAPELOOK_H
#define DIATOM_TAPELOOK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tapewords.h"

typedef struct {
	double k;             /* 0 to 1: how much of a tape it is */
	double worn;          /* 0 to 1: how far the tracking is off */
	bool   forward;       /* the bars run the other way */
	const char *top, *under, *foot;   /* the words, NULL for none */
	/* Over a game that plays: slow motion's own look, how long it has been
	 * on, and how far it and the words have gone again, 0 to 1 */
	bool     slow;
	uint64_t slow_ms;
	double   gone, foot_gone;
	/* A picture that stands still (with `slow`): the noise a step to it makes
	 * runs down from `still_y` of the height and is gone after `still` ms,
	 * and the picture is clean. 0: slow motion's. */
	unsigned still;
	double   still_y;
	/* VHS Effect off, in a language with drawn words (tapewords.h): one
	 * small clean line at the top right, and nothing else on the picture */
	bool     plain;
	bool     recap;         /* Last Time On, including its final prompt */
	/* A small time bar at the foot, never bent by the tape's look: how much of
	 * it is on (0 none), and the place on it, 0 to 1 */
	double   bar, at;
	/* A key at the foot and what it does ("X SAVE A CLIP"), the row under
	 * `foot`, and how far it has gone, 0 to 1. NULL: none, and `foot` has its
	 * row. Straight and even whatever the tape does: a key is read while it is
	 * held, at any speed. */
	const char *key;
	double   key_gone;
} tape_look;

/* A rewind begins: the hold it had on its picture is forgotten */
void tape_begin(void);
/* How often the picture has lost its hold since: each is a gap in the sound */
unsigned tape_slips(void);
/* The picture, XRGB8888, w and h its size, w * 4 a row, good until the next;
 * NULL without the memory. `px` RGB565 (bpp 2) or XRGB8888, rows
 * `pitch` bytes apart;
 * `ms` a clock. */
const uint32_t *tape_draw(const void *px, int w, int h, size_t pitch, int bpp, const tape_look *l,
                          uint64_t ms, int *ow, int *oh);
void tape_free(void);

/* The speed of a rewind held for `ms`: 1.5x for its first second, 4x at 3 s,
 * 6x from 5.5 s; and how worn it looks there, from 2.5x to 6x */
#define TAPE_FORWARD 1.5
double tape_speed(uint64_t ms);
double tape_worn(double speed);

/* ---- the video player's controls ----
 *
 * One drawing for both of its programs: a film and a recording in the
 * launcher (ZyperOS's src/vidtape.c, which is built from this file) and a clip
 * in Diatom. The picture is put in the page, which is the whole screen, and
 * comes back with the words, the keys and the time bar on it, as a tape shows
 * them. A caller says what they are; no caller has a size or a place. */
#define DECK_W 640
#define DECK_H 480

typedef enum { DECK_PLAY, DECK_STILL, DECK_JOG, DECK_REW, DECK_FF, DECK_SLOW, DECK_SET_START, DECK_SET_END } deck_kind;

/* The eight places of the keys, two rows of four, and the key at each */
enum { DECK_B, DECK_A, DECK_Y, DECK_X, DECK_SIDES, DECK_L1, DECK_L2, DECK_KEYS = 8 };
extern const char *const DECK_KEY[DECK_KEYS];

typedef struct {
	deck_kind   kind;
	double      ctl;            /* 0 to 1: how much of the controls is on (deck_ctl) */
	double      at, len, rate;  /* the second, the length, the speed */
	double      from, to;       /* the part that loops or is set, `to` 0 for none */
	const char *time, *title;   /* the time played as it is written, and its name */
	const char *say[DECK_KEYS]; /* the word beside each key, NULL or "" for none */
	/* The two lines at the top right where they are not the kind's own, and how
	 * far they have gone again, 0 to 1; a line at the foot */
	const char *top, *under, *foot;
	double      top_gone;
	bool        en;             /* in English, which is the recorder's letters */
	/* `s` drawn in the interface's face, for what those have not; NULL: none */
	const tape_word *(*word)(const char *s);
	/* What is laid over them on the page (the launcher's Details), and how far
	 * it is up, 0 to 1 */
	void      (*over)(uint64_t ms);
	double      rise;
} deck_view;

/* The page the picture goes in, DECK_W x DECK_H XRGB8888; NULL without memory */
uint32_t *deck_page(void);
/* A game's picture in the page, `w` x `h` of `bpp` bytes a dot, no gap between
 * its rows: at `x`, `y`, `across` and `down` of the page, each dot of it from
 * the two it lies between each way, whole ones but at their edges. Black where
 * it is not. */
void deck_put(const void *px, int w, int h, int bpp, double x, double y, double across, double down);
/* The page done, good until the next; NULL without memory. `now` a clock in ms. */
const uint32_t *deck_draw(const deck_view *v, uint64_t now);
/* The player opens: nothing of the last one is on it. With `still`, a shot's:
 * all of it in its place */
void deck_reset(bool still, uint64_t now);
/* How much of the controls is on the page yet, 0 to 1 */
double deck_shown(void);
/* A word that did not fit, for the launcher's check; NULL for none */
const char *deck_cut(void);

/* How long the controls stay after a press, and how they come and go, with the
 * effect and without it: `ctl` of them is on, `dt` ms on */
#define DECK_STAYS_MS 3000
#define DECK_IN_MS    120
#define DECK_OUT_MS   200
double deck_ctl(double ctl, bool up, double dt);

/* A game's name as the tape's label has it: from its file, no (region) tags,
 * capitals, one line of `most` letters */
void tape_name(const char *path, char *out, size_t cap, int most);

#endif
