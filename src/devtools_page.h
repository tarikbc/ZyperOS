/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DEVTOOLS_PAGE_H
#define ZYPEROS_DEVTOOLS_PAGE_H

/* A Developer Tools page (src/devtools.h, DESIGN.md 11.80), as the shell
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
extern const dt_page_ops devtools_hwcheck_ops;
extern const dt_page_ops devtools_screen_ops;
extern const dt_page_ops devtools_sound_ops;
extern const dt_page_ops devtools_power_ops;
extern const dt_page_ops devtools_clocks_ops;
extern const dt_page_ops devtools_memory_ops;
extern const dt_page_ops devtools_network_ops;
extern const dt_page_ops devtools_logs_ops;
extern const dt_page_ops devtools_design_ops;
extern const dt_page_ops devtools_glyphs_ops;
extern const dt_page_ops devtools_model_ops;
extern const dt_page_ops devtools_text_ops;

/* ---- what the shell gives its pages ------------------------------------------ */

/* The clock the page draws by: now, or a shot's held time */
unsigned dt_now(void);
void dt_set_now(unsigned now);
/* Drawn for a shot (src/shots.c, --devtools) */
bool dt_shooting(void);
/* The page drawn whole, as a pass of the shell's loop draws it (for a page
 * that runs a loop of its own, and a shot) */
void dt_page_draw(app *a);

/* ---- what the pages read ------------------------------------------------------------
 *
 * Every file a page reads by its path on the handheld ("/sys/class/...",
 * "/proc/meminfo"), under ZYPEROS_DEVTOOLS_ROOT where that is set: a tree
 * of stand-ins, for a computer's shots (tools/fixtures/devtools-root) */
const char *dt_path(const char *abs, char *out, size_t n);
/* The file's first line, trimmed, into out; false where it is not there */
bool dt_read(const char *abs, char *out, size_t n);
/* The whole file (up to n - 1 bytes) into out; its length, -1 for none */
long dt_read_all(const char *abs, char *out, size_t n);

/* ---- the parts ------------------------------------------------------------------ */

/* The readout's width on a wide screen, the rows taking the rest */
#define DT_READOUT_W (52 * DS_GRID)

/* Whether the body is the wide screen's: the readout beside the rows */
bool dt_wide(const SDL_Rect *r);
/* The body cut into its readout and its rows: on a 4:3 screen the readout
 * `readout_h` tall over the rows, on a wide one `readout_w` wide beside
 * them; the keys' foot is the body's last line on both */
void dt_split(const SDL_Rect *r, int readout_w, int readout_h, SDL_Rect *readout, SDL_Rect *rows);
/* A list of rows in `box`, `sel` the cursor (-1 none) and `top` the first
 * shown (kept in view of the cursor), with the more marks where rows are
 * above or below; the first shown */
int dt_list(app *a, const SDL_Rect *box, const dt_row *rows, int n, int sel, int top);
/* A large figure (**title**) at its top-left (x, y), its line under it in
 * 37-unit **text-soft**; the figure's height */
int dt_figure(app *a, int x, int y, const char *big, const char *small);
/* A line through `n` values from `lo` to `hi`, `w` by `h` at (x, y), in
 * **accent-ink**: the last seconds of a value */
void dt_spark(app *a, int x, int y, int w, int h, const float *v, int n, float lo, float hi);
/* `n` steps in a row, `w` by DS_GRID * 2 at (x, y), step `cur` lit and the
 * ones under it a little */
void dt_steps(app *a, int x, int y, int w, int n, int cur);
/* A tab row's words (a page's own sections): `names`, the one `on`
 * underlined, the d-pad's < > before them, from (x, y) */
void dt_tabs(app *a, int x, int y, const char *const *names, int n, int on);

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
