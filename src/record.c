/* SPDX-License-Identifier: GPL-3.0-only */
/* A screen recording, the launcher's half. See src/record.h. */
#include "record.h"

#include "border_pic.h"
#include "ctl_channel.h"
#include "ds/layout.h"
#include "i18n.h"
#include "menukeys.h"
#include "menukeys_screen.h"
#include "offpanel.h"
#include "platform.h"
#include "portmenu.h"
#include "reccard.h"
#include "corner.h"
#include "recpill.h"
#include "recproto.h"
#include "recsign.h"
#include "recsys.h"
#include "shotname.h"
#include "shots_screen.h"
#include "sysrec_screen.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WORDS_FILE "/tmp/zyperos-rec-words.dtov"
/* The words' line in the pill, in units: the type, the glyphs, and the
 * air between them, and before a comma or a word's own ending */
#define WORDS_H    DS_LINE_META
#define WORDS_TYPE 27
#define WORDS_KEY  32
#define KEY_GAP    DS_REC_KEY_GAP
#define END_GAP    5
#define WORDS_EDGE 4

/* The longest a stop in the game's menu waits for the file to be whole */
#define END_MS 8000

static bool g_refused;
static bool g_own;                    /* Diatom records the game that is up */
static bool g_own_can;                /* RUN named the encoder for it */
static char g_shots[CFG_STR * 4];     /* the game's, for the whole screen's recording */
static int  g_told;                   /* recwhole= as Diatom has it */
static bool g_timed;                  /* ...and recms= from its first picture on */

static int whole_now(void) { return !sysrec_can() ? 0 : sysrec_runs() ? 2 : 1; }

/* `add` onto RUN's keys, whole or not at all */
static void key_on(char *keys, size_t n, const char *add)
{
	const size_t at = strlen(keys);

	if (at + strlen(add) + 2 <= n) snprintf(keys + at, n - at, "%s%s", at ? "\t" : "", add);
}

/* The encoder's path. A card with none (its ZyperOS folder an older one's)
 * records as a handheld with none does */
static bool encoder(char *bin, size_t n)
{
	snprintf(bin, n, "%s/zyrec", P_ROOT);
	return access(bin, X_OK) == 0;
}

record_what record_here(void)
{
	char bin[512];

	if (sysrec_can()) return RECORD_SCREEN;
	return recsys_any() && encoder(bin, sizeof bin) ? RECORD_GAMES : RECORD_NONE;
}

void record_run_keys(const system_cfg *s, const char *shots, char *keys, size_t n)
{
	const recsys on = recsys_of(s->tag);
	char bin[512], add[560];

	g_own = g_own_can = false;
	snprintf(g_shots, sizeof g_shots, "%s", shots);
	g_told = whole_now();
	g_timed = sysrec_ms() > 0;
	if (g_told) {
		snprintf(add, sizeof add, "recwhole=%d\trecms=%ld", g_told, sysrec_ms());
		key_on(keys, n, add);
	}
	if (on == RECSYS_NONE || !encoder(bin, sizeof bin)) return;
	if (on == RECSYS_OFF) snprintf(add, sizeof add, "rec=off");
	else snprintf(add, sizeof add, "rec=%s%s", bin, on == RECSYS_ALL ? "\trecgpu=1" : "");
	g_own_can = on != RECSYS_OFF;
	key_on(keys, n, add);
}

void record_tick(void)
{
	sysrec_poll_over();
	if (whole_now() == g_told && (g_told != 2 || g_timed == (sysrec_ms() > 0))) return;
	g_told = whole_now();
	g_timed = sysrec_ms() > 0;
	plat_resident_line("SETREC\trecwhole=%d\trecms=%ld", g_told, sysrec_ms());
}

/* ---- the pill's words ---------------------------------------------------- */

/* The line laid out from its left end, or measured alone with no `r`; its
 * width, a margin at each end. MENU, held, and the Screenshot's button, then
 * pressed, stand as their glyphs where the words have their two %s. In that
 * order: a game and a port take the button as their own when it comes first,
 * and SELECT held as MENU is SELECT's own hotkey until its hold is done. A
 * space of the words beside a glyph is the gap there. */
static int stop_line(SDL_Renderer *r, TTF_Font *f)
{
	const char *const key[] = { "MENU", hk_key_name(mk_now()->key[MK_SHOT]) };
	const char *p = T(S_HOTKEYS_REC_STOP);
	const int mid = WORDS_H / 2;
	int x = WORDS_EDGE;

	for (size_t k = 0;; k++) {
		const char *at = k < sizeof key / sizeof key[0] ? strstr(p, "%s") : NULL;
		size_t n = at ? (size_t)(at - p) : strlen(p);
		char part[96];

		if (k && *p) x += *p == ' ' ? KEY_GAP : END_GAP;
		while (n && *p == ' ') p++, n--;
		while (n && p[n - 1] == ' ') n--;
		snprintf(part, sizeof part, "%.*s", (int)n, p);
		if (part[0]) {
			if (r) ui_text(r, f, part, x, ui_cap_y(f, mid), -1, UI_TEXT_SOFT);
			x += ui_text_width(f, part);
		}
		if (!at) return x + WORDS_EDGE;
		if (part[0]) x += at[-1] == ' ' ? KEY_GAP : END_GAP;
		if (r) ui_button(r, key[k], x + ui_button_width(key[k], WORDS_KEY) / 2, mid, WORDS_KEY, UI_BUTTON_PLAIN);
		x += ui_button_width(key[k], WORDS_KEY);
		p = at + 2;
	}
}

static int half_line(SDL_Renderer *r, TTF_Font *f)
{
	if (r) ui_text(r, f, T(S_HOTKEYS_REC_HALF), WORDS_EDGE, ui_cap_y(f, WORDS_H / 2), -1, UI_TEXT_SOFT);
	return WORDS_EDGE + ui_text_width(f, T(S_HOTKEYS_REC_HALF)) + WORDS_EDGE;
}

static int hidden_line(SDL_Renderer *r, TTF_Font *f)
{
	if (r) ui_text(r, f, T(S_HOTKEYS_REC_HIDDEN), WORDS_EDGE, ui_cap_y(f, WORDS_H / 2), -1, UI_TEXT_SOFT);
	return WORDS_EDGE + ui_text_width(f, T(S_HOTKEYS_REC_HIDDEN)) + WORDS_EDGE;
}

typedef struct { int (*line)(SDL_Renderer *, TTF_Font *); TTF_Font *f; } words;

static void words_draw(SDL_Renderer *r, void *ctx)
{
	const words *w = ctx;

	w->line(r, w->f);
}

/* On the pill's own color, whole: their edges are then what they are on it,
 * with no alpha to put back */
static SDL_Surface *words_make(SDL_Renderer *r, int (*line)(SDL_Renderer *, TTF_Font *))
{
	words of = { line, ui_face_at(WORDS_TYPE, false) };
	int w;

	if (!of.f) return NULL;
	w = line(NULL, of.f);
	if (w > RECPILL_WORDS_W) {
		fprintf(stderr, "i18n: the recording pill's words are cut: %d units, %d at most\n", w, RECPILL_WORDS_W);
		w = RECPILL_WORDS_W;
	}
	return offpanel(r, w, WORDS_H, theme()->surface, words_draw, &of);
}

SDL_Surface *record_words(SDL_Renderer *r) { return words_make(r, stop_line); }
SDL_Surface *record_words_half(SDL_Renderer *r) { return words_make(r, half_line); }
SDL_Surface *record_words_hidden(SDL_Renderer *r) { return words_make(r, hidden_line); }

/* The pill as a picture, w x h: the caller's to destroy, NULL for none */
static SDL_Texture *pill_pic(SDL_Renderer *r, const recpill_look *l, const SDL_Surface *words, int *w, int *h)
{
	SDL_Surface *s;
	SDL_Texture *t;

	recpill_size(1, l, words ? words->w : 0, w, h);
	if (!(s = SDL_CreateRGBSurfaceWithFormat(0, *w, *h, 32, SDL_PIXELFORMAT_ARGB8888))) return NULL;
	recpill_render(s->pixels, *w, *h, s->pitch / 4, 1, l, words ? words->pixels : NULL, words ? words->w : 0,
	               words ? words->h : 0, theme());
	if ((t = SDL_CreateTextureFromSurface(r, s))) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	SDL_FreeSurface(s);
	return t;
}

static void pill_shot(SDL_Renderer *r, const recpill_look *l, const SDL_Surface *words, bool bar)
{
	int w, h, x, y;
	SDL_Texture *t = pill_pic(r, l, words, &w, &h);

	if (!t) return;
	if (bar) recsign_place(1, w, h, canvas_w, corner_left(), &x, &y);
	else recpill_place(1, w, ZYPEROS_SCREEN_W, 0, false, &x, &y);
	SDL_RenderCopy(r, t, NULL, &(SDL_Rect){ x, y, w, h });
	SDL_DestroyTexture(t);
}

/* The pill drawn last on the tutorial's stage: its words, and its picture as
 * it was then */
static struct {
	SDL_Surface  *words;
	SDL_Texture  *pic;
	recpill_look  look;
	int           w, h, lang, theme;
} g_pill;

void record_pill_free(void)
{
	if (g_pill.words) SDL_FreeSurface(g_pill.words);
	if (g_pill.pic) SDL_DestroyTexture(g_pill.pic);
	memset(&g_pill, 0, sizeof g_pill);
}

void record_pill_draw(SDL_Renderer *r, float right, float y, float k, unsigned ms, float op)
{
	recpill_look l;

	if (g_pill.words && (g_pill.lang != (int)i18n_lang() || g_pill.theme != theme_index())) record_pill_free();
	if (!g_pill.words) {
		g_pill.words = record_words(r);
		g_pill.lang = (int)i18n_lang();
		g_pill.theme = theme_index();
	}
	recpill_at(ms, &l);
	if (!g_pill.pic || l.secs != g_pill.look.secs || l.lit != g_pill.look.lit || l.open != g_pill.look.open) {
		if (g_pill.pic) SDL_DestroyTexture(g_pill.pic);
		g_pill.look = l;
		if (!(g_pill.pic = pill_pic(r, &l, g_pill.words, &g_pill.w, &g_pill.h))) return;
		SDL_SetTextureScaleMode(g_pill.pic, SDL_ScaleModeLinear);
	}
	SDL_SetTextureAlphaMod(g_pill.pic, (Uint8)(op <= 0 ? 0 : op >= 1 ? 255 : op * 255 + 0.5f));
	SDL_RenderCopyF(r, g_pill.pic, NULL,
	                &(SDL_FRect){ right - (float)g_pill.w * k, y, (float)g_pill.w * k, (float)g_pill.h * k });
}

void record_pill_shot(SDL_Renderer *r, unsigned ms, bool bar, int which)
{
	SDL_Surface *words = which == 2 ? record_words_hidden(r) : which ? record_words_half(r) : record_words(r);
	recpill_look l;

	recpill_at(ms, &l);
	l.hidden = which == 2;
	pill_shot(r, &l, words, bar);
	if (words) SDL_FreeSurface(words);
}

int share_shot_parse(const char *s) { return strcmp(s, "tv") ? atoi(s) : RECPILL_TV; }

void record_share_shot(SDL_Renderer *r, int share, bool bar)
{
	pill_shot(r, &(recpill_look){ .share = (uint8_t)share }, NULL, bar);
}

/* ---- over the game ------------------------------------------------------- */

void record_words_port(SDL_Renderer *r)
{
	if (!sysrec_can()) return;
	reccard_ready(r);
	for (int i = 0; i < 3; i++) {
		SDL_Surface *s = i == 2 ? record_words_hidden(r) : i ? record_words_half(r) : record_words(r);

		if (!s || !border_write_dtov(s, plat_flag(i == 2 ? PORT_REC_HIDDEN : i ? PORT_REC_HALF : PORT_REC_WORDS)))
			fprintf(stderr, "record: no words for the pill over a port\n");
		if (s) SDL_FreeSurface(s);
	}
}

/* The pill's words, for the one that Diatom has up */
static void words_send(SDL_Surface *s, bool again)
{
	if (s && border_write_dtov(s, plat_flag(WORDS_FILE))) plat_resident_line("SETREC\tpath=%s%s", plat_flag(WORDS_FILE), again ? "\trecagain=1" : "");
	else fprintf(stderr, "record: no words for the pill\n");
	if (s) SDL_FreeSurface(s);
}

void record_half_over(void)
{
	words_send(record_words_half(plat_renderer()), true);
}

bool record_games(void) { return g_own; }
bool record_games_can(void) { return g_own_can; }
bool record_runs(void) { return g_own || sysrec_runs(); }
void record_game_over(void) { g_own = false; }

/* Over the game, or on the launcher's own screen: the game's menu, or the home
 * once it is over */
static void say(bool over, toast_tone tone, const char *head, const char *body, const char *picture)
{
	if (!over) {
		mk_note(tone, head, body, picture);
		mk_note_follows();
	} else {
		popup_picture(tone, head, body, picture);
	}
}

void record_shared(bool over)
{
	if (!over) uisound_play(DS_SOUND_DENY);
	say(over, TOAST_WARNING, T(S_HOTKEYS_REC_SHARED), T(S_HOTKEYS_REC_SHARED_LINE), NULL);
}

void record_say_failed(void) { say(false, TOAST_FAILED, T(S_HOTKEYS_REC_FAILED), T(S_ALBUM_CHECK_CARD), NULL); }

/* In the game's menu: Diatom answers once the file is whole */
static void stop_paused(void)
{
	char l[1200];

	plat_resident_line("SETREC\tend=1");
	g_own = false;
	if (!plat_resident_sync_line("REC\t", l, sizeof l, END_MS)) {
		fprintf(stderr, "record: Diatom does not say that it ended\n");
		return;
	}
	if (strstr(l, "path=")) record_said(NULL, strstr(l, "end=room") ? "rec-saved-full" : strstr(l, "end=size") ? "rec-saved-big" : "rec-saved",
	                                    strstr(l, "path=") + 5);
	else record_say_failed();
}

void record_stop(void)
{
	if (g_own && g_ctl_game.paused) stop_paused();
	else if (g_own) plat_resident_line("SETREC\tend=1");
	else sysrec_off();
}

bool record_pressed(void)
{
	/* The whole screen's runs until its file is on the card (sysrec_runs) */
	if (!record_runs()) return false;
	fprintf(stderr, "record: the screenshot's button: it ends\n");
	record_stop();
	return true;
}

bool record_said(app *a, const char *key, const char *path)
{
	const char *end = strrchr(key, '-');
	const bool over = !g_ctl_game.paused && strcmp(end ? end : "", "-end") != 0;

	if (!strncmp(key, "rec-", 4)) g_own = false;
	if (!strcmp(key, "rec")) {
		g_own = true;
		words_send(a ? record_words(a->r) : NULL, false);
		return true;
	}
	if (!strcmp(key, "recwhole")) {
		const bool ran = sysrec_runs();

		sysrec_held_over(g_shots[0] ? g_shots : NULL);
		record_tick();
		if (!ran && sysrec_runs()) words_send(a ? record_words(a->r) : NULL, false);
		return true;
	}
	if (!strcmp(key, "recstop")) {
		sysrec_off();
		return true;
	}
	if (!strcmp(key, "recshared")) {
		record_shared(over);
		return true;
	}
	if (!strcmp(key, "norec")) {
		g_refused = true;
		return true;
	}
	if (!strncmp(key, "rec-saved", 9) && path) {
		say(over, key[9] ? TOAST_WARNING : TOAST_PLAIN, T(S_HOTKEYS_REC_SAVED), !strcmp(key + 9, "-full") ? T(S_HOTKEYS_REC_FULL) :
		              !strcmp(key + 9, "-big") ? T(S_HOTKEYS_REC_BIG) : NULL, path);
		/* and Album's group read again once the game ends */
		shots_taken();
		return true;
	}
	/* Not lost, a card that would not take its end: Album makes it whole, and
	 * the home says that it is there (sysrec_kept) */
	if (!strncmp(key, "rec-failed", 10) && path) {
		char part[1200];

		if (recp_part(path, part, sizeof part) && access(part, F_OK) == 0) {
			fprintf(stderr, "record: %s waits for Album\n", part);
			shots_taken();
			say(over, TOAST_WARNING, T(S_HOTKEYS_REC_CUT), T(S_HOTKEYS_REC_CUT_LINE), NULL);
			return true;
		}
	}
	if (!strcmp(key, "rec-failed-full")) {
		say(over, TOAST_FAILED, T(S_HOTKEYS_REC_FAILED), T(S_HOTKEYS_REC_FULL), NULL);
		return true;
	}
	if (!strcmp(key, "rec-failed") || !strcmp(key, "rec-failed-end")) {
		const char *base = path ? strrchr(path, '/') : NULL;
		char name[256];

		snprintf(name, sizeof name, "%s", base ? base + 1 : "");
		if (strlen(name) > SHOT_TAIL_LEN) name[strlen(name) - SHOT_TAIL_LEN] = '\0';
		say(over, TOAST_FAILED, T(S_HOTKEYS_REC_FAILED), *name ? name : T(S_ALBUM_CHECK_CARD), NULL);
		return true;
	}
	return false;
}

bool record_refused(void)
{
	const bool was = g_refused;

	g_refused = false;
	return was;
}
