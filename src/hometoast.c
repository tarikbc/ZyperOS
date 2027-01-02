/* SPDX-License-Identifier: GPL-3.0-only */
/* See hometoast.h. */
#include "hometoast.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif
#include "look.h"
#include "mp4c.h"
#include "platform.h"
#include "private.h"
#include "record.h"
#include "songpop.h"
#include "topbar.h"
#include "ui.h"
#include "uisound.h"

/* A wait's, which the frame after it ends: longer than any */
#define WAIT_HOLD_MS 600000u
#define KEEP_HOLD_MS 0x3fffffffu      /* until it is let go (hometoast_keep) */

/* The key's glyph, a foot hint's */
#define KEY_SIZE NOTICE_KEY_SIZE

typedef struct {
	toastart_id art;
	toast_tone tone;
	bool gray, square, quiet, whole, secret, wait, keep;
	char head[256], body[512], picture[CFG_STR * 2], key[12], word[48];
	unsigned hold;
} item;

static item g_q[1 + HOMETOAST_WAIT];   /* the one up, or next, first */
static int g_n;
static songpop g_life;                 /* the first one's: its times alone, no words */
static bool g_said;                    /* the first one has come up */
static bool g_stands;                  /* and was drawn at rest (hometoast_stands) */
static enum { WAIT_NEW, WAIT_DRAWN, WAIT_OVER } g_wait;   /* a wait's (hometoast_wait): its one frame */
static Uint32 g_gone_at;               /* when the last one went; 0 none yet */

/* A toast's pixels, for the theme and the words they were made for */
typedef struct {
	uint8_t *px;
	toast_box box;
	unsigned serial;               /* moves with px: the baked texture's key */
	int theme;
	char key[12];                  /* the button on it, "" none */
	bool secret;                   /* a private name in it, or a picture of one */
} made;
static made g_first, g_laid, g_live;   /* the queue's first, hometoast_lay's, hometoast_live's */

/* The words are drawn once, on the slab, and the mark is each frame's
 * (src/private.h): so whether they have a secret is kept with the pixels */
static bool names(const char *s) { return private_plain(s) != s; }

static void made_drop(made *m)
{
	free(m->px);
	m->px = NULL;
}

static void px_drop(void) { made_drop(&g_first); }

static void first_gone(void)
{
	px_drop();
	songpop_hide(&g_life);
	g_said = g_stands = false;
	if (g_n > 0) memmove(g_q, g_q + 1, (size_t)--g_n * sizeof *g_q);
#ifdef ZYPEROS_DESK
	desk_note_message(NULL);
#endif
}

/* `it` at `i`, the ones from there on after it, the oldest waiting dropped for
 * it when there is no place. At the head, the one up waits its turn again. */
static void put_in(const item *it, int i)
{
	if (i == 0 && g_n) {
		px_drop();
		songpop_hide(&g_life);
		g_said = g_stands = false;
	}
	if (g_n == 1 + HOMETOAST_WAIT) {
		const int old = i == 0 ? 0 : 1;

		memmove(g_q + old, g_q + old + 1, (size_t)(g_n - 1 - old) * sizeof *g_q);
		g_n--;
		if (i > old) i--;
	}
	memmove(g_q + i + 1, g_q + i, (size_t)(g_n - i) * sizeof *g_q);
	g_q[i] = *it;
	g_n++;
}

bool hometoast_on(void) { return g_n > 0; }
bool hometoast_stands(void) { return g_stands; }

bool hometoast_drop(const char *head, const char *body)
{
	float k, rise;

	for (int i = 0; i < g_n; i++) {
		if (strcmp(g_q[i].head, head) || strcmp(g_q[i].body, body)) continue;
		/* Its time over, and only not drawn since */
		if (i == 0 && g_said && !songpop_at(&g_life, plat_now_ms(), &k, &rise)) return false;
		if (i == 0) first_gone();
		else memmove(g_q + i, g_q + i + 1, (size_t)(--g_n - i) * sizeof *g_q);
		redraw_now();
		return true;
	}
	return false;
}

void hometoast_clear(void)
{
	while (g_n > 0) first_gone();
	redraw_now();
}

static bool px_make(void)
{
	const item *it = &g_q[0];
	const notice n = { .head = it->head, .body = it->body, .art = it->art, .tone = it->tone,
	                   .gray = it->gray, .picture = it->picture, .square = it->square, .whole = it->whole };

	if (g_first.px && g_first.theme == theme_index()) return true;
	px_drop();
	g_first.theme = theme_index();
	snprintf(g_first.key, sizeof g_first.key, "%s", it->key);
	g_first.secret = it->secret || names(it->head) || names(it->body);
	g_first.px = notice_pixels(&n, g_first.theme, it->key[0] ? ui_button_width(it->key, KEY_SIZE) : 0,
	                           it->word, &g_first.box);
	g_first.serial++;
	return g_first.px != NULL;
}

/* How long the first one is held */
static unsigned first_hold(void)
{
	int lines;

	if (g_q[0].wait) return WAIT_HOLD_MS;
	if (g_q[0].keep) return KEEP_HOLD_MS;
	if (g_q[0].hold) return g_q[0].hold;
	lines = px_make() ? g_first.box.lines : 1;
	return lines < 2 ? DS_MS_HOLD_SHORT : DS_MS_HOLD_LONG + (unsigned)(lines - 2) * DS_MS_HOLD_LINE;
}

void hometoast_show(const notice *n, const char *key, const char *word, unsigned hold_ms)
{
	item it = { .art = n->art, .tone = n->tone, .gray = n->gray, .square = n->square,
	            .quiet = n->quiet, .whole = n->whole, .secret = n->secret, .hold = hold_ms };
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
		if ((g_q[i].quiet && it.quiet) || (!strcmp(g_q[i].head, it.head) && !strcmp(g_q[i].body, it.body))) {
			g_q[i] = it;
			if (i == 0) {
				px_drop();
				g_stands = false;
			}
			if (i == 0 && g_said) {
				songpop_show(&g_life, NULL, NULL, first_hold(), plat_now_ms());
#ifdef ZYPEROS_DESK
				desk_note_message(it.head);
#endif
			}
			return;
		}
	put_in(&it, g_n && g_q[g_n - 1].keep ? g_n - 1 : g_n);
}

/* The slab with its words, once, on a texture of the toast's own size in the
 * panel's pixels */
static const made *g_baking;

static void bake(SDL_Renderer *r, int k, int w, int h)
{
	const made *m = g_baking;
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(m->px, w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
	SDL_Texture *t = s ? SDL_CreateTextureFromSurface(r, s) : NULL;

	(void)k;
	if (t) {
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
		SDL_RenderCopy(r, t, NULL, NULL);
		SDL_DestroyTexture(t);
	}
	if (s) SDL_FreeSurface(s);
}

/* `m` at `at`, whose size is its own; `what` is its name among the bakes */
static bool put(SDL_Renderer *r, const char *what, const made *m, float alpha, const SDL_FRect *at)
{
	SDL_Texture *t;

	g_baking = m;
	if (!(t = ui_bake(r, what, (int)m->serial, m->box.w, m->box.h, bake))) return false;
	if (m->secret) private_mark();
	SDL_SetTextureAlphaMod(t, (Uint8)(255 * alpha + 0.5f));
	SDL_RenderCopyF(r, t, NULL, at);
	/* The key as every hint has it, in units on the screen: its rows are a
	 * unit each, and at under a pixel a unit some would be none on the slab */
	if (m->key[0]) {
		const float u = notice_scale();

		ui_button_pressed(r, m->key, (int)lroundf(at->x + m->box.key_x / u) + ui_button_width(m->key, KEY_SIZE) / 2,
		                  (int)lroundf(at->y + m->box.key_cy / u), KEY_SIZE, UI_BUTTON_PLAIN, 0.0f, 1.0f, alpha);
	}
	return true;
}

/* Where `m` stands, `rise` units above it: a whole pixel, or its cells blur
 * as it slides */
static SDL_FRect stands(const made *m, float rise)
{
	const float u = notice_scale();
	SDL_FRect at = { 0, 0, m->box.w / u, m->box.h / u };
	int kind = 0, level = 0;

	plat_osd_now(&kind, &level);
	notice_place(&at, kind != 0);
	at.y -= roundf(rise * u) / u;
	return at;
}

/* How much of `s` is its title, and where what comes after it begins: to a line
 * break, or to the first sentence's end, its full stop left out, the only
 * sentence's too. A script that has no spaces has none after its marks either. */
static size_t sentence(const char *s, const char **next)
{
	static const struct { const char *mark; bool stop; } END[] = {
		{ "\n", true }, { ". ", true }, { "! ", false }, { "? ", false },
		{ "\u3002", true }, { "\uff01", false }, { "\uff1f", false } };

	for (const char *p = s; *p; p++)
		for (size_t i = 0; i < sizeof END / sizeof *END; i++) {
			const size_t n = strlen(END[i].mark), space = END[i].mark[n - 1] == ' ';

			if (strncmp(p, END[i].mark, n) || !p[n]) continue;
			*next = p + n;
			return (size_t)(p - s) + (END[i].stop ? 0 : n - space);
		}
	*next = s + strlen(s);
	if (*next - s >= 3 && !strcmp(*next - 3, "...")) return (size_t)(*next - s);
	for (size_t i = 0; i < sizeof END / sizeof *END; i++) {
		const size_t n = strcspn(END[i].mark, " ");

		if (END[i].stop && *next - s > (ptrdiff_t)n && !strncmp(*next - n, END[i].mark, n)) return (size_t)(*next - s) - n;
	}
	return (size_t)(*next - s);
}

void hometoast_say(toastart_id art, toast_tone tone, const char *text, bool quiet)
{
	const char *nl = strchr(text, '\n');
	char head[sizeof g_q[0].head];

	snprintf(head, sizeof head, "%.*s", nl ? (int)(nl - text) : (int)strlen(text), text);
	hometoast_show(&(notice){ .head = head, .body = nl ? nl + 1 : NULL, .art = art, .tone = tone,
	                          .quiet = quiet, .whole = true }, NULL, NULL, 0);
}

void hometoast_sentences(toastart_id art, toast_tone tone, const char *text, bool quiet)
{
	const char *rest;
	char head[sizeof g_q[0].head];
	const size_t n = sentence(text, &rest);

	ui_fit_drawn(text);    /* in two parts, said whole to the host's check */
	snprintf(head, sizeof head, "%.*s", (int)n, text);
	hometoast_show(&(notice){ .head = head, .body = rest, .art = art, .tone = tone,
	                          .quiet = quiet, .whole = true }, NULL, NULL, 0);
}

void hometoast_about(toastart_id art, toast_tone tone, const char *about, const char *text, bool quiet)
{
	char body[sizeof g_q[0].body];

	ui_fit_drawn(text);    /* its full stop may be new to it */
	hometoast_show(&(notice){ .head = about, .body = i18n_sentence(text, body, sizeof body), .art = art, .tone = tone,
	                          .quiet = quiet, .whole = true }, NULL, NULL, 0);
}

void hometoast_wait(toastart_id art, const char *text)
{
	const char *nl = strchr(text, '\n');
	item it = { .art = art, .quiet = true, .whole = true, .wait = true };

	snprintf(it.head, sizeof it.head, "%.*s", nl ? (int)(nl - text) : (int)strlen(text), text);
	snprintf(it.body, sizeof it.body, "%s", nl ? nl + 1 : "");
	redraw_now();
	g_wait = WAIT_NEW;
	if (g_n && g_q[0].quiet) {
		if (strcmp(g_q[0].head, it.head) || strcmp(g_q[0].body, it.body) || g_q[0].art != it.art) {
			px_drop();
			g_stands = false;
		}
		g_q[0] = it;
		if (g_said) songpop_show(&g_life, NULL, NULL, first_hold(), plat_now_ms());
		return;
	}
	put_in(&it, 0);
}

void hometoast_keep(toastart_id art, toast_tone tone, const char *text)
{
	const int i = g_n - 1;
	const bool has = g_n && g_q[i].keep;
	item it = { .art = art, .tone = tone, .whole = true, .keep = true };
	const char *rest;
	size_t n;

	if (!text) {
		if (!has) return;
		if (i || !g_said) {
			g_n--;
		} else {
			g_q[0].keep = false;
			g_life.changed_at = plat_now_ms() - g_life.hold_ms;
		}
		redraw_now();
		return;
	}
	n = sentence(text, &rest);
	ui_fit_drawn(text);
	snprintf(it.head, sizeof it.head, "%.*s", (int)n, text);
	snprintf(it.body, sizeof it.body, "%s", rest);
	if (!has) {
		put_in(&it, g_n);
	} else {
		if (g_q[i].art == art && g_q[i].tone == tone && !strcmp(g_q[i].head, it.head) &&
		    !strcmp(g_q[i].body, it.body)) return;
		g_q[i] = it;
		if (i == 0) {
			px_drop();
			g_stands = false;
		}
	}
	redraw_now();
}

void toast_sound(const notice *n, bool in_game)
{
	static uis_toasts last;
	const uis_toast what = n->won ? UIS_TOAST_ACHIEVEMENT : n->tone == TOAST_FAILED ? UIS_TOAST_FAILED
	                     : n->tone == TOAST_WARNING ? UIS_TOAST_WARNING : UIS_TOAST_NEWS;
	uis_cue c;

	if (n->quiet) return;
	c = uisound_toast(&last, uisound_setting(), what, in_game, mp4c_heard() || record_runs(), plat_now_ms());
	if (c.level <= 0.0f) return;
	uisound_cue(c);
	/* The output let go as it ends, not kept the usual quiet spell */
	if (in_game) uisound_release();
}

/* The first one, `rise` units above its place at `alpha` of its opacity */
static void draw_first(SDL_Renderer *r, float alpha, float rise)
{
	SDL_FRect at;

	if (!px_make()) return;
	at = stands(&g_first, rise);
	put(r, "hometoast", &g_first, alpha, &at);
}

void hometoast_lay(SDL_Renderer *r, const notice *n, float alpha, int foot)
{
	static char said[512];
	char now[sizeof said];
	const float u = notice_scale();
	SDL_FRect at;

	snprintf(now, sizeof now, "%d %d %s\n%s", n->art, n->tone, n->head, n->body ? n->body : "");
	if (!g_laid.px || g_laid.theme != theme_index() || strcmp(said, now)) {
		made_drop(&g_laid);
		g_laid.theme = theme_index();
		g_laid.secret = n->secret || names(n->head) || names(n->body);
		g_laid.px = notice_pixels(n, g_laid.theme, 0, NULL, &g_laid.box);
		g_laid.serial++;
		memcpy(said, now, sizeof said);
	}
	if (!g_laid.px) return;
	at = (SDL_FRect){ 0, 0, g_laid.box.w / u, g_laid.box.h / u };
	notice_place(&at, false);
	at.y = roundf(foot * u - g_laid.box.h) / u;
	put(r, "hometoast-lay", &g_laid, alpha, &at);
}

/* The live toast as its last frame had it. It draws every frame it is up, so
 * one this old is gone. */
#define LIVE_GONE_MS 100
static struct { int x0, x1; float k; Uint32 at; } g_live_over;

int hometoast_shot_ms = -1;

/* A shot's toast: at rest as it is drawn, or as it is that long after it came */
static bool shot_life(float *k, float *rise)
{
	*k = 1.0f;
	*rise = 0.0f;
	if (hometoast_shot_ms < 0) return true;
	songpop_show(&g_life, NULL, NULL, first_hold(), 0);
	return songpop_at(&g_life, (unsigned)hometoast_shot_ms, k, rise);
}

float hometoast_over_bar(int *x0, int *x1)
{
	const Uint32 now = plat_now_ms();
	float k = 0.0f, rise;

	if (g_n) {
		SDL_FRect at;

		if (!g_said) {
			if (!shot_st.shot || !shot_life(&k, &rise)) k = 0.0f;
		} else if (!songpop_at(&g_life, now, &k, &rise)) k = 0.0f;
		if (k <= 0.0f || !px_make()) return 0.0f;
		at = stands(&g_first, 0.0f);
		/* Under the level bar it is under the clock's row too */
		if (at.y >= TOPBAR_TOP + STATUS_ROW) return 0.0f;
		*x0 = (int)floorf(at.x);
		*x1 = (int)ceilf(at.x + at.w);
		return k;
	}
	if (g_live_over.k <= 0.0f) return 0.0f;
	if (now - g_live_over.at >= LIVE_GONE_MS) {
		g_live_over.k = 0.0f;
		return 0.0f;
	}
	/* Its last frame leaves a little of it, so the bar is drawn once more */
	redraw_at(g_live_over.at + LIVE_GONE_MS);
	*x0 = g_live_over.x0;
	*x1 = g_live_over.x1;
	return g_live_over.k;
}

int hometoast_over(const char *news, const char *detail, int stand_w)
{
	/* The news in the pixels it slides by: its own face's */
	const int room = notice_room(stand_w);
	const int n = (int)((notice_head_w(news) - room) / notice_head_k());
	const int d = ui_text_width(ui_font(UI_F_META), detail) - room;

	return n > d ? n : d;
}

bool hometoast_live(SDL_Renderer *r, const char *news, int stand_w, int detail_w, unsigned phase,
                    float alpha, float rise, toast_live *out)
{
	static char said[256];
	static int was_stand, was_w;
	TTF_Font *fh = ui_font(UI_F_TITLE), *fb = ui_font(UI_F_META);
	const float u = notice_scale(), k = notice_head_k();
	const int room = notice_room(stand_w), full = notice_head_w(news);
	const bool slides = full > room;
	const int head_w = slides ? room : full;
	const toast_box *b = &g_live.box;
	SDL_FRect at;

	if (!fb) return false;
	if (!fh) fh = fb;
	if (detail_w > room) detail_w = room;
	/* As wide as its longer line, so a count that grows a digit makes it
	 * again only where that line is the longer one */
	if (detail_w < head_w) detail_w = head_w;
	ui_fit_drawn(news);
	if (!g_live.px || g_live.theme != theme_index() || was_stand != stand_w || was_w != detail_w || strcmp(said, news)) {
		made_drop(&g_live);
		g_live.theme = theme_index();
		g_live.secret = names(news);
		g_live.px = notice_slab(slides ? NULL : news, stand_w, head_w, detail_w, g_live.theme, &g_live.box);
		g_live.serial++;
		was_stand = stand_w;
		was_w = detail_w;
		snprintf(said, sizeof said, "%s", news);
	}
	if (!g_live.px) return false;
	at = stands(&g_live, rise);
	if (!put(r, "hometoast-live", &g_live, alpha, &at)) return false;
	g_live_over.x0 = (int)floorf(at.x);
	g_live_over.x1 = (int)ceilf(at.x + at.w);
	g_live_over.k = at.y + rise >= TOPBAR_TOP + STATUS_ROW ? 0.0f : alpha;
	g_live_over.at = plat_now_ms();
	if (slides) {
		float sx, sy;

		/* The title's face at the small one's size, as the slab has it */
		SDL_RenderGetScale(r, &sx, &sy);
		SDL_RenderSetScale(r, sx * k, sy * k);
		ui_text_marquee(r, fh, news, (int)lroundf((at.x + b->text_x / u) / k),
		                (int)lroundf((at.y + b->head_base / u) / k) - TTF_FontAscent(fh), (int)(room / k), phase,
		                ui_fade(ui_col(theme()->text, 255), alpha));
		SDL_RenderSetScale(r, sx, sy);
	}
	*out = (toast_live){ .x = (int)lroundf(at.x + b->text_x / u),
	                     .top = (int)lroundf(at.y + b->body_base / u) - TTF_FontAscent(fb), .w = room,
	                     .cx = at.x + (b->tile.x + b->tile.w / 2.0f) / u, .cy = at.y + b->slab_h / 2.0f / u };
	return true;
}

void hometoast_draw(SDL_Renderer *r)
{
	const Uint32 now = plat_now_ms();
	float alpha, rise;
	unsigned wait;

	if (!g_n) return;
	if (!g_said) {
		if (!g_q[0].wait && g_gone_at && now - g_gone_at < HOMETOAST_GAP_MS) {
			redraw_at(g_gone_at + HOMETOAST_GAP_MS);
			return;
		}
		songpop_show(&g_life, NULL, NULL, first_hold(), now);
		g_said = true;
		toast_sound(&(notice){ .tone = g_q[0].tone, .quiet = g_q[0].quiet }, false);
#ifdef ZYPEROS_DESK
		if (!g_q[0].keep) desk_note_message(g_q[0].head);
#endif
	}
	if (g_q[0].wait && g_wait == WAIT_NEW) {
		/* No frame comes to move it in */
		g_life.shown_at = now - DS_MS_QUICK;
		g_wait = WAIT_DRAWN;
	} else if (g_q[0].wait && g_wait == WAIT_DRAWN) {
		g_life.changed_at = now - g_life.hold_ms;
		g_wait = WAIT_OVER;
	}
	if (!songpop_at(&g_life, now, &alpha, &rise)) {
		first_gone();
		g_gone_at = now | 1;
		if (g_n) redraw_at(now + HOMETOAST_GAP_MS);
		return;
	}
	draw_first(r, alpha, rise);
	if (alpha >= 1.0f && rise <= 0.0f && !g_stands) {
		g_stands = true;
#ifdef ZYPEROS_DESK
		/* For a check: what stands, in the order it came */
		fprintf(stderr, "desk: a toast stands: %s\n", g_q[0].head);
#endif
	}
	wait = songpop_wait(&g_life, now);
	redraw_at(now + (wait ? wait : 16));
}

void hometoast_shot(SDL_Renderer *r)
{
	float k, rise;

	if (!g_n) return;
	if (shot_life(&k, &rise)) draw_first(r, k, rise);
	first_gone();
}

bool hometoast_into(SDL_Renderer *r)
{
	float k, rise;

	if (g_n && g_q[g_n - 1].keep) g_n--;
	if (!g_n || g_q[g_n - 1].picture[0]) return false;
	if (g_n == 1 && g_said && !songpop_at(&g_life, plat_now_ms(), &k, &rise)) return false;
	while (g_n > 1) first_gone();
	draw_first(r, 1.0f, 0.0f);
	first_gone();
	return true;
}
