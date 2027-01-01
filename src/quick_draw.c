/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings on the screen (src/quick_draw.h, DESIGN.md 11.99).
 *
 * The sheet is the screen's whole width and all of its height but
 * QUICK_PEEK, with the screen it came over dim under it. From the top: the
 * top line (the clock, the date, the battery with its charge and its time
 * left), the page of tiles, and the foot with the pages' dots.
 *
 * Every texture here is opaque where it can be: a page is the sheet's
 * ground with its tiles on it, and a tile under the cursor is its own box
 * with the ground in its four corners. Text drawn into a clear texture and
 * copied again would be blended twice and stand thin; drawn onto its own
 * ground it is blended once, and the copy is a plain one. The exception is a
 * line too long for its place on the tile under the cursor: it slides, so the
 * frame draws it, straight on the screen.
 *
 * The marks are the color drawings of design/pixel/color (src/quickart.h),
 * on whole pixels; the song's play and pause are sprites of
 * design/pixel/marks in the text's color, at osdbar_cell's pixels a cell. */
#include "quick_draw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A name that tells who or where the player is (a network, an account, an
 * address) is in a frame that src/private.h keeps out of a capture of the
 * whole screen. The sheet's pictures are made once and copied in later
 * frames, so no text is drawn in those: each picture keeps whether a name
 * is in it (a page, a tile under the cursor, and the screen under the
 * sheet), and a frame is marked here, by hand, by the
 * pictures it draws. So a picture not yet made again for a name that left
 * still marks its frames, and the screen under the sheet keeps its mark all
 * the sheet's way down and up. */
#include "private.h"
#include "canvas.h"
#include "design.h"
#include "ds/mark.h"
#include "menukeys_screen.h"
#include "home.h"
#include "look.h"
#include "osdbar.h"
#include "panel.h"
#include "pixtape_small.h"
#include "pixtape_small_tex.h"
#include "platform.h"
#include "quick_marks.h"
#include "quickart_tex.h"
#include "status.h"
#include "theme.h"
#include "ds/glyph.h"
#include "topbar.h"
#include "ui.h"

/* A tile's own places, in units from its corner: the design's
 * (design/tools/designdef.py's LAYOUT, DESIGN.md 11.99) */
#define SMALL_PAD     DS_QUICK_SMALL_PAD   /* a small tile's sides */
#define SMALL_TOP     DS_QUICK_SMALL_TOP   /* its mark's top, and its name's foot */
#define WIDE_PAD      DS_QUICK_WIDE_PAD    /* a wide tile's sides */
#define WIDE_TEXT_X   DS_QUICK_WIDE_TEXT   /* a wide tile's name: past the drawing and a gap */
#define ART           DS_QUICK_ART         /* a color drawing's box */
#define ART_MID       DS_QUICK_ART_MID     /* its middle, past the padding */
#define LINE_H        DS_QUICK_LINE        /* a line of the name's size */
#define SWITCH_H      DS_QUICK_SWITCH_H    /* a switch's small switch */
#define SWITCH_TOP    DS_QUICK_SWITCH_TOP  /* a wide tile's, from its top */
#define METER_W       DS_QUICK_METER_W     /* a meter's step */
#define METER_H       DS_QUICK_METER_H
#define METER_GAP       4
#define MARK_GAP      DS_QUICK_MARK_GAP    /* a level's mark to its first step, as the keys' pill has it */
#define TAPE_W        DS_QUICK_TAPE_W      /* the song's tape stands in the middle of this box */
#define TAPE_H        DS_QUICK_TAPE_H
#define SONG_TEXT_X   (WIDE_PAD + TAPE_W + 20)   /* past the tape and a gap */
#define SONG_KEY       32   /* Y's glyph, before the mark of what it does */
#define SONG_KEY_X    (SONG_MARK_X + 42)   /* its middle from the tile's right edge */
#define SONG_MARK_X   DS_QUICK_SONG_MARK   /* the play mark's middle from the tile's right edge, beside Y */
#define SONG_RAIL_END DS_QUICK_SONG_RAIL   /* the rail's end from the tile's right edge */
#define RAIL_H          8
#define PILL_MARK_X   DS_QUICK_PILL_MARK   /* a level's mark from its pill's end */
#define PILL_END      DS_QUICK_PILL_END    /* its last step from the other end */
#define DOT           DS_QUICK_DOT
#define DOT_STEP      DS_QUICK_DOT_STEP
#define DOT_NOW       DS_QUICK_DOT_NOW     /* the dot of the page shown */
#define HANDLE_W      DS_QUICK_HANDLE_W
#define HANDLE_H      DS_QUICK_HANDLE_H
#define DATE_GAP      DS_QUICK_DATE_GAP    /* the clock to the date */
#define BUSY_STEP_MS  400   /* a busy mark's step */
#define DIP           0.86f /* a pressed tile's light at the press */

typedef struct {
	const char *name;
	const char *const *rows;
	int n;                  /* cells a side */
} sprite;

static const sprite SPRITES[] = {
	{ "play", PIXEL_MARKS_PLAY, PIXEL_MARKS_PLAY_W },
	{ "pause", PIXEL_MARKS_PAUSE, PIXEL_MARKS_PAUSE_W },
};
#define SPRITE_N ((int)(sizeof SPRITES / sizeof SPRITES[0]))

enum { PILL_BRIGHT, PILL_VOLUME, PILL_GAME, PILLS };

static struct {
	SDL_Renderer *r;
	float k;                /* pixels a unit */
	int cell;               /* pixels a cell of a mark */
	unsigned now;           /* the frame's, for a busy mark's step */
	SDL_Texture *still;
	SDL_Texture *scene;     /* quick_draw_scene's frame, before it is set into its stage */
	bool still_private;                     /* the screen it was read from had a name on it */
	bool page_private[QUICK_PAGES_MAX];     /* a name is in the picture, as it was made */
	bool lit_private[QUICK_TILES];
	bool painted_private;                   /* tile_paint drew one since this was put down */
	SDL_Texture *body;
	unsigned body_key;
	topbar_drawn bar;
	int dots_x;             /* between the measured exit hints */
	SDL_Texture *page[QUICK_PAGES_MAX];
	unsigned page_key[QUICK_PAGES_MAX];
	SDL_Texture *lit[QUICK_TILES];          /* by place */
	unsigned lit_key[QUICK_TILES];
	SDL_Texture *pill[PILLS][2];            /* [][1] under the cursor */
	unsigned pill_key[PILLS][2];
	int pill_w[PILLS], pill_h[PILLS];       /* pixels */
	SDL_Texture *mark[SPRITE_N];
	pts_tex tape;                           /* the song's small tape (src/pixtape_small_tex.h) */
} D;

/* ---- small things ---------------------------------------------------- */

static unsigned h_int(unsigned h, unsigned v)
{
	return (h ^ v) * 16777619u;
}

static unsigned h_str(unsigned h, const char *s)
{
	if (!s) return h_int(h, 0x9e3779b9u);
	for (; *s; s++) h = h_int(h, (unsigned char)*s);
	return h_int(h, 0xffu);
}

static unsigned h_rgb(unsigned h, ds_rgb c)
{
	return h_int(h, (unsigned)c.r << 16 | (unsigned)c.g << 8 | c.b);
}

static SDL_Color mix(ds_rgb a, ds_rgb b, float t)
{
	return (SDL_Color){ (Uint8)lroundf(a.r + (b.r - a.r) * t), (Uint8)lroundf(a.g + (b.g - a.g) * t),
	                    (Uint8)lroundf(a.b + (b.b - a.b) * t), 255 };
}

/* `u` units on a whole pixel */
static float snap(float u)
{
	return roundf(u * D.k) / D.k;
}

static int px_of(int units)
{
	const int p = (int)ceilf((float)units * D.k - 0.001f);

	return p < 1 ? 1 : p;
}

static int sheet_h(void) { return canvas_h - QUICK_PEEK; }

static void fill(SDL_Renderer *r, float x, float y, float w, float h, SDL_Color c)
{
	const SDL_FRect q = { x, y, w, h };

	SDL_SetRenderDrawBlendMode(r, c.a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
	SDL_RenderFillRectF(r, &q);
}

/* What every texture depends on: the theme and its accent, the screen's
 * format and pixels, the language */
static unsigned look_key(void)
{
	const ds_theme *th = theme();
	unsigned h = 2166136261u;

	h = h_int(h, (unsigned)theme_index());
	h = h_rgb(h, th->accent);
	h = h_rgb(h, th->ground);
	h = h_int(h, (unsigned)lroundf(D.k * 4096.0f));
	h = h_int(h, (unsigned)D.cell);
	h = h_int(h, (unsigned)canvas_w);
	h = h_int(h, (unsigned)canvas_h);
	h = h_int(h, (unsigned)i18n_lang());
	/* Corners, and every other change of the look */
	h = h_int(h, look_square());
	h = h_int(h, look_gen());
	return h;
}

/* ---- a target texture ------------------------------------------------ */

typedef struct {
	SDL_Texture *was;
	SDL_Rect view, clip;
	SDL_bool clipped;
	SDL_BlendMode mode;
	Uint8 c[4];
	float sx, sy;
} kept;

/* Draw into `t` from here, in units, with what the renderer had put by */
static bool into(SDL_Renderer *r, SDL_Texture *t, kept *s)
{
	s->was = SDL_GetRenderTarget(r);
	SDL_RenderGetViewport(r, &s->view);
	s->clipped = SDL_RenderIsClipEnabled(r);
	SDL_RenderGetClipRect(r, &s->clip);
	SDL_RenderGetScale(r, &s->sx, &s->sy);
	SDL_GetRenderDrawBlendMode(r, &s->mode);
	SDL_GetRenderDrawColor(r, &s->c[0], &s->c[1], &s->c[2], &s->c[3]);
	if (SDL_SetRenderTarget(r, t) != 0) return false;
	SDL_RenderSetScale(r, D.k, D.k);
	return true;
}

static void back(SDL_Renderer *r, const kept *s)
{
	SDL_SetRenderTarget(r, s->was);
	SDL_RenderSetScale(r, s->sx, s->sy);
	SDL_RenderSetViewport(r, &s->view);
	SDL_RenderSetClipRect(r, s->clipped ? &s->clip : NULL);
	SDL_SetRenderDrawBlendMode(r, s->mode);
	SDL_SetRenderDrawColor(r, s->c[0], s->c[1], s->c[2], s->c[3]);
}

/* A target of `w` x `h` units, `*t` kept if it is that size already */
static bool target(SDL_Renderer *r, SDL_Texture **t, int w, int h, bool clear_ends)
{
	const int pw = px_of(w), ph = px_of(h);
	int tw = 0, th = 0;

	if (*t && (SDL_QueryTexture(*t, NULL, NULL, &tw, &th) != 0 || tw != pw || th != ph)) {
		SDL_DestroyTexture(*t);
		*t = NULL;
	}
	if (!*t) {
		*t = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, pw, ph);
		if (!*t) return false;
		SDL_SetTextureScaleMode(*t, SDL_ScaleModeNearest);
	}
	SDL_SetTextureBlendMode(*t, clear_ends ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
	return true;
}

/* ---- the marks ------------------------------------------------------- */

static int sprite_at(const char *name)
{
	int i;

	for (i = 0; i < SPRITE_N; i++)
		if (!strcmp(SPRITES[i].name, name)) return i;
	return -1;
}

/* A busy mark that has steps: the frame draws it, over the tile's picture,
 * so a step makes no picture again */
static bool steps_alone(const quick_tile *t, const quick_state *st)
{
	char name[48];

	if (st->phase != QUICK_BUSY || t->kind == QUICK_KIND_SONG) return false;
	snprintf(name, sizeof name, "%s-1", t->mark);
	return quickart_at(name) >= 0;
}

/* A tile's color drawing now: its step's where it has steps (a busy one
 * steps by itself) */
static int tile_art(const quick_tile *t, const quick_state *st)
{
	char name[48];
	int step = st->mark_step, i;

	if (t->id == QUICK_WIFI && step == STATUS_WIFI_HOTSPOT) return quickart_at("hotspot");
	if (st->phase == QUICK_BUSY) step = (int)(D.now / BUSY_STEP_MS % 4);
	/* off, the whole drawing in gray: no strength to say */
	if (st->phase == QUICK_OFF) step = 3;
	step = step < 0 ? 0 : step > 3 ? 3 : step;
	snprintf(name, sizeof name, "%s-%d", t->mark, step);
	if ((i = quickart_at(name)) >= 0) return i;
	return quickart_at(t->mark);
}

static SDL_Texture *sprite_tex(SDL_Renderer *r, int i)
{
	const sprite *s;
	uint32_t *px;
	int x, y;

	if (i < 0) return NULL;
	if (D.mark[i]) return D.mark[i];
	s = &SPRITES[i];
	if (!(px = calloc((size_t)s->n * s->n, sizeof *px))) return NULL;
	for (y = 0; y < s->n; y++)
		for (x = 0; x < s->n && s->rows[y][x]; x++) {
			const char c = s->rows[y][x];

			if (c == 'X') px[y * s->n + x] = 0xffffffffu;
			else if (c == 'x') px[y * s->n + x] = 0x8cffffffu;
		}
	D.mark[i] = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, s->n, s->n);
	if (D.mark[i]) {
		SDL_UpdateTexture(D.mark[i], NULL, px, s->n * (int)sizeof *px);
		SDL_SetTextureBlendMode(D.mark[i], SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(D.mark[i], SDL_ScaleModeNearest);
	}
	free(px);
	return D.mark[i];
}

/* Sprite `i` with its middle at (cx, cy) units, on whole pixels */
static void mark_at(SDL_Renderer *r, int i, float cx, float cy, SDL_Color c)
{
	SDL_Texture *t = sprite_tex(r, i);
	SDL_FRect q;
	float side;

	if (!t) return;
	side = (float)(SPRITES[i].n * D.cell);
	q.x = roundf(cx * D.k - side / 2.0f) / D.k;
	q.y = roundf(cy * D.k - side / 2.0f) / D.k;
	q.w = q.h = side / D.k;
	SDL_SetTextureColorMod(t, c.r, c.g, c.b);
	SDL_SetTextureAlphaMod(t, c.a);
	SDL_RenderCopyF(r, t, NULL, &q);
}

/* A level's pill: its two ends in steps of whole cells, or square with
 * Corners: Square, as the keys' pill (osdbar_square) */
static void pill_box(SDL_Renderer *r, float x, float y, float w, float h, SDL_Color c)
{
	static const int IN[] = { 7, 5, 3, 2, 2, 1, 1 };
	enum { ROWS = (int)(sizeof IN / sizeof IN[0]) };
	const float cell = (float)D.cell / D.k;
	int i;

	if (look_square()) {
		fill(r, x, y, w, h, c);
		return;
	}
	for (i = 0; i < ROWS; i++) {
		const float in = (float)IN[i] * cell;

		fill(r, x + in, y + (float)i * cell, w - 2 * in, cell, c);
		fill(r, x + in, y + h - (float)(i + 1) * cell, w - 2 * in, cell, c);
	}
	fill(r, x, y + ROWS * cell, w, h - 2 * ROWS * cell, c);
}

/* ---- a tile ---------------------------------------------------------- */

typedef struct {
	SDL_Color ground, name, line, mark, fail;
	SDL_Color rail, rail_on;
} tones;

static tones tones_of(bool lit)
{
	const ds_theme *th = theme();
	tones t;

	if (lit) {
		t.ground = ui_col(th->accent, 255);
		t.name = t.mark = ui_col(th->on_accent, 255);
		t.line = mix(th->accent, th->on_accent, 0.76f);
		t.fail = t.name;
		t.rail = mix(th->accent, th->on_accent, 0.28f);
		t.rail_on = ui_col(th->on_accent, 255);
	} else {
		t.ground = ui_col(th->raised, 255);
		t.name = t.mark = ui_col(th->text, 255);
		t.line = ui_col(th->text_soft, 255);
		t.fail = ui_col(th->warning, 255);
		t.rail = ui_col(th->track, 255);
		t.rail_on = ui_col(th->accent_ink, 255);
	}
	return t;
}

/* A value with steps of its own (Rumble's levels) shows them as a meter */
static bool has_meter(const quick_tile *t, const quick_state *st)
{
	return t->kind == QUICK_KIND_VALUE && st->max > 0;
}

/* Gray is off: a switch that is not on, nor on its way, and a value whose
 * meter is empty. What has no off (an action, a value of words) keeps its
 * colors. */
static bool in_gray(const quick_tile *t, const quick_state *st)
{
	return (t->kind == QUICK_KIND_SWITCH || has_meter(t, st)) && st->phase != QUICK_ON && st->phase != QUICK_BUSY;
}

/* What stands at a tile's top right in place of a word: a switch's small
 * switch (src/quickart.h), or a meter's steps. (x, y) is its right end and its middle. Its width, 0 for none. */
static int gauge_paint(SDL_Renderer *r, const quick_tile *t, const quick_state *st, const tones *c, bool lit, int x,
                       int y)
{
	if (t->kind == QUICK_KIND_SWITCH && st->phase != QUICK_UNSET) {
		const int art = quickart_switch(st->phase == QUICK_ON, lit, theme_index() == DS_DARK);

		return (int)ceilf(quickart_switch_draw(r, art, (float)x, (float)y, D.k));
	}
	if (has_meter(t, st)) {
		const int w = st->max * METER_W + (st->max - 1) * METER_GAP;
		int k;

		if (!r) return w;
		for (k = 0; k < st->max; k++)
			fill(r, snap((float)(x - w + k * (METER_W + METER_GAP))), snap((float)(y - METER_H / 2)),
			     snap((float)METER_W), snap((float)METER_H), k < st->level ? c->rail_on : c->rail);
		return w;
	}
	return 0;
}

/* The drawing, with its middle at (x, y) */
static void art_paint(SDL_Renderer *r, const quick_tile *t, const quick_state *st, bool lit, float x, float y)
{
	const quickart_tone tone = in_gray(t, st) ? QUICKART_GRAY : lit ? QUICKART_LIT : QUICKART_COLOR;

	/* a mark with no steps of its own waits at part of its weight */
	quickart_draw(r, tile_art(t, st), tone, x, y, ART, st->phase == QUICK_BUSY && !steps_alone(t, st) ? 115 : 255);
}

/* A state's line as the sheet draws, measures and compares it: every reader
 * of `line` here goes through this */
static const char *line_of(const quick_state *st)
{
	if (!st || !st->line || !st->line[0]) return NULL;
	return st->line;
}

/* The line under a wide tile's name: the state's own, and for a switch
 * that has none MENU's own words for on and off */
static const char *state_word(const quick_tile *t, const quick_state *st)
{
	if (line_of(st)) return line_of(st);
	if (t->kind != QUICK_KIND_SWITCH) return NULL;
	if (st->phase == QUICK_ON) return T(S_MENU_ON_TITLE);
	if (st->phase == QUICK_OFF) return T(S_MENU_OFF_TITLE);
	return NULL;
}

/* A name on two lines: the byte of the space it breaks at, where the longer
 * of the two lines is the shortest, and that line's width in `*two_w`; -1
 * and the name's own width for one word. The layout's width and the
 * drawing's lines are this one answer (quick_measure, tile_paint). */
static int name_break(TTF_Font *f, const char *name, int *two_w)
{
	char left[192];
	int best = ui_text_width(f, name), at = -1, i;

	for (i = 1; name[i] && i < (int)sizeof left - 1; i++) {
		int l, w;

		if (name[i] != ' ') continue;
		memcpy(left, name, (size_t)i);
		left[i] = 0;
		l = ui_text_width(f, left);
		w = ui_text_width(f, name + i + 1);
		if (w > l) l = w;
		if (l < best) {
			best = l;
			at = i;
		}
	}
	*two_w = best;
	return at;
}

/* This frame draws a picture with a name in it */
static void frame_private(void)
{
	private_mark();
}

static void text_in(SDL_Renderer *r, TTF_Font *f, const char *s, int x, int mid, int room, int anchor,
                    SDL_Color c)
{
	char fit[192];

	if (!s || !s[0] || room <= 0) return;
	ui_fit_text(f, s, fit, sizeof fit, room);
	ui_text(r, f, fit, x, ui_cap_y(f, mid), anchor, c);
}

/* A line of a tile's text: where it stands in the tile, and its room */
typedef struct {
	const char *s;
	TTF_Font *f;
	int x, mid, room;       /* its left end, or its right one with `right`; units from the tile's corner */
	bool right;
	bool name;              /* a name or a line of two things: as long as it is, and no fault where it is cut */
	SDL_Color c;
} said;

#define SAID_MOST 3

typedef struct {
	said at[SAID_MOST];
	int n;
	char first[192];        /* a tile's name up to its break */
} said_all;

static void say(said_all *all, const char *s, TTF_Font *f, int x, int mid, int room, bool right, bool name,
                SDL_Color c)
{
	if (s && s[0] && f && room > 0 && all->n < SAID_MOST)
		all->at[all->n++] = (said){ s, f, x, mid, room, right, name, c };
}

/* The song's title and artist, or the shortcut into MP4 when idle. */
static void song_says(const quick_view *v, int i, const tones *c, said_all *out)
{
	const quick_place *p = &v->plan.at[i];
	const quick_state *st = &v->st[i];
	TTF_Font *title = page_font(PAGE_GAME_TITLE);
	const int x = v->plan.usb ? WIDE_TEXT_X : SONG_TEXT_X;
	const int mid = p->h / 2, room = p->w - x - WIDE_PAD;

	if (st->phase == QUICK_UNSET) {
		if (v->plan.usb && i == 0) {
			say(out, v->name[i], ui_font(UI_F_META), x, mid - LINE_H / 2, room, false, true, c->name);
			say(out, T(S_SHELF_OPEN_MP4), ui_font(UI_F_META), x, mid + LINE_H / 2, room, false, true, c->line);
		} else say(out, v->name[i], title, x, mid, room, false, false, c->name);
		return;
	}
	if (v->plan.usb) {
		/* The Y action is in the top corner. Leave the artist the full line. */
		say(out, st->buf, title, x, mid - LINE_H / 2, p->w - x - SONG_KEY_X - SONG_KEY / 2 - 8,
		    false, true, c->name);
		say(out, line_of(st), ui_font(UI_F_META), x, mid + LINE_H / 2, room, false, true, c->line);
		return;
	}
	say(out, st->buf, title, x, mid - 42, room, false, true, c->name);
	say(out, line_of(st), ui_font(UI_F_META), x, mid - 2, room, false, true, c->line);
}

/* The name beside the switch, on two lines where one is too short (at the
 * break the layout measured); the state's line under it, on the tile's whole
 * room */
static void wide_says(const quick_view *v, int i, const tones *c, bool lit, SDL_Color line, bool two_things,
                      said_all *out)
{
	const quick_place *p = &v->plan.at[i];
	const quick_tile *t = v->tile[i];
	const quick_state *st = &v->st[i];
	TTF_Font *f = ui_font(UI_F_META);
	const int gauge = gauge_paint(NULL, t, st, c, lit, 0, 0), room = p->w - WIDE_TEXT_X - WIDE_PAD;
	const int name_room = room - (gauge ? gauge + SMALL_PAD : 0);
	const char *word = state_word(t, st);
	int two = 0, at = -1, y;

	if (ui_text_width(f, v->name[i]) > name_room) at = name_break(f, v->name[i], &two);
	if (at > 0) snprintf(out->first, sizeof out->first, "%.*s", at, v->name[i]);
	y = p->h / 2 - ((at > 0) + (word ? 1 : 0)) * LINE_H / 2;
	say(out, at > 0 ? out->first : v->name[i], f, WIDE_TEXT_X, y, name_room, false, false, c->name);
	y += LINE_H;
	if (at > 0) {
		say(out, v->name[i] + at + 1, f, WIDE_TEXT_X, y, name_room, false, false, c->name);
		y += LINE_H;
	}
	say(out, word, f, WIDE_TEXT_X, y, room, false, two_things, line);
}

/* All that place `i` says, with the cursor on it (`lit`) or elsewhere: what
 * its picture has and what a frame slides are both read from here */
static void tile_says(const quick_view *v, int i, bool lit, said_all *out)
{
	const quick_place *p = &v->plan.at[i];
	const quick_tile *t = v->tile[i];
	const quick_state *st = &v->st[i];
	const tones c = tones_of(lit);
	TTF_Font *f = ui_font(UI_F_META);
	const SDL_Color line = st->phase == QUICK_FAILED ? c.fail : c.line;
	const bool two_things = st->line_private || t->slides_w;

	out->n = 0;
	if (p->form == QUICK_FORM_PILL) return;
	if (p->form == QUICK_FORM_SONG) {
		song_says(v, i, &c, out);
		return;
	}
	if (p->form == QUICK_FORM_WIDE) {
		wide_says(v, i, &c, lit, line, two_things, out);
		return;
	}
	/* small: at the mark's right a value's word, where no switch and no
	 * meter stands; the name at the foot */
	if (!gauge_paint(NULL, t, st, &c, lit, 0, 0))
		say(out, line_of(st), f, p->w - SMALL_PAD, SMALL_TOP + ART_MID, p->w - QUICK_SMALL_SAY, true, two_things, line);
	say(out, v->name[i], f, SMALL_PAD, p->h - SMALL_TOP - LINE_H / 2, p->w - 2 * SMALL_PAD, false, false, c.name);
}

/* How much of a line its place does not hold; 0 and under where it fits */
static int said_over(const said *s)
{
	return ui_text_width(s->f, s->s) - s->room;
}

/* A line in a picture at (ox, oy), or in a frame: whole, or cut to its room */
static void said_paint(SDL_Renderer *r, const said *s, int ox, int oy)
{
	if (s->name) ui_fit_slides(true);
	text_in(r, s->f, s->s, ox + s->x, oy + s->mid, s->room, s->right ? 1 : -1, s->c);
	if (s->name) ui_fit_slides(false);
}

/* Place `i` with its corner at (ox, oy), as it is with the cursor on it
 * (`lit`) or elsewhere: its box and all in it that stands still. A level's
 * steps and the song's rail are the frame's, and so is a line too long for
 * its place under the cursor, which slides. */
static void tile_paint(SDL_Renderer *r, const quick_view *v, int i, int ox, int oy, bool lit)
{
	const quick_place *p = &v->plan.at[i];
	const quick_tile *t = v->tile[i];
	const quick_state *st = &v->st[i];
	const tones c = tones_of(lit);
	const bool art = !steps_alone(t, st);
	SDL_Rect box = { ox, oy, p->w, p->h };
	said_all all;
	int k;

	if (p->form == QUICK_FORM_PILL) {
		pill_box(r, snap((float)ox), snap((float)oy), snap((float)p->w), snap((float)p->h), c.ground);
		return;
	}
	ui_round_rect(r, &box, DS_RADIUS_CARD, c.ground);
	if (p->form == QUICK_FORM_SONG) {
		/* the tape is the frame's: its reels turn. Y stands on the thing it
		 * moves: beside the mark of what it would do */
		if (st->phase != QUICK_UNSET) {
			const int mid = oy + (v->plan.usb ? SWITCH_TOP + SWITCH_H / 2 : p->h / 2 + 42);

			ui_button(r, "Y", ox + p->w - SONG_KEY_X, mid, SONG_KEY, lit ? UI_BUTTON_ON_ACCENT : UI_BUTTON_PLAIN);
			mark_at(r, sprite_at(st->phase == QUICK_ON ? "pause" : "play"), (float)(ox + p->w - SONG_MARK_X),
			        (float)mid, c.mark);
		}
	} else if (p->form == QUICK_FORM_WIDE) {
		(void)gauge_paint(r, t, st, &c, lit, ox + p->w - WIDE_PAD, oy + SWITCH_TOP + SWITCH_H / 2);
		if (art) art_paint(r, t, st, lit, (float)(ox + WIDE_PAD + ART_MID), (float)(oy + p->h / 2));
	} else {
		/* the mark above, the name under */
		const int my = oy + SMALL_TOP + ART_MID;

		if (art) art_paint(r, t, st, lit, (float)(ox + SMALL_PAD + ART_MID), (float)my);
		(void)gauge_paint(r, t, st, &c, lit, ox + p->w - SMALL_PAD, my);
	}
	tile_says(v, i, lit, &all);
	/* Leave the title its full width when there is no room for the arrow. */
	const bool opens_list = (p->form == QUICK_FORM_WIDE && (t->id == QUICK_WIFI_INFO ||
	                         (v->plan.usb && t->id == QUICK_TRANSFER))) ||
	                        (v->plan.usb && i == 0 && t->id == QUICK_SONG && st->phase == QUICK_UNSET);
	if (opens_list && all.n && all.at[0].s == v->name[i] && said_over(&all.at[0]) <= -40)
		ui_glyph_draw(r, UI_GLYPH_CHEVRON, ox + p->w - WIDE_PAD - 16, oy + all.at[0].mid, 32, c.name);
	for (k = 0; k < all.n; k++) {
		if (st->line_private && all.at[k].s == line_of(st)) D.painted_private = true;
		if (!lit || said_over(&all.at[k]) <= 0) said_paint(r, &all.at[k], ox, oy);
	}
}

/* How long the tile under the cursor has been read: its clock starts again on
 * another tile and with other words, as every long name's does */
static unsigned slide_phase(const quick_view *v)
{
	unsigned h = 2166136261u;
	said_all all;
	int k;

	if (v->cur < 0 || v->cur >= v->plan.n) return 0;
	tile_says(v, v->cur, true, &all);
	for (k = 0; k < all.n; k++)
		if (said_over(&all.at[k]) > 0) h = h_str(h, all.at[k].s);
	return mq_phase(MQ_QUICK, (int)v->plan.at[v->cur].id, (int)h);
}

/* The lines that lit_make left to the frame, of place `i` at (x, y): under the
 * cursor they slide, all by one clock; on a tile the cursor only crosses they
 * are cut, as on the page */
static void slide_paint(SDL_Renderer *r, const quick_view *v, int i, float x, float y)
{
	const int ox = (int)lroundf(x), oy = (int)lroundf(y);
	said_all all;
	int k;

	tile_says(v, i, true, &all);
	for (k = 0; k < all.n; k++) {
		const said *s = &all.at[k];

		if (said_over(s) <= 0) continue;
		if (i != v->cur) {
			said_paint(r, s, ox, oy);
			continue;
		}
		if (s->name) ui_fit_slides(true);
		ui_text_marquee(r, s->f, s->s, ox + s->x - (s->right ? s->room : 0), ui_cap_y(s->f, oy + s->mid), s->room,
		                slide_phase(v), s->c);
		if (s->name) ui_fit_slides(false);
	}
}

/* Where the sliding lines are, for the picture's number; `*moves` with one on
 * its way and not at rest at an end */
static unsigned slide_key(const quick_view *v, unsigned h, bool *moves)
{
	said_all all;
	unsigned phase;
	int k;

	*moves = false;
	if (v->cur < 0 || v->cur >= v->plan.n) return h;
	phase = slide_phase(v);
	tile_says(v, v->cur, true, &all);
	for (k = 0; k < all.n; k++) {
		const int over = said_over(&all.at[k]);

		if (over <= 0) continue;
		h = h_int(h, (unsigned)ui_pingpong(over, phase));
		*moves |= ui_pingpong_wait(over, phase) == 0;
	}
	return h;
}

bool quick_draw_slides(const quick_view *v)
{
	bool moves;

	(void)slide_key(v, 0, &moves);
	return moves;
}

static unsigned tile_key(const quick_view *v, int i, bool lit)
{
	const quick_place *p = &v->plan.at[i];
	const quick_tile *t = v->tile[i];
	const quick_state *st = &v->st[i];
	unsigned h = look_key();

	h = h_int(h, (unsigned)p->id);
	h = h_int(h, (unsigned)p->form);
	h = h_int(h, (unsigned)p->w);
	h = h_int(h, (unsigned)p->h);
	h = h_int(h, lit);
	h = h_str(h, v->name[i]);
	if (p->form == QUICK_FORM_PILL) return h;
	h = h_int(h, (unsigned)st->phase);
	h = h_str(h, line_of(st));
	if (t->kind == QUICK_KIND_SONG) h = h_str(h, st->buf);
	else if (!steps_alone(t, st)) h = h_int(h, (unsigned)tile_art(t, st));
	return h;
}

/* ---- the textures ---------------------------------------------------- */

static unsigned page_key_of(const quick_view *v, int page)
{
	unsigned h = look_key();
	int i;

	for (i = 0; i < v->plan.n; i++) {
		const quick_place *p = &v->plan.at[i];

		if (p->page != page) continue;
		h = h_int(h, tile_key(v, i, false));
		h = h_int(h, (unsigned)p->x);
		h = h_int(h, (unsigned)p->y);
	}
	return h;
}

static bool page_make(SDL_Renderer *r, const quick_view *v, int page)
{
	const ds_theme *th = theme();
	kept s;
	int i;

	if (!target(r, &D.page[page], canvas_w, quick_page_room(canvas_h, v->plan.pages), false)) return false;
	if (!into(r, D.page[page], &s)) return false;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, th->ground.r, th->ground.g, th->ground.b, 255);
	SDL_RenderClear(r);
	D.painted_private = false;
	for (i = 0; i < v->plan.n; i++)
		if (v->plan.at[i].page == page)
			tile_paint(r, v, i, v->plan.at[i].x, v->plan.at[i].y - QUICK_TOP_H, false);
	D.page_private[page] = D.painted_private;
	back(r, &s);
	return true;
}

static bool lit_make(SDL_Renderer *r, const quick_view *v, int i)
{
	const ds_theme *th = theme();
	const quick_place *p = &v->plan.at[i];
	kept s;

	if (p->form == QUICK_FORM_PILL) return true;   /* its box is the frame's */
	if (!target(r, &D.lit[i], p->w, p->h, false)) return false;
	if (!into(r, D.lit[i], &s)) return false;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, th->ground.r, th->ground.g, th->ground.b, 255);
	SDL_RenderClear(r);
	D.painted_private = false;
	tile_paint(r, v, i, 0, 0, true);
	D.lit_private[i] = D.painted_private;
	back(r, &s);
	return true;
}

static int pill_of(quick_id id)
{
	return id == QUICK_BRIGHTNESS ? PILL_BRIGHT : id == QUICK_GAMEVOL ? PILL_GAME : PILL_VOLUME;
}

static unsigned h_share(unsigned h, float v)
{
	return h_int(h, (unsigned)lroundf(v * 4096));
}

static unsigned pill_key_of(const quick_view *v, int i, bool lit)
{
	const quick_state *st = &v->st[i];
	const osdbar_look *l = &st->bar;
	unsigned h = tile_key(v, i, lit);
	int k;

	h = h_int(h, (unsigned)st->level);
	h = h_int(h, (unsigned)st->max);
	/* the side switch crosses the speaker out */
	h = h_int(h, v->plan.at[i].id == QUICK_VOLUME && plat_muted());
	/* the boost as it moves, and nothing of it while there is none to see */
	if (l->ncells > 0 && (l->grow > 0 || l->charge > 0 || l->fill[0] > 0)) {
		for (k = 0; k < l->ncells; k++) h = h_share(h, l->fill[k]);
		h = h_share(h, l->charge);
		h = h_share(h, l->grow);
		h = h_share(h, l->morph);
		h = h_share(h, l->tick);
	}
	return h;
}

/* A level's drawing over the place of the keys' pill's mark, in the pixels
 * osdbar_render_tile made: 16 cells a side at the left, in the middle of the
 * height, its waves in the color of the steps, cream under the cursor */
static void level_art(uint32_t *px, int w, int h, int art, bool lit)
{
	const quickart *q = quickart_get(art);
	const ds_rgb wave = theme()->accent_ink;
	const int side = 16 * D.cell, top = (h - side) / 2;
	int x, y;

	if (!q) return;
	for (y = 0; y < h; y++)
		for (x = 0; x < side && x < w; x++) {
			const int cy = y < top ? -1 : (y - top) / D.cell, cx = x / D.cell;

			px[y * w + x] = cy < 0 || cy >= q->h || cx >= q->w ? 0
			                : quickart_cell(q->rows[cy][cx], lit ? QUICKART_LIT : QUICKART_COLOR, wave);
		}
}

/* A level's mark and steps as the keys' pill draws them (osdbar_render_tile),
 * for the pill of place `i`, its boost with them. Under the cursor they are
 * in the cursor's own ink: a step that is lit whole, one that is not at part
 * of it. */
static bool pill_make(SDL_Renderer *r, const quick_view *v, int i, bool lit)
{
	const quick_place *p = &v->plan.at[i];
	const quick_state *st = &v->st[i];
	const int which = pill_of(p->id), kind = which == PILL_BRIGHT ? OSDBAR_BRIGHT : OSDBAR_VOLUME;
	const int w = px_of(p->w - PILL_MARK_X - MARK_GAP - PILL_END), h = px_of(p->h);
	SDL_Texture **t = &D.pill[which][lit];
	osdbar_look look = st->bar;
	uint32_t *px;
	bool boost = false;
	int tw = 0, th = 0, k;

	if (w < 1 || h < 1 || st->max < 1) return true;
	if (!(px = malloc((size_t)w * h * sizeof *px))) return false;
	look.kind = kind;
	look.level = st->level;
	look.max = st->max;
	osdbar_render_tile(px, w, h, w, D.k, theme_index(), &look, lit ? &theme()->on_accent : NULL, true, false);
	for (k = 0; k < look.ncells; k++) boost |= look.fill[k] > 0.002f;
	/* no step to show: the frame puts the state's word there (pill_say) */
	for (k = 0; st->line && k < w * h; k++) px[k] = 0;
	level_art(px, w, h, quickart_level(v->tile[i]->mark, st->level, st->max,
	                                 which == PILL_VOLUME && plat_muted(), boost), lit);
	if (*t && (SDL_QueryTexture(*t, NULL, NULL, &tw, &th) != 0 || tw != w || th != h)) {
		SDL_DestroyTexture(*t);
		*t = NULL;
	}
	if (!*t) {
		*t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (*t) {
			SDL_SetTextureBlendMode(*t, SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(*t, SDL_ScaleModeNearest);
		}
	}
	if (*t) SDL_UpdateTexture(*t, NULL, px, w * (int)sizeof *px);
	free(px);
	D.pill_w[which] = w;
	D.pill_h[which] = h;
	return *t != NULL;
}

/* The days' and the months' names, by the clock's own numbers */
static const str_id DAYS[7] = {
	S_QUICK_DAY_0, S_QUICK_DAY_1, S_QUICK_DAY_2, S_QUICK_DAY_3, S_QUICK_DAY_4, S_QUICK_DAY_5, S_QUICK_DAY_6,
};
static const str_id MONTHS[12] = {
	S_QUICK_MONTH_1, S_QUICK_MONTH_2, S_QUICK_MONTH_3, S_QUICK_MONTH_4,  S_QUICK_MONTH_5,  S_QUICK_MONTH_6,
	S_QUICK_MONTH_7, S_QUICK_MONTH_8, S_QUICK_MONTH_9, S_QUICK_MONTH_10, S_QUICK_MONTH_11, S_QUICK_MONTH_12,
};

/* The date beside the clock, in the language's own order: with the year
 * where there is room, without it where not, and none where neither fits */
static void date_paint(SDL_Renderer *r, int left, int right)
{
	TTF_Font *f = page_font(PAGE_TOPBAR);
	time_t now = time(NULL);
	struct tm tm;
	char s[128];
	const char *day, *month;

	/* a shot's own day, and none where the shot has no clock */
	if (!shot_time(&now)) return;
	if (!f || right <= left || !localtime_r(&now, &tm) || tm.tm_year < 100) return;
	if (tm.tm_wday < 0 || tm.tm_wday > 6 || tm.tm_mon < 0 || tm.tm_mon > 11) return;
	day = T(DAYS[tm.tm_wday]);
	month = T(MONTHS[tm.tm_mon]);
	/* a month's first day is an ordinal in some languages (1er, 1º): its
	 * own two lines, with the year where there is room as on every day */
	snprintf(s, sizeof s, T(tm.tm_mday == 1 ? S_QUICK_DATE_YEAR_FIRST : S_QUICK_DATE_YEAR), day, month, tm.tm_mday,
	         tm.tm_year + 1900);
	if (ui_text_width(f, s) > right - left) {
		snprintf(s, sizeof s, T(tm.tm_mday == 1 ? S_QUICK_DATE_FIRST : S_QUICK_DATE), day, month, tm.tm_mday);
		if (ui_text_width(f, s) > right - left) return;
	}
	ui_text(r, f, s, left, ui_cap_y(f, TOPBAR_MID), -1, ui_col(theme()->text_soft, 255));
}

static int dots_w(int pages)
{
	return (pages - 1) * DOT_STEP + DOT;
}

static unsigned body_key_of(const quick_view *v)
{
	const time_t now = time(NULL);
	unsigned h = look_key();
	int i;

	h = h_int(h, (unsigned)v->plan.pages);
	h = h_int(h, v->over_menu);
	if (v->over_menu) h = h_int(h, (unsigned)mb_shown(plat_profile(), mk_menu_button()));
	h = h_int(h, (unsigned)(now / 60));
	h = h_int(h, (unsigned)(now / 10));
	/* a radio a tile just switched shows in the top line at once */
	for (i = 0; i < v->plan.n; i++)
		if (v->plan.at[i].id == QUICK_WIFI || v->plan.at[i].id == QUICK_BLUETOOTH)
			h = h_int(h, (unsigned)v->st[i].phase * 8u + (unsigned)v->st[i].mark_step);
	return h;
}

/* The middle of the header belongs to the menu while it is up. Keep the
 * clock and the measured status marks clear. A full status line still has
 * the strip above it, without changing the menu's row count. */
void quick_menu_hint(app *a, float alpha, bool paused)
{
	SDL_Renderer *r = a->r;
	const ds_theme *th = theme();
	const bool held = mk_menu_held();
	const char *key = held ? "SELECT" : "MENU";
	const char *text = T(held ? S_QUICK_NAME : S_QUICK_AGAIN);
	TTF_Font *font = ui_font(UI_F_META);
	const Uint8 al = (Uint8)(255 * alpha);
	const int pad = DS_HINTS_GAP_SPREAD, gap = DS_HINT_GAP;
	int left, right, x, cy, w, size = DS_TOPBAR_PILL;
	int kw = ui_button_width(key, size);
	SDL_Rect q;

	if (!al) return;
	header_room(&left, &right);
	w = kw + 2 * (gap + pad) + ui_text_width(font, text) + DS_MORE_W;
	if (w <= right - left) {
		cy = (MENU_TOP - 2 * DS_GRID) / 2;
		x = (canvas_w - w) / 2;
		if (x + w > right) x = right - w;
		if (x < left) x = left;
	} else {
		/* Use the same compact type and key as the shelf's footer. */
		font = page_font(PAGE_CHROME);
		size = DS_HINT_GLYPH;
		kw = ui_button_width(key, size);
		w = kw + 2 * (gap + pad) + ui_text_width(font, text) + DS_MORE_W;
		cy = DS_HINTS_ROW / 2;
		x = (canvas_w - w) / 2;
	}
	cy -= (int)((1.0f - alpha) * DS_GRID * 2);
	q = (SDL_Rect){ x, -DS_RADIUS_PANEL, w, cy * 2 + DS_RADIUS_PANEL };
	ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->edge, al));
	q.x += DS_FRAME;
	q.w -= DS_FRAME * 2;
	q.h -= DS_FRAME;
	ui_round_rect(r, &q, DS_RADIUS_CARD - DS_FRAME, ui_col(th->surface, al));
	x += pad;
	ui_button_pressed(r, key, x + kw / 2, cy, size, UI_BUTTON_PLAIN,
	                  a->in.down[held ? IN_SELECT : IN_MENU] ? 1.0f : 0.0f, 1.0f, alpha);
	x += kw + gap;
	x += ui_text(r, font, text, x, ui_cap_y(font, cy), -1, ui_col(th->text, al));
	ds_more(r, x + gap + DS_MORE_W / 2, cy - DS_MORE_H / 2, false, ui_col(th->accent_ink, al));

	/* The same left edge as Quick Settings. The paused game's scrim is
	 * dark in either theme. */
	cy = canvas_foot_y();
	font = page_font(PAGE_ACTION);
	ui_button_pressed(r, "B", DS_TOPBAR_IN + DS_HINT_GLYPH / 2, cy, DS_HINT_GLYPH,
	                  UI_BUTTON_PLAIN, 0.0f, 1.0f, alpha);
	ui_text(r, font, T(S_GAMES_BACK), DS_TOPBAR_IN + DS_HINT_GLYPH + DS_HINT_GAP,
	        ui_cap_y(font, cy), -1, ui_col(paused ? theme_at(DS_DARK)->text : th->text, al));
}

/* The sheet's ground, its edge and its handle, the top line, and the keys
 * at the two ends of the pages' dots */
static bool body_make(SDL_Renderer *r, const quick_view *v)
{
	const ds_theme *th = theme();
	const int W = canvas_w, H = sheet_h();
	const SDL_Color ground = ui_col(th->ground, 255), soft = ui_col(th->text_soft, 255);
	SDL_Rect q;
	kept s;
	int left, right;

	if (!target(r, &D.body, W, H, true)) return false;
	if (!into(r, D.body, &s)) return false;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
	SDL_RenderClear(r);
	q = (SDL_Rect){ 0, H - 2 * DS_RADIUS_PANEL - 4, W, 2 * DS_RADIUS_PANEL + 4 };
	ui_round_rect(r, &q, DS_RADIUS_PANEL, ui_col(th->edge, 255));
	q.y -= 3;
	ui_round_rect(r, &q, DS_RADIUS_PANEL, ground);
	fill(r, 0, 0, (float)W, (float)(H - DS_RADIUS_PANEL - 3), ground);
	q = (SDL_Rect){ W / 2 - HANDLE_W / 2, H - 18 - HANDLE_H, HANDLE_W, HANDLE_H };
	ui_round_rect(r, &q, HANDLE_H / 2, mix(th->ground, th->text_dim, 0.55f));

	/* The top line is the top bar itself: its clock, its marks as the home
	 * shows them, and its battery, with the charge in it and the time left
	 * beside it whatever MENU's Battery Icon says. The date stands between
	 * the clock and the marks. */
	D.bar = (topbar_drawn){ 0 };
	draw_topbar_as(r, theme_index(), soft, false, BATT_BOTH, &D.bar);
	left = D.bar.clock.w > 0 ? D.bar.clock.x + D.bar.clock.w + DATE_GAP : TOPBAR_CLOCK_X;
	right = D.bar.marks.w > 0 ? D.bar.marks.x : TOPBAR_RIGHT;
	date_paint(r, left, right - DATE_GAP);

	D.dots_x = W / 2;
	if (v->over_menu) {
		const char *key = mk_menu_held() ? T(S_HOTKEYS_MENU_BUTTON_HOLD) : "MENU";
		const int cy = H - (v->plan.pages > 1 ? QUICK_DOTS_H / 2 + 8 : DS_HINT_GLYPH / 2);
		const int back_w = page_hint_width("B", T(S_GAMES_BACK), false);
		const int close_w = page_hint_width(key, T(S_QUICK_CLOSE_BOTH), false);

		page_hint(r, "B", T(S_GAMES_BACK), DS_TOPBAR_IN, cy, false, false);
		page_hint(r, key, T(S_QUICK_CLOSE_BOTH), W - DS_TOPBAR_IN - close_w, cy, false, false);
		D.dots_x = (W + back_w - close_w) / 2;
	}
	if (v->plan.pages > 1) {
		const int cy = H - QUICK_DOTS_H / 2 - 8, half = dots_w(v->plan.pages) / 2 + DOT_NOW;
		const int lw = ui_button_width("L1", DS_HINT_GLYPH), rw = ui_button_width("R1", DS_HINT_GLYPH);

		ui_button(r, "L1", D.dots_x - half - lw / 2, cy, DS_HINT_GLYPH, UI_BUTTON_PLAIN);
		ui_button(r, "R1", D.dots_x + half + rw / 2, cy, DS_HINT_GLYPH, UI_BUTTON_PLAIN);
	}
	back(r, &s);
	return true;
}

void quick_measure(const char *name, int *name_w, int *two_w)
{
	TTF_Font *f = ui_font(UI_F_META);

	*name_w = *two_w = name && name[0] ? ui_text_width(f, name) : 0;
	if (*name_w) (void)name_break(f, name, two_w);
}

int quick_word_w(const char *s)
{
	return s && s[0] ? ui_text_width(ui_font(UI_F_META), s) : 0;
}

static void scale_read(SDL_Renderer *r);

bool quick_draw_open(quick_view *v, void (*under)(app *a))
{
	SDL_Renderer *r = v->a->r;
	kept k;

	/* target() reuses the still when a joint exit changes its backdrop. */
	scale_read(r);
	/* drawn straight into its picture: no way through the CPU, and its mark
	 * is this frame's */
	if (!target(r, &D.still, canvas_w, canvas_h, false)) return false;
	if (!into(r, D.still, &k)) {
		quick_draw_close();
		return false;
	}
	under(v->a);
	back(r, &k);
	D.still_private = private_marked();
	return true;
}

void quick_draw_close(void)
{
	if (D.still) SDL_DestroyTexture(D.still);
	D.still = NULL;
	D.still_private = false;
}

void quick_draw_forget(void)
{
	int i, j;

	quick_draw_close();
	if (D.scene) SDL_DestroyTexture(D.scene);
	D.scene = NULL;
	if (D.body) SDL_DestroyTexture(D.body);
	D.body = NULL;
	for (i = 0; i < QUICK_PAGES_MAX; i++) {
		if (D.page[i]) SDL_DestroyTexture(D.page[i]);
		D.page[i] = NULL;
	}
	for (i = 0; i < QUICK_TILES; i++) {
		if (D.lit[i]) SDL_DestroyTexture(D.lit[i]);
		D.lit[i] = NULL;
	}
	for (i = 0; i < PILLS; i++)
		for (j = 0; j < 2; j++) {
			if (D.pill[i][j]) SDL_DestroyTexture(D.pill[i][j]);
			D.pill[i][j] = NULL;
		}
	for (i = 0; i < SPRITE_N; i++) {
		if (D.mark[i]) SDL_DestroyTexture(D.mark[i]);
		D.mark[i] = NULL;
	}
	quickart_forget();
	pts_free(&D.tape);
	D.r = NULL;
}

/* The renderer's pixels a unit and a mark's cell, read as a frame starts;
 * another renderer than the textures were made on drops them all */
static void scale_read(SDL_Renderer *r)
{
	float kx = 1.0f, ky = 1.0f;

	if (D.r && D.r != r) quick_draw_forget();
	D.r = r;
	SDL_RenderGetScale(r, &kx, &ky);
	D.k = kx > 0.0f ? kx : 1.0f;
	D.cell = osdbar_cell(D.k);
	if (D.cell < 1) D.cell = 1;
}

bool quick_draw_ready(quick_view *v, int most, quick_make what)
{
	SDL_Renderer *r = v->a->r;
	const int shown = (int)lroundf(v->turn.to);
	const int passes = what == QUICK_MAKE_ALL ? 2 : 1;
	int made = 0, pass, i;
	unsigned key;

	scale_read(r);
#define MAKE(tex, kept_key, want, call) \
	do { \
		key = (want); \
		if (!(tex) || (kept_key) != key) { \
			if (most && made >= most) return false; \
			if (call) (kept_key) = key; \
			made++; \
		} \
	} while (0)
	/* made again only for another style, cell or cover color */
	const int tape_cell = v->plan.usb ? SDL_max(1, px_of(WIDE_TEXT_X - WIDE_PAD) / PTS_W) : D.cell;
	(void)pts_ready(r, &D.tape, tape_cell, pts_band_now());
	/* ahead of an opening the top line is made once: its clock is made
	 * again in the frame that opens */
	if (what != QUICK_MAKE_AHEAD || !D.body) MAKE(D.body, D.body_key, body_key_of(v), body_make(r, v));
	/* the page shown and what is under the cursor, then the rest */
	for (pass = 0; pass < passes; pass++) {
		int p;

		for (p = 0; p < v->plan.pages && p < QUICK_PAGES_MAX; p++) {
			if ((p == shown) != (pass == 0)) continue;
			MAKE(D.page[p], D.page_key[p], page_key_of(v, p), page_make(r, v, p));
		}
		for (i = 0; i < v->plan.n; i++) {
			const quick_place *pl = &v->plan.at[i];
			const bool first = i == v->cur || i == v->was || pl->form == QUICK_FORM_PILL;

			if (first != (pass == 0)) continue;
			if (pl->form == QUICK_FORM_PILL) {
				const int which = pill_of(pl->id);

				MAKE(D.pill[which][0], D.pill_key[which][0], pill_key_of(v, i, false), pill_make(r, v, i, false));
				MAKE(D.pill[which][1], D.pill_key[which][1], pill_key_of(v, i, true), pill_make(r, v, i, true));
				continue;
			}
			MAKE(D.lit[i], D.lit_key[i], tile_key(v, i, true), lit_make(r, v, i));
		}
	}
#undef MAKE
	return true;
}

/* ---- a frame --------------------------------------------------------- */

static void copy_at(SDL_Renderer *r, SDL_Texture *t, float x, float y)
{
	SDL_FRect q;
	int w, h;

	if (!t || SDL_QueryTexture(t, NULL, NULL, &w, &h) != 0) return;
	q = (SDL_FRect){ snap(x), snap(y), (float)w / D.k, (float)h / D.k };
	SDL_RenderCopyF(r, t, NULL, &q);
}

/* The song's rail, which moves by itself: the frame's own two fills */
static void rail_paint(SDL_Renderer *r, const quick_view *v, int i, float ox, float oy, bool lit)
{
	const quick_place *p = &v->plan.at[i];
	const quick_state *st = &v->st[i];
	const tones c = tones_of(lit);
	const float x = ox + (float)(v->plan.usb ? WIDE_PAD : SONG_TEXT_X);
	const float y = oy + (float)(v->plan.usb ? p->h - WIDE_PAD : p->h / 2 + 38);
	const float w = (float)(p->w - (v->plan.usb ? 2 * WIDE_PAD : SONG_TEXT_X + SONG_RAIL_END));

	if (st->phase == QUICK_UNSET || st->max <= 0 || w < 8) return;
	fill(r, snap(x), snap(y), snap(w), snap((float)RAIL_H), c.rail);
	fill(r, snap(x), snap(y), snap(w * (float)st->level / (float)st->max), snap((float)RAIL_H), c.rail_on);
}

unsigned quick_draw_picture(quick_view *v, unsigned now)
{
	unsigned h = body_key_of(v);
	bool moves;
	int i;

	h = slide_key(v, h, &moves);
	h = h_int(h, (unsigned)lroundf(v->down * 4096.0f));
	h = h_int(h, (unsigned)lroundf(tween_at(&v->turn, now) * 4096.0f));
	h = h_int(h, (unsigned)lroundf(tween_at(&v->fx, now) * 16.0f));
	h = h_int(h, (unsigned)lroundf(tween_at(&v->fy, now) * 16.0f));
	h = h_int(h, (unsigned)lroundf(tween_at(&v->fw, now) * 16.0f));
	h = h_int(h, (unsigned)lroundf(tween_at(&v->fh, now) * 16.0f));
	h = h_int(h, (unsigned)v->cur);
	if (v->dip_at && now - v->dip_at < DS_MS_PRESS) h = h_int(h, now);
	for (i = 0; i < v->plan.n; i++) {
		const quick_state *st = &v->st[i];

		if (v->plan.at[i].form == QUICK_FORM_PILL) {
			h = h_int(h, pill_key_of(v, i, i == v->cur));
			continue;
		}
		h = h_int(h, tile_key(v, i, i == v->cur));
		if (st->phase == QUICK_BUSY) h = h_int(h, now / BUSY_STEP_MS);
		if (v->plan.at[i].form == QUICK_FORM_SONG) {
			h = h_int(h, (unsigned)st->level);
			h = h_int(h, v->played_ms / 380u);
		}
	}
	return h;
}

/* A level's picture is its mark and then its steps (osdbar_render_tile):
 * the steps stand MARK_GAP further, where the keys' pill has them */
static void pill_copy(SDL_Renderer *r, SDL_Texture *t, float x, float y)
{
	const int mark = 16 * D.cell;
	SDL_Rect src;
	SDL_FRect q;
	int w, h;

	if (!t || SDL_QueryTexture(t, NULL, NULL, &w, &h) != 0 || w <= mark) return;
	src = (SDL_Rect){ 0, 0, mark, h };
	q = (SDL_FRect){ snap(x), snap(y), (float)mark / D.k, (float)h / D.k };
	SDL_RenderCopyF(r, t, &src, &q);
	src = (SDL_Rect){ mark, 0, w - mark, h };
	q = (SDL_FRect){ snap(x + (float)mark / D.k + (float)MARK_GAP), snap(y), (float)(w - mark) / D.k, (float)h / D.k };
	SDL_RenderCopyF(r, t, &src, &q);
}

/* A level's word where its steps would be: Off, for a level that has one */
static void pill_say(SDL_Renderer *r, const quick_view *v, int i, float x, float y, SDL_Color c)
{
	const quick_place *p = &v->plan.at[i];
	const char *s = v->st[i].line;
	TTF_Font *f = ui_font(UI_F_META);

	if (!s) return;
	text_in(r, f, s, (int)lroundf(x) + PILL_MARK_X + (int)lroundf(16 * D.cell / D.k) + MARK_GAP,
	        (int)lroundf(y) + p->h / 2, p->w - QUICK_PILL_SAY, -1, c);
}

/* A busy tile's mark at its step, over the tile's picture at (x, y) */
static void busy_paint(SDL_Renderer *r, const quick_view *v, int i, float x, float y, bool lit)
{
	const quick_place *p = &v->plan.at[i];
	const quick_tile *t = v->tile[i];
	const quick_state *st = &v->st[i];

	if (!steps_alone(t, st)) return;
	if (p->form == QUICK_FORM_WIDE)
		art_paint(r, t, st, lit, x + (float)(WIDE_PAD + ART_MID), y + (float)(p->h / 2));
	else
		art_paint(r, t, st, lit, x + (float)(SMALL_PAD + ART_MID), y + (float)(SMALL_TOP + ART_MID));
}

void quick_draw_frame(quick_view *v, unsigned now)
{
	SDL_Renderer *r = v->a->r;
	const ds_theme *th = theme();
	const int W = canvas_w, H = sheet_h();
	const float sy = snap(-(1.0f - v->down) * (float)H);
	const float turn = tween_at(&v->turn, now);
	const bool gliding = tween_moving(&v->fx, now) || tween_moving(&v->fy, now) ||
	                     tween_moving(&v->fw, now) || tween_moving(&v->fh, now);
	const quick_place *cur = v->cur >= 0 && v->cur < v->plan.n ? &v->plan.at[v->cur] : NULL;
	SDL_FRect f = { 0, 0, 0, 0 };
	float px;
	int first, p, i, at;
	float tape_x = (float)W;

	D.now = now;
	scale_read(r);

	/* the screen it came over, dim as far as the sheet is down */
	if (D.still) SDL_RenderCopy(r, D.still, NULL, NULL);
	if (D.still && D.still_private) frame_private();
	ui_scrim_k(r, v->where != QUICK_AT_HOME, v->down);
	copy_at(r, D.body, 0, sy);

	/* the page shown, and its neighbor while it turns */
	first = (int)floorf(turn);
	for (int slot = first; v->plan.pages > 0 && slot <= first + 1; slot++) {
		p = slot % v->plan.pages;
		if (p < 0) p += v->plan.pages;
		if (p >= QUICK_PAGES_MAX) continue;
		px = ((float)slot - turn) * (float)W;
		if (px <= (float)-W || px >= (float)W) continue;
		copy_at(r, D.page[p], px, sy + (float)QUICK_TOP_H);
		if (D.page[p] && D.page_private[p]) frame_private();
		for (i = 0; i < v->plan.n; i++) {
			const quick_place *pl = &v->plan.at[i];

			if (pl->page != p) continue;
			if (pl->form == QUICK_FORM_PILL) {
				pill_copy(r, D.pill[pill_of(pl->id)][0], px + (float)(pl->x + PILL_MARK_X), sy + (float)pl->y);
				pill_say(r, v, i, px + (float)pl->x, sy + (float)pl->y, tones_of(false).name);
			} else if (pl->form == QUICK_FORM_SONG) {
				tape_x = px;
				rail_paint(r, v, i, px + (float)pl->x, sy + (float)pl->y, false);
			} else
				busy_paint(r, v, i, px + (float)pl->x, sy + (float)pl->y, false);
		}
	}

	/* the cursor: each tile it covers as that tile is under it, as far as it
	 * covers it. On its way it is drawn in the tiles alone: the ground
	 * between two of them keeps its color as the cursor crosses it. */
	if (cur) {
		px = ((float)cur->page - turn) * (float)W;
		f = (SDL_FRect){ px + tween_at(&v->fx, now), sy + tween_at(&v->fy, now), tween_at(&v->fw, now),
		                 tween_at(&v->fh, now) };
		for (at = 0; at < v->plan.n; at++) {
			const quick_place *pl = &v->plan.at[at];
			SDL_Texture *t;
			SDL_Rect clip;
			float tx, ty, x0, y0, x1, y1;

			if (pl->page != cur->page || (at != v->cur && !gliding)) continue;
			tx = px + (float)pl->x;
			ty = sy + (float)pl->y;
			x0 = fmaxf(tx, f.x);
			y0 = fmaxf(ty, f.y);
			x1 = fminf(tx + (float)pl->w, f.x + f.w);
			y1 = fminf(ty + (float)pl->h, f.y + f.h);
			if (x1 <= x0 || y1 <= y0) continue;
			clip = (SDL_Rect){ (int)floorf(x0), (int)floorf(y0), (int)ceilf(x1) - (int)floorf(x0),
			                   (int)ceilf(y1) - (int)floorf(y0) };
			SDL_RenderSetClipRect(r, gliding ? &clip : NULL);
			if (pl->form == QUICK_FORM_PILL) {
				pill_box(r, snap(tx), snap(ty), snap((float)pl->w), snap((float)pl->h), ui_col(th->accent, 255));
				pill_copy(r, D.pill[pill_of(pl->id)][1], tx + (float)PILL_MARK_X, ty);
				pill_say(r, v, at, tx, ty, tones_of(true).name);
			} else if ((t = D.lit[at])) {
				Uint8 light = 255;

				if (at == v->cur && v->dip_at && now - v->dip_at < DS_MS_PRESS)
					light = (Uint8)lroundf(255.0f * (DIP + (1.0f - DIP) * ds_out((float)(now - v->dip_at) / DS_MS_PRESS)));
				SDL_SetTextureColorMod(t, light, light, light);
				copy_at(r, t, tx, ty);
				if (D.lit_private[at]) frame_private();
				if (pl->form == QUICK_FORM_SONG) rail_paint(r, v, at, tx, ty, true);
				else busy_paint(r, v, at, tx, ty, true);
				slide_paint(r, v, at, tx, ty);
			}
			SDL_RenderSetClipRect(r, NULL);
		}
	}

	/* the song's tape, the same on the tile's ground and under the cursor:
	 * over both, in the middle of its box, its reels at the song's time */
	for (i = 0; i < v->plan.n; i++) {
		const quick_place *pl = &v->plan.at[i];
		int tw = 0, th = 0;

		if (pl->form != QUICK_FORM_SONG) continue;
		px = tape_x;
		if (px <= (float)-W || px >= (float)W) continue;
		const int center = WIDE_PAD + (v->plan.usb ? ART_MID : TAPE_W / 2);
		pts_size(D.tape.cell, &tw, &th);
		pts_draw(r, &D.tape,
		         (int)lroundf((roundf((px + (float)(pl->x + center)) * D.k) - (float)tw / 2.0f) / D.k),
		         (int)lroundf((roundf((sy + (float)(pl->y + pl->h / 2 - TAPE_H / 2)) * D.k) + (float)(px_of(TAPE_H) - th) / 2.0f) / D.k),
		         v->played_ms);
	}

	/* the pages' dots, the one of the page shown long and on its way */
	if (v->plan.pages > 1) {
		const float x0 = (float)(D.dots_x - dots_w(v->plan.pages) / 2);
		const float y = sy + (float)(H - QUICK_DOTS_H / 2 - 8 - DOT / 2);
		/* The pages wrap, the strip of dots does not. Interpolate
		 * between its two end dots while the seam is visible. */
		const float last = (float)(v->plan.pages - 1);
		float dot = fmodf(turn, last + 1.0f);
		if (dot < 0.0f) dot += last + 1.0f;
		if (dot > last) dot = last * (last + 1.0f - dot);
		const SDL_Rect q = { (int)lroundf(x0 + dot * DOT_STEP - (DOT_NOW - DOT) / 2.0f), (int)lroundf(y), DOT_NOW,
			             DOT };

		for (p = 0; p < v->plan.pages; p++) {
			const SDL_Rect d = { (int)lroundf(x0) + p * DOT_STEP, (int)lroundf(y), DOT, DOT };

			ui_round_rect(r, &d, DOT / 2, ui_col(th->track, 255));
		}
		ui_round_rect(r, &q, DOT / 2, ui_col(th->accent_ink, 255));
	}
}

void quick_draw_scene(quick_view *v, SDL_Rect stage, unsigned now)
{
	SDL_Renderer *r = v->a->r;
	kept k;

	scale_read(r);
	(void)quick_draw_ready(v, 0, QUICK_MAKE_ALL);
	/* the whole frame at the canvas's size, clear where the sheet is not,
	 * then set into the stage: what the caller drew there shows under the
	 * scrim and below the sheet's foot */
	if (!target(r, &D.scene, canvas_w, canvas_h, true) || !into(r, D.scene, &k)) return;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	quick_draw_frame(v, now);
	back(r, &k);
	SDL_SetTextureScaleMode(D.scene, SDL_ScaleModeLinear);
	SDL_RenderCopy(r, D.scene, NULL, &stage);
}
