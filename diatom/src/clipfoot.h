/* SPDX-License-Identifier: GPL-3.0-only */
/* A clip's controls with VHS Effect off, and the one key at the foot of a
 * game's rewind: the film's own (ZyperOS's
 * src/nowplaying_screen.c). Diatom has no font, no marks and no theme, so the
 * launcher draws each part with the code it draws a film's with
 * (src/clipcontrols.c there), before a clip or a game starts, and this puts them
 * together as the clip moves: at the launcher's own size, scaled to the panel
 * as its screen is. No size and no place is typed here.
 *
 * With the effect on they are drawn by one code for both (tapelook.h,
 * deck_draw); the words of the keys, in the player's language, come with the
 * same file. */
#ifndef DIATOM_CLIPFOOT_H
#define DIATOM_CLIPFOOT_H

#include <stdbool.h>
#include <stdint.h>

#include "tapewords.h"

/* The parts, each a picture at its place on the canvas */
typedef enum {
	FOOT_PLAYS, FOOT_STANDS, FOOT_PLAYS_SLOW, FOOT_STANDS_SLOW, FOOT_SET_START, FOOT_SET_END,  /* the keys' row */
	FOOT_KEEP,                    /* a game's rewind: the key that saves a clip of it, and nothing else */
	FOOT_TOP, FOOT_STATES = FOOT_TOP,   /* the line at the top, on its band */
	FOOT_DISC,                    /* in the middle of one that stands */
	FOOT_REW, FOOT_FF,            /* how fast a held L2 or R2 winds */
	FOOT_DIGIT,                   /* the times' ten digits, and what stands between them: in the first band's row */
	FOOT_POINT = FOOT_DIGIT + 10, FOOT_COLON, FOOT_MINUS, FOOT_SPEED,
	FOOT_PARTS
} foot_part;
#define FOOT_WINDS 4                /* how fast: what the two marks say, and do */
#define FOOT_GLYPHS (FOOT_PARTS - FOOT_DIGIT)

/* What the file says in the player's language */
typedef enum {
	FOOT_W_BACK, FOOT_W_PAUSE, FOOT_W_PLAY, FOOT_W_SLOW, FOOT_W_NORMAL, FOOT_W_DETAILS, FOOT_W_SEEK, FOOT_W_CLIP, FOOT_W_REWIND,
	FOOT_W_START, FOOT_W_END, FOOT_W_TAPE_START, FOOT_W_TAPE_END, FOOT_W_TITLE, FOOT_WORDS
} foot_word_id;

typedef struct { int32_t x, y, w, h; } foot_rect;
typedef struct { char s[96]; int32_t w, h, cap_y, cap_h; } foot_word;   /* w 0: the recorder's own letters have it */

/* The file: this, each part's picture (BGRA, its color times its alpha), then
 * each word's alpha. Both programs are of one build and one machine, so it is
 * the structure itself. */
typedef struct {
	char      magic[4];           /* FOOT_MAGIC */
	uint32_t  size;               /* of this structure: another build's is refused */
	int32_t   w, h;               /* the canvas */
	/* For each of the keys' rows, which may take two lines: the controls' band,
	 * and its row of the times and the bar (h 0: it has none) */
	foot_rect band[FOOT_STATES], row[FOOT_STATES];
	int32_t   bar_h, gap;         /* the bar's height, and between it and a time */
	uint8_t   ground[4], track[4], fill[4], stands[4];   /* B, G, R, A */
	int32_t   en;
	float     advance[FOOT_GLYPHS];
	foot_rect part[FOOT_PARTS];   /* w 0: there is none, and nothing is drawn for it */
	foot_word word[FOOT_WORDS];
} foot_head;
#define FOOT_MAGIC "DTCF"

typedef struct {
	foot_part keys;
	bool   plays, disc;
	int    winds;                 /* -1, 0 or 1 */
	double at, len, rate;         /* in seconds, and the speed */
	double ctl;                   /* 0 to 1: how much of them is on (deck_ctl) */
} clipfoot_look;

/* The file read whole. False for none, another build's or one cut short: the
 * clip is shown with no controls over it then. */
bool clipfoot_open(const char *path, int surface_w, int surface_h);
void clipfoot_close(void);
/* A word of it, NULL without the file; and the picture of one, for deck_view */
const char *clipfoot_word(foot_word_id id);
const tape_word *clipfoot_drawn(const char *s);
bool clipfoot_english(void);
/* A time as the player writes one (mmss there) */
void clipfoot_time(double sec, char out[24]);
/* One frame's, put over the game where it is another than the last; NULL takes
 * them off. `now` in ms. */
void clipfoot_show(const clipfoot_look *l, uint64_t now);
/* A notice stands in their place until `until` */
void clipfoot_covered(uint64_t until);
/* The controls of `l` on the whole canvas, w x h, its color times its alpha,
 * for the check */
const uint32_t *clipfoot_canvas(const clipfoot_look *l, int *w, int *h);

#endif
