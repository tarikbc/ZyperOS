/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DEVTOOLS_PAGE_H
#define ZYPEROS_DEVTOOLS_PAGE_H

/* A Developer Tools page (src/devtools.h, DESIGN.md 11.77), as the shell
 * (src/devtools_screen.c) runs it: what each page's own file gives it, and
 * the parts every page draws with. A page is a file of its own,
 * src/devtools_<id>.c, its ops in the shell's table by its dt_page; the
 * shell has the heading, the count, L1/R1, Y's snapshot, B and MENU, POWER
 * and the redraw clock, and the page its body, its keys and its values. */
#include "app.h"
#include "devtools.h"
#include "keyhints.h"
#include "ui.h"

#include <SDL.h>
#include <stdio.h>

/* A row of a page: 37-unit words (**meta**), six grid steps tall, the words
 * in from the row's ends as a menu row's are */
#define DT_ROW_H   (6 * DS_GRID)
#define DT_ROW_IN  22

typedef struct {
	const char *l, *v;
	bool dim;
} dt_row;

typedef struct dt_page_ops {
	/* Opened, or turned to with L1/R1; and left (B, MENU, L1/R1, POWER) */
	void (*enter)(void);
	void (*leave)(void);
	/* Its keys this frame, past the shell's (L1/R1, Y, B, MENU, POWER) */
	void (*keys)(app *a);
	/* B pressed: true when the page took it (a line's facts closing), so
	 * the page stays */
	bool (*back)(app *a);
	/* Its body under the heading, the keys at its foot (dt_foot) */
	void (*body)(app *a, const SDL_Rect *r);
	/* Its values as text, for the snapshot */
	void (*snap)(FILE *f);
	/* Its line on the groups' list, at a glance */
	void (*line)(char *out, size_t n);
	/* Each pass: its cheap values read again when due (DS_MS_DEV_READ),
	 * and what its picture is now, for the redraw clock (pace_int) */
	unsigned (*tick)(unsigned now);
	/* True while the page wants a loop of its own: the shell hands it the
	 * panel (`run`, Buttons and Input's test), which says whether POWER was
	 * held its time (the shell turns the handheld off) */
	bool (*wants_run)(void);
	bool (*run)(app *a, int lv);
	/* A shot of it (devtools_shot): `what` its id, or a state of its own
	 * ("buttons-test"); false for a name it does not know */
	bool (*shot)(app *a, const char *what);
} dt_page_ops;

extern const dt_page_ops devtools_buttons_ops;
extern const dt_page_ops devtools_gpio_ops;

/* ---- what the shell gives its pages ------------------------------------------ */

/* The clock the page draws by: now, or a shot's held time */
unsigned dt_now(void);
void dt_set_now(unsigned now);
/* Drawn for a shot (src/shots.c, --devtools) */
bool dt_shooting(void);
/* The page drawn whole, as a pass of the shell's loop draws it (for a page
 * that runs a loop of its own, and a shot) */
void dt_page_draw(app *a);

/* ---- the parts ------------------------------------------------------------------ */

SDL_Color dt_col(ds_rgb c);
/* Whether `s` fits `room` in `f`; said on stderr where it does not
 * ("devtools: cut: ..."), which tools/devtools-shot-check.py fails on: its
 * words are no res/strings', so src/ui.c's check does not hold them */
bool dt_fits(TTF_Font *f, const char *s, int room);
/* A row: its label at the left in **text-soft**, its value at the right in
 * **text**, both **on-accent** on the focus fill where `sel`; a dim row's in
 * **text-dim** */
void dt_row_draw(app *a, int x, int y, int w, const dt_row *row, bool sel);
/* A line of 37-unit words, its top at `y` */
void dt_line_draw(app *a, int x, int y, const char *s, ds_rgb c, int anchor);
/* The keys at the body's foot, and where the content above them ends */
void dt_foot(app *a, const SDL_Rect *r, const key_hint *h, int n);
int dt_content_bottom(const SDL_Rect *r);

#endif
