/* SPDX-License-Identifier: GPL-3.0-only */
/* See hometoast.h. */
#include "hometoast.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "look.h"
#include "mp4c.h"
#include "platform.h"
#include "songpop.h"
#include "ui.h"
#include "uisound.h"

/* The key's glyph, a foot hint's */
#define KEY_SIZE 36

typedef struct {
	toastart_id art;
	toast_tone tone;
	bool gray, square, quiet;
	char head[128], body[160], picture[CFG_STR * 2], key[12], word[48];
	unsigned hold;
} item;

static item g_q[1 + HOMETOAST_WAIT];   /* the one up, or next, first */
static int g_n;
static songpop g_life;                 /* the first one's: its times alone, no words */
static bool g_said;                    /* the first one has come up */
static Uint32 g_gone_at;               /* when the last one went; 0 none yet */

/* The first one's pixels, for the theme and the words they were made for */
static uint8_t *g_px;
static toast_box g_box;
static unsigned g_serial;              /* moves with g_px: the baked texture's key */
static int g_px_theme;

static void px_drop(void)
{
	free(g_px);
	g_px = NULL;
}

static void first_gone(void)
{
	px_drop();
	songpop_hide(&g_life);
	g_said = false;
	if (g_n > 0) memmove(g_q, g_q + 1, (size_t)--g_n * sizeof *g_q);
}

bool hometoast_on(void) { return g_n > 0; }

void hometoast_clear(void)
{
	while (g_n > 0) first_gone();
	redraw_now();
}

void hometoast_show(const notice *n, const char *key, const char *word, unsigned hold_ms)
{
	item it = { .art = n->art, .tone = n->tone, .gray = n->gray, .square = n->square,
	            .quiet = n->quiet, .hold = hold_ms };
	int i;

	snprintf(it.head, sizeof it.head, "%s", n->head ? n->head : "");
	snprintf(it.body, sizeof it.body, "%s", n->body ? n->body : "");
	snprintf(it.picture, sizeof it.picture, "%s", n->picture ? n->picture : "");
	if (key && *key) {
		snprintf(it.key, sizeof it.key, "%s", key);
		snprintf(it.word, sizeof it.word, "%s", word ? word : "");
	}
	redraw_now();
	for (i = 0; i < g_n; i++)
		if (!strcmp(g_q[i].head, it.head) && !strcmp(g_q[i].body, it.body)) {
			g_q[i] = it;
			if (i == 0 && g_said) {
				px_drop();
				songpop_show(&g_life, NULL, NULL, hold_ms, plat_now_ms());
			}
			return;
		}
	if (g_n == 1 + HOMETOAST_WAIT) {
		memmove(g_q + 1, g_q + 2, (HOMETOAST_WAIT - 1) * sizeof *g_q);
		g_n--;
	}
	g_q[g_n++] = it;
}

static bool px_make(void)
{
	const item *it = &g_q[0];
	const notice n = { .head = it->head, .body = it->body, .art = it->art, .tone = it->tone,
	                   .gray = it->gray, .picture = it->picture, .square = it->square };

	if (g_px && g_px_theme == theme_index()) return true;
	px_drop();
	g_px_theme = theme_index();
	g_px = notice_pixels(&n, g_px_theme, it->key[0] ? ui_button_width(it->key, KEY_SIZE) : 0, it->word, &g_box);
	g_serial++;
	return g_px != NULL;
}

/* The slab and the key on it, once, on a texture of the toast's own size in
 * the panel's pixels, so both fade as one */
static void bake(SDL_Renderer *r, int k, int w, int h)
{
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(g_px, w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
	SDL_Texture *t = s ? SDL_CreateTextureFromSurface(r, s) : NULL;
	const float u = notice_scale();

	(void)k;
	if (t) {
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
		SDL_RenderCopy(r, t, NULL, NULL);
		SDL_DestroyTexture(t);
	}
	if (s) SDL_FreeSurface(s);
	if (!g_q[0].key[0]) return;
	SDL_RenderSetScale(r, u, u);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	ui_button(r, g_q[0].key, (int)lroundf(g_box.key_x / u) + ui_button_width(g_q[0].key, KEY_SIZE) / 2,
	          (int)lroundf(g_box.key_cy / u), KEY_SIZE, UI_BUTTON_PLAIN);
}

void toast_sound(const notice *n, bool in_game)
{
	static uis_toasts last;
	const uis_toast what = n->won ? UIS_TOAST_ACHIEVEMENT : n->tone == TOAST_FAILED ? UIS_TOAST_FAILED
	                     : n->tone == TOAST_WARNING ? UIS_TOAST_WARNING : UIS_TOAST_NEWS;
	uis_cue c;

	if (n->quiet) return;
	c = uisound_toast(&last, uisound_setting(), what, in_game, mp4c_heard(), plat_now_ms());
	if (c.level <= 0.0f) return;
	uisound_cue(c);
	/* The output let go as it ends, not kept the usual quiet spell */
	if (in_game) uisound_release();
}

/* The first one, `rise` units above its place at `alpha` of its opacity */
static void draw_first(SDL_Renderer *r, float alpha, float rise)
{
	const float u = notice_scale();
	int kind = 0, level = 0;
	SDL_FRect at;
	SDL_Texture *t;

	if (!px_make() || !(t = ui_bake(r, "hometoast", (int)g_serial, g_box.w, g_box.h, bake))) return;
	plat_osd_now(&kind, &level);
	at.w = g_box.w / u;
	at.h = g_box.h / u;
	notice_place(&at, kind != 0);
	/* A whole pixel up, or its cells blur as it slides */
	at.y -= roundf(rise * u) / u;
	SDL_SetTextureAlphaMod(t, (Uint8)(255 * alpha + 0.5f));
	SDL_RenderCopyF(r, t, NULL, &at);
}

void hometoast_draw(SDL_Renderer *r)
{
	const Uint32 now = plat_now_ms();
	float alpha, rise;
	unsigned wait;

	if (!g_n) return;
	if (!g_said) {
		if (g_gone_at && now - g_gone_at < HOMETOAST_GAP_MS) {
			redraw_at(g_gone_at + HOMETOAST_GAP_MS);
			return;
		}
		songpop_show(&g_life, NULL, NULL, g_q[0].hold, now);
		g_said = true;
		toast_sound(&(notice){ .tone = g_q[0].tone, .quiet = g_q[0].quiet }, false);
	}
	if (!songpop_at(&g_life, now, &alpha, &rise)) {
		first_gone();
		g_gone_at = now | 1;
		if (g_n) redraw_at(now + HOMETOAST_GAP_MS);
		return;
	}
	draw_first(r, alpha, rise);
	wait = songpop_wait(&g_life, now);
	redraw_at(now + (wait ? wait : 16));
}

void hometoast_shot(SDL_Renderer *r)
{
	if (!g_n) return;
	draw_first(r, 1.0f, 0.0f);
	first_gone();
}
