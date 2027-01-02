/* SPDX-License-Identifier: GPL-3.0-only */
/* See clipcontrols.h */
#include "clipcontrols.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../diatom/src/clipfoot.h"

#include "canvas.h"
#include "ds/mark.h"
#include "footline.h"
#include "i18n.h"
#include "nowplaying_screen.h"
#include "offpanel.h"
#include "platform.h"
#include "safemove.h"
#include "theme.h"
#include "ui.h"
#include "video_player.h"
#include "vidtape.h"

/* ---- the parts ----
 *
 * All on one sheet as wide as the screen, one under another, each with its own
 * x and with room over and under it, and cut from there at its own edges. */

#define ROOM 8
static const char *const GLYPH[FOOT_GLYPHS] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", ":", "-", "x \xc2\xb7 -" };
#define CELL 64                  /* a time's digit; the last of them has two */

typedef struct {
	const char *name;            /* NULL: a game's file, the one key of its rewind */
	np_foot     foot[FOOT_STATES];   /* where each of the keys' rows has the controls */
	foot_rect   in[FOOT_PARTS];  /* where to look for each on the sheet */
	int         dx[FOOT_PARTS], dy[FOOT_PARTS];   /* from there to its place on the screen */
	int         h;
} sheet;

static int hints(key_hint *h, int part)
{
	const bool slow = part == FOOT_PLAYS_SLOW || part == FOOT_STANDS_SLOW;

	if (part == FOOT_KEEP) {
		h[0] = (key_hint){ .key = "X", .label = T(S_SPEED_G_CLIP) };
		return 1;
	}
	return np_video_hints(h, part == FOOT_PLAYS || part == FOOT_PLAYS_SLOW, T(S_HOTKEYS_REWIND), T(slow ? S_MP4_HINT_NORMAL : S_MP4_HINT_SLOW),
	                      part == FOOT_SET_START ? 1 : part == FOOT_SET_END ? 2 : 0);
}

/* `h` rows of the sheet for a part whose place on the screen is at `y` */
static void strip(sheet *s, int part, int y, int h)
{
	s->in[part] = (foot_rect){ 0, s->h + ROOM, ZYPEROS_SCREEN_W, h };
	s->dy[part] = y - s->in[part].y;
	s->h += h + 2 * ROOM;
}

static void plan(sheet *s)
{
	const np_foot *f = s->foot;
	key_hint h[KEYHINTS_MAX];
	int i;

	for (i = 0; i < FOOT_STATES; i++) {
		np_foot *at = &s->foot[i];

		if ((i == FOOT_KEEP) != !s->name) continue;
		np_video_foot(at, h, hints(h, i));
		strip(s, i, at->row.y + at->row.h, ZYPEROS_SCREEN_H - at->row.y - at->row.h);
		if (i != FOOT_KEEP) continue;
		/* No times and no bar: the band is lower by their row */
		at->band.y += at->row.h + at->gap;
		at->band.h -= at->row.h + at->gap;
		at->row.y += at->row.h;
		at->row.h = 0;
	}
	if (!s->name) return;
	strip(s, FOOT_TOP, 0, f->head);
	strip(s, FOOT_DISC, (ZYPEROS_SCREEN_H - NP_VIDEO_DISC) / 2, NP_VIDEO_DISC);
	strip(s, FOOT_REW, f->head, f->head);
	strip(s, FOOT_FF, f->head, f->head);
	strip(s, FOOT_DIGIT, f->row.y, f->row.h);
	for (i = FOOT_DIGIT; i < FOOT_PARTS; i++) {
		s->in[i] = (foot_rect){ (i - FOOT_DIGIT) * CELL, s->in[FOOT_DIGIT].y, i == FOOT_SPEED ? 2 * CELL : CELL, f->row.h };
		s->dx[i] = -s->in[i].x - ROOM;
		s->dy[i] = s->dy[FOOT_DIGIT];
	}
}

static void draw(SDL_Renderer *r, void *ctx)
{
	const sheet *s = ctx;
	TTF_Font *fs = ui_font(UI_F_META);
	key_hint h[KEYHINTS_MAX];
	int i;

	for (i = 0; i < FOOT_STATES; i++)
		if (s->in[i].w) footline_draw(r, h, hints(h, i), s->foot[i].keys_cy - s->dy[i], 255);
	if (!s->name) return;
	if (s->in[FOOT_TOP].w) (void)np_video_head(r, s->name, 0, 1, s->in[FOOT_TOP].y);
	ds_play_disc(r, (ZYPEROS_SCREEN_W - NP_VIDEO_DISC) / 2, s->in[FOOT_DISC].y, NP_VIDEO_DISC, 255);
	vplay_wind_pill(r, -FOOT_WINDS, s->in[FOOT_REW].y);
	vplay_wind_pill(r, FOOT_WINDS, s->in[FOOT_FF].y);
	for (i = FOOT_DIGIT; i < FOOT_PARTS; i++)
		ui_text_tabular(r, fs, GLYPH[i - FOOT_DIGIT], s->in[i].x + ROOM, ui_cap_y(fs, s->in[i].y + s->foot[0].row.h / 2), -1, UI_TEXT_SOFT);
}

/* ---- the file ---- */

/* What is drawn on black and on white, as its color times its alpha: what is
 * the same on both has all of it */
static void lifted(SDL_Surface *black, const SDL_Surface *white)
{
	int x, y, c;

	for (y = 0; y < black->h; y++) {
		uint32_t *b = (uint32_t *)(void *)((uint8_t *)black->pixels + y * black->pitch);
		const uint32_t *w = (const uint32_t *)(const void *)((const uint8_t *)white->pixels + y * white->pitch);

		for (x = 0; x < black->w; x++) {
			int a = 0;

			for (c = 0; c < 24; c += 8) a += 255 - (int)(w[x] >> c & 255) + (int)(b[x] >> c & 255);
			a = a < 3 ? 0 : a > 765 ? 255 : (a + 1) / 3;
			b[x] = a ? (b[x] & 0xffffffu) | (uint32_t)a << 24 : 0;
		}
	}
}

/* A part's own edges in the room it was looked for in */
static foot_rect edges(const SDL_Surface *s, foot_rect in)
{
	int x0 = in.x + in.w, y0 = in.y + in.h, x1 = in.x, y1 = in.y, x, y;

	for (y = in.y; y < in.y + in.h; y++)
		for (x = in.x; x < in.x + in.w; x++) {
			if (!((const uint32_t *)(const void *)((const uint8_t *)s->pixels + y * s->pitch))[x]) continue;
			if (x < x0) x0 = x;
			if (x >= x1) x1 = x + 1;
			if (y < y0) y0 = y;
			y1 = y + 1;
		}
	return x1 > x0 ? (foot_rect){ x0, y0, x1 - x0, y1 - y0 } : (foot_rect){ 0, 0, 0, 0 };
}

static void color(uint8_t to[4], SDL_Color c)
{
	to[0] = c.b;
	to[1] = c.g;
	to[2] = c.r;
	to[3] = c.a;
}

static bool put(FILE *f, const void *p, size_t n) { return !n || fwrite(p, 1, n, f) == n; }

bool clipcontrols_write(SDL_Renderer *r, const char *name, const char *path)
{
	/* As the films' player asks for them (vplay_tape) */
	const char *const WORD[FOOT_WORDS] = {
		T(S_CONTROLS_BACK), T(S_MP4_HINT_PAUSE), T(S_MP4_HINT_PLAY), T(S_MP4_HINT_SLOW), T(S_MP4_HINT_NORMAL), T(S_GAMES_DETAILS),
		T(S_MP4_HINT_SEEK), T(S_MP4_HINT_CLIP), T(S_HOTKEYS_REWIND), T(S_MP4_SET_START), T(S_MP4_SET_END), T(S_TAPE_SET_START),
		T(S_TAPE_SET_END), name
	};
	sheet s = { .name = name };
	foot_head h = { .size = sizeof h, .w = ZYPEROS_SCREEN_W, .h = ZYPEROS_SCREEN_H, .bar_h = UI_BAR_H,
	                .en = i18n_lang() == LANG_EN };
	SDL_Surface *black, *white;
	foot_rect at[FOOT_PARTS];
	char tmp[256];
	bool ok = false;
	FILE *f = NULL;
	int i, y;

	memcpy(h.magic, FOOT_MAGIC, sizeof h.magic);
	plan(&s);
	black = offpanel(r, ZYPEROS_SCREEN_W, s.h, (ds_rgb){ 0, 0, 0 }, draw, &s);
	white = offpanel(r, ZYPEROS_SCREEN_W, s.h, (ds_rgb){ 255, 255, 255 }, draw, &s);
	if (!black || !white) goto out;
	lifted(black, white);
	for (i = 0; i < FOOT_STATES; i++) {
		const SDL_Rect *b = &s.foot[i].band, *w = &s.foot[i].row;

		h.band[i] = (foot_rect){ b->x, b->y, b->w, b->h };
		h.row[i] = (foot_rect){ w->x, w->y, w->w, w->h };
	}
	h.gap = s.foot[0].gap;
	color(h.ground, ui_col(theme()->surface, (Uint8)(255 * NP_VIDEO_BAND)));
	color(h.track, ui_col(theme()->track, 255));
	color(h.fill, ui_col(theme()->accent_ink, 255));
	color(h.stands, ui_fade(ui_col(theme()->accent_ink, 255), NP_VIDEO_STANDS));
	for (i = 0; i < FOOT_GLYPHS; i++) h.advance[i] = (float)ui_text_tabular_width(ui_font(UI_F_META), GLYPH[i]);
	for (i = 0; i < FOOT_PARTS; i++) {
		at[i] = edges(black, s.in[i]);
		if (at[i].w) h.part[i] = (foot_rect){ at[i].x + s.dx[i], at[i].y + s.dy[i], at[i].w, at[i].h };
	}
	for (i = 0; i < FOOT_WORDS; i++) {
		const tape_word *w = name && WORD[i][0] ? vidtape_word(WORD[i]) : NULL;

		snprintf(h.word[i].s, sizeof h.word[i].s, "%s", name ? WORD[i] : "");
		if (w && w->w <= TAPEWORDS_MAX_W && w->h <= TAPEWORDS_MAX_H) {
			h.word[i].w = w->w;
			h.word[i].h = w->h;
			h.word[i].cap_y = w->cap_y;
			h.word[i].cap_h = w->cap_h;
		}
	}
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	if (!(f = fopen(tmp, "wb"))) goto out;
	ok = put(f, &h, sizeof h);
	for (i = 0; ok && i < FOOT_PARTS; i++)
		for (y = 0; ok && y < at[i].h; y++)
			ok = put(f, (const uint8_t *)black->pixels + (at[i].y + y) * black->pitch + (size_t)at[i].x * 4, (size_t)at[i].w * 4);
	for (i = 0; ok && i < FOOT_WORDS; i++) {
		const tape_word *w = h.word[i].w ? vidtape_word(WORD[i]) : NULL;

		if (w) ok = put(f, w->px, (size_t)w->w * (size_t)w->h);
	}
	if (fclose(f)) ok = false;
	if (!ok || safe_rename(tmp, path)) {
		ok = false;
		unlink(tmp);
	}
out:
	SDL_FreeSurface(black);
	SDL_FreeSurface(white);
	return ok;
}

/* clipfoot= with the file at `path`, for RUN */
static void key_add(char *keys, size_t n, const char *path)
{
	const size_t at = strlen(keys);

	if (at + strlen(path) + 11 <= n) snprintf(keys + at, n - at, "%sclipfoot=%s", at ? "\t" : "", path);
}

void clipcontrols_run_key(SDL_Renderer *r, const char *name, char *keys, size_t n)
{
	const unsigned t0 = plat_now_ms();
	char path[64];

	snprintf(path, sizeof path, "/tmp/zyperos-clip-%d.dtcf", (int)getpid());
	if (!clipcontrols_write(r, name, path)) {
		fprintf(stderr, "clip: %s was not written, so it has no controls over it\n", path);
		return;
	}
	fprintf(stderr, "clip: its controls in %u ms\n", plat_now_ms() - t0);
	key_add(keys, n, path);
}

void clipcontrols_rewind_key(SDL_Renderer *r, char *keys, size_t n)
{
	static struct { bool is; ds_theme look; int lang; } has;   /* what the file was drawn in */
	const unsigned t0 = plat_now_ms();
	char path[64];

	snprintf(path, sizeof path, "/tmp/zyperos-rewind-%d.dtcf", (int)getpid());
	if (!has.is || has.lang != (int)i18n_lang() || memcmp(&has.look, theme(), sizeof has.look)) {
		has.is = clipcontrols_write(r, NULL, path);
		if (!has.is) {
			fprintf(stderr, "rewind: %s was not written, so nothing says what X does in one\n", path);
			return;
		}
		has.look = *theme();
		has.lang = (int)i18n_lang();
		fprintf(stderr, "rewind: its key in %u ms\n", plat_now_ms() - t0);
	}
	key_add(keys, n, path);
}
