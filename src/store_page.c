/* SPDX-License-Identifier: GPL-3.0-only */
/* An app's page (DESIGN.md 11.104, 11.105; src/store_screen.h): its icon, its
 * name and one button; then the rest, one column that Down reads on. A is
 * always the one action: Install, then the ring while it downloads, then Open;
 * Update; and what the store's engine says of a try is said in full under
 * the top. The work is zystore's, which goes on when the page is left: this
 * page starts it and draws what its status file says (src/store_run.h). */
#include "store_screen.h"

#include "aout_route.h"
#include "appicon.h"
#include "apps_screen.h"
#include "confirmq.h"
#include "design.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif
#include "device/profile.h"
#include "ds/action.h"
#include "ds/askrow.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "games.h"         /* games_frame: the keys on every screen's foot */
#include "home.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "linebreak.h"
#include "look.h"
#include "panel.h"
#include "sheetdoor.h"
#include "store_art.h"
#include "store_pic.h"
#include "theme.h"
#include "tween.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"   /* idle_due */
#include "zyapp.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- a text read on down the page ---------------------------------------------- */

/* The maker's words (about.txt, news.txt: 16 KB each at most) filled onto
 * lines of the page's width, a paragraph for each of its lines, air over a
 * paragraph that follows an empty line. Laid out a few paragraphs a pass:
 * a long text measured whole would hold the frame it arrives in. */
typedef struct {
	char *src;                 /* a copy, its control characters made spaces */
	size_t at;                 /* how far it is laid out */
	char (*line)[LB_LINE];
	unsigned char *air;        /* half a line of air over this line */
	int n, cap;
	TTF_Font *f;
	int w;
} pg_text;

static void text_free(pg_text *t)
{
	free(t->src);
	free(t->line);
	free(t->air);
	memset(t, 0, sizeof *t);
}

static void text_set(pg_text *t, const char *text)
{
	text_free(t);
	if (!text || !*text) return;
	if (!(t->src = strdup(text))) return;
	for (char *c = t->src; *c; c++)
		if (*c == '\r' || *c == '\t' || ((unsigned char)*c < ' ' && *c != '\n') || *c == 127) *c = ' ';
}

static bool text_done(const pg_text *t)
{
	return !t->src || !t->src[t->at];
}

/* Up to `budget` bytes more of it onto lines `w` wide in `f`; true when
 * lines were added */
static bool text_more(pg_text *t, TTF_Font *f, int w, size_t budget)
{
	static char fill[96][LB_LINE];
	size_t end;
	bool added = false, air = false;

	if (!t->src) return false;
	if (t->f != f || t->w != w) {
		/* another face (the language changed) or another width: again */
		t->n = 0;
		t->at = 0;
		t->f = f;
		t->w = w;
	}
	end = t->at + budget;
	while (t->src[t->at] && t->at < end) {
		char *p = t->src + t->at, *nl = strchr(p, '\n'), keep;
		size_t len = nl ? (size_t)(nl - p) : strlen(p);
		int k, i;

		t->at += len + (nl ? 1 : 0);
		while (len > 0 && p[len - 1] == ' ') len--;
		while (len > 0 && *p == ' ') { p++; len--; }
		if (!len) {
			air = t->n > 0;
			continue;
		}
		keep = p[len];
		p[len] = '\0';
		k = ui_fill_lines(f, p, w, (int)(sizeof fill / sizeof fill[0]), fill);
		p[len] = keep;
		if (k <= 0) continue;
		if (t->n + k > t->cap) {
			int cap = (t->n + k + 63) / 64 * 64;
			char (*line)[LB_LINE] = realloc(t->line, (size_t)cap * sizeof *line);
			unsigned char *a2 = line ? realloc(t->air, (size_t)cap) : NULL;

			if (line) t->line = line;
			if (a2) t->air = a2;
			if (!line || !a2) return added;
			t->cap = cap;
		}
		for (i = 0; i < k; i++) {
			memcpy(t->line[t->n], fill[i], LB_LINE);
			t->air[t->n++] = i == 0 && air;
		}
		air = false;
		added = true;
	}
	return added;
}

static int text_height(const pg_text *t)
{
	int h = 0;

	for (int i = 0; i < t->n; i++) h += DS_APP_TEXT_LINE + (t->air[i] ? DS_APP_TEXT_LINE / 2 : 0);
	return h;
}

/* ---- the page's state ------------------------------------------------------------- */

#define PG_STOPS 64
#define PG_SAY   3

static struct {
	char id[ZYPACK_ID_MAX + 1];
	int stop;
	tween scroll;              /* how far down the page, in units */
	int shot;
	tween strip;               /* the picture strip's step */
	stm_act act_was;           /* what the button said: a change comes back from a press, in quick */
	unsigned act_t0;
	bool tried;                /* a try was started from this page: how it ends is said */
	int again;                 /* ...and how often zystore answered from another record than the page's */
	bool was_working;          /* the ring was up: its end is heard */
	unsigned open_t0, close_t0;
	bool texts;                /* its texts were taken */
	pg_text about, news;
	unsigned long long pack;
	/* What is under the page while it opens and closes: the store's
	 * front, or the shelf */
	void (*under)(app *a);
	unsigned full_at;          /* since when it says that the card has no room; 0 while it does not */
} P;

typedef struct {
	const char *text;
	bool warn;                 /* its lines in warning */
	bool bar;                  /* a problem: System Update's bar in warning beside its lines */
	char lines[6][LB_LINE];
	int n;
} pg_say;

/* Where everything is, down the page from its top (0), and across */
typedef struct {
	const stm_app *ap;
	stm_stage g;
	int x0, x1;                /* the margins */
	int view_top, view_bot;    /* the page's window on the screen */
	/* the top */
	const char *name;
	char sub[ZYPACK_TEXT(ZYPACK_WHAT_CHARS) + ZYPACK_TEXT(ZYPACK_BY_CHARS) + 8];
	bool sub_warn;
	ds_action btn;
	bool has_btn;
	int btn_w;
	char btn_word[64];
	char under[96];
	bool under_warn;
	/* what a state and a try have to say */
	pg_say say[PG_SAY];
	int nsay;
	char say_buf[PG_SAY][STM_MESSAGE + 256];
	/* ...and its picture (src/store_pic.h): the state's thing at the says'
	 * left, or the card over a full bar where there is no room */
	ds_pixel say_art;
	bool say_full, say_bar;
	int say_h, say_text_h;
	/* the facts */
	char fact[4][64];
	/* what it asks for */
	ds_ask_row ask[STM_ASKS];
	char ask_name[STM_ASKS][STORE_ASK_NAME];
	int nask, ask_h[STM_ASKS];
	const char *ask_note;      /* under the rows where The whole card is one: what it means */
	int ask_note_h;
	/* Information */
	const char *info_label[4];
	char info_value[4][2][LB_LINE];
	int info_lines[4], ninfo;
	/* the parts' tops, -1 for a part the page lacks */
	int y_say, y_facts, y_shots, y_text, y_news, y_asks, y_info, total;
	int nshots;
	bool said;
	int stops[PG_STOPS], nstops;
} pg_lay;

static const char *app_name(const stm_app *ap) { return ap->rec ? ap->rec->name : ap->inst->name; }
static const char *app_what(const stm_app *ap) { return ap->rec ? ap->rec->what : ap->inst->what; }
static const char *app_by(const stm_app *ap)   { return ap->rec ? ap->rec->by : ap->inst->by; }

/* The first of the faces `s` fits `room` in; the last when it fits none */
static TTF_Font *fit_face(const char *s, int room, TTF_Font *a, TTF_Font *b)
{
	return ui_text_width(a, s) <= room ? a : b;
}

static bool say_pictured(const pg_lay *L)
{
	return L->say_full || L->say_art != DS_PIXEL_NONE;
}

/* Where a say's words start: after System Update's bar where it has one.
 * On a page with a picture every say starts after the picture, in one
 * column, as the name and the reason of a thing an app asks for stand
 * beside its picture (src/ds/askrow.h). */
static int say_x(const pg_lay *L, bool bar)
{
	if (!say_pictured(L)) return L->x0 + (bar ? DS_SECTION + DS_GRID : 0);
	return L->x0 + (L->say_bar ? DS_SECTION + DS_GRID : 0) + store_pic_row_width() + DS_CONFIRM_ASK_GAP;
}

static void say_add(pg_lay *L, const char *text, bool warn, bool bar)
{
	pg_say *s;

	if (!text || !*text || L->nsay >= PG_SAY) return;
	s = &L->say[L->nsay];
	snprintf(L->say_buf[L->nsay], sizeof L->say_buf[0], "%s", text);
	s->text = L->say_buf[L->nsay++];
	s->warn = warn;
	s->bar = bar;
	s->n = ui_fill_lines(ui_font(UI_F_META), s->text, L->x1 - say_x(L, bar), 6, s->lines);
	if (s->n < 0) s->n = 0;
}

/* An address broken onto lines `w` wide at its slashes and dots: no line of
 * a URL has a space to break at. Two lines at most; a longer one ends cut
 * with the fitter's mark, as a file's name is. */
static int url_lines(TTF_Font *f, const char *url, int w, char lines[2][LB_LINE])
{
	size_t n = strlen(url), cut = n;

	if (ui_text_width(f, url) <= w) {
		snprintf(lines[0], LB_LINE, "%s", url);
		return 1;
	}
	while (cut > 1) {
		char head[LB_LINE];

		do cut--; while (cut > 1 && url[cut - 1] != '/' && url[cut - 1] != '.' && url[cut - 1] != '-');
		snprintf(head, sizeof head, "%.*s", (int)cut, url);
		if (ui_text_width(f, head) <= w) break;
	}
	snprintf(lines[0], LB_LINE, "%.*s", (int)cut, url);
	ui_fit_text(f, url + cut, lines[1], LB_LINE, w);
	return 2;
}

/* The button and the line under it, from what the app is and how far its
 * install has come */
static void lay_button(pg_lay *L)
{
	const stm_app *ap = L->ap;
	const stm_stage *g = &L->g;
	char a[24], b[24];

	L->has_btn = g->act != STM_ACT_NONE;
	L->btn = (ds_action){ DS_ACT_FILL, L->btn_word, 0, 0.0f, false, false };
	L->under[0] = L->btn_word[0] = '\0';
	L->under_warn = false;
	switch (g->act) {
	case STM_ACT_GET:
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_STORE_GET));
		if (ap->rec) store_size((unsigned long long)ap->rec->size, L->under, sizeof L->under);
		break;
	case STM_ACT_UPDATE:
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_STORE_UPDATE));
		if (ap->rec && ap->inst && ap->inst->version[0])
			snprintf(L->under, sizeof L->under, T(S_STORE_TO_VERSION), ap->inst->version, ap->rec->version);
		break;
	case STM_ACT_OPEN:
		L->btn.kind = DS_ACT_QUIET;
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_GAMES_OPEN));
		snprintf(L->under, sizeof L->under, "%s", T(S_STORE_ON_APPS_SHELF));
		break;
	case STM_ACT_BUSY:
		L->btn.kind = DS_ACT_RING;
		L->btn.word = NULL;
		L->btn.percent = g->percent;
		L->btn.fill = g->frac;
		if (g->total > 0) {
			/* "0.9 of 1.8 MB": the unit once, the whole's */
			store_size(g->total, b, sizeof b);
			if (g->total >= 1000ull * 1000) snprintf(a, sizeof a, g->done >= 10ull * 1000 * 1000 ? "%.0f" : "%.1f", (double)g->done / 1e6);
			else snprintf(a, sizeof a, "%llu", (g->done + 500) / 1000);
			snprintf(L->under, sizeof L->under, T(S_UPDATE_OF_SIZE), a, b);
		}
		break;
	case STM_ACT_PAUSED:
		L->btn.kind = DS_ACT_RING;
		L->btn.fill = g->frac;
		L->btn.warn = true;
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_STORE_PAUSED));
		snprintf(L->under, sizeof L->under, "%s", T(S_STORE_WAITS_WIFI));
		L->under_warn = true;
		break;
	case STM_ACT_CHECK:
		L->btn.kind = DS_ACT_RING;
		L->btn.fill = 1.0f;
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_STORE_CHECKING));
		snprintf(L->under, sizeof L->under, "%s", T(S_STORE_CHECKING_FILE));
		break;
	case STM_ACT_INSTALL:
		L->btn.kind = DS_ACT_RING;
		L->btn.fill = 1.0f;
		snprintf(L->btn_word, sizeof L->btn_word, "%s", T(S_UPDATE_INSTALLING));
		snprintf(L->under, sizeof L->under, "%s", T(S_STORE_ALMOST));
		break;
	default:
		break;
	}
	L->btn_w = L->has_btn ? ds_action_width(&L->btn, (L->x1 - L->x0) / 2) : 0;
}

static void lay(app *a, const stm_app *ap, pg_lay *L)
{
	const shelf_frame sf = games_frame();
	const int w = ZYPEROS_SCREEN_W - 2 * DS_MARGIN;
	TTF_Font *fm = ui_font(UI_F_META), *fs = page_font(PAGE_ACTION);
	const char *license = ap->rec ? ap->rec->license : ap->inst->license;
	const char *reason = ap->inst ? ap->inst->state_text : "";
	stm_ask asks[STM_ASKS];
	char buf[256];
	int y, i, n;

	(void)a;
	memset(L, 0, sizeof *L);
	L->ap = ap;
	L->x0 = DS_MARGIN;
	L->x1 = ZYPEROS_SCREEN_W - DS_MARGIN;
	L->view_top = DS_APP_TOP_Y;
	/* over the keys, a more mark's room and the keys' air between them */
	L->view_bot = sf.keys.y - DS_FOOT_GAP - DS_MORE_H - DS_RELATED;
	store_stage(ap, &L->g);
	/* How a try ended is this page's to say only of a try made from it:
	 * the status file keeps the last word for days */
	if (!P.tried) L->g.said = STM_SAID_NONE;
	L->name = app_name(ap);
	lay_button(L);

	/* Under the name: what it is and who made it, or a state that wins */
	if (ap->kind == STM_STOPPED) {
		snprintf(L->sub, sizeof L->sub, "%s", T(S_STORE_STOPPED_BY));
		L->sub_warn = true;
	} else if (ap->kind == STM_BROKEN) {
		snprintf(L->sub, sizeof L->sub, "%s", T(S_APPS_BROKEN));
		L->sub_warn = true;
	} else if (ap->from_card) snprintf(L->sub, sizeof L->sub, "%s", T(S_APPS_FROM_CARD));
	else if (ap->left) snprintf(L->sub, sizeof L->sub, "%s", T(S_APPS_LEFT));
	else snprintf(L->sub, sizeof L->sub, "%s%s%s", app_what(ap), app_what(ap)[0] && app_by(ap)[0] ? " \xc2\xb7 " : "", app_by(ap));

	/* The picture of what there is to say: of how a try ended, which wins,
	 * or of the app's state. A pack from the cable has none: nothing is
	 * wrong with it. */
	L->say_art = DS_PIXEL_NONE;
	switch (L->g.said) {
	case STM_SAID_SPACE:        L->say_full = L->say_bar = true; break;
	case STM_SAID_REFUSED:      L->say_art = DS_PIXEL_TORN; L->say_bar = true; break;
	case STM_SAID_NEEDS_SYSTEM: L->say_art = DS_PIXEL_UPDATE; L->say_bar = true; break;
	case STM_SAID_FAILED:       L->say_art = DS_PIXEL_WORLD; L->say_bar = true; break;
	case STM_SAID_STOPPED:
		if (stq_status(false)->message[0]) {
			L->say_art = DS_PIXEL_STOPPED;
			L->say_bar = true;
		}
		break;
	default: break;
	}
	if (!say_pictured(L)) {
		if (ap->kind == STM_STOPPED) L->say_art = DS_PIXEL_STOPPED;
		else if (ap->kind == STM_BROKEN) L->say_art = DS_PIXEL_TORN;
		else if (!ap->from_card && ap->left) L->say_art = DS_PIXEL_SHUT;
	}
	/* What a try from this page ended at, then what the app's state says */
	switch (L->g.said) {
	case STM_SAID_SPACE: {
		char sz[24];

		store_size(L->g.need, sz, sizeof sz);
		snprintf(buf, sizeof buf, T(S_STORE_SPACE), sz);
		say_add(L, buf, false, true);
		break;
	}
	case STM_SAID_REFUSED:      say_add(L, T(S_STORE_APP_REFUSED), false, true); break;
	case STM_SAID_NEEDS_SYSTEM: say_add(L, T(S_STORE_APP_NEEDS_SYSTEM), false, true); break;
	case STM_SAID_FAILED:       say_add(L, T(S_STORE_APP_FAILED), false, true); break;
	case STM_SAID_STOPPED:      say_add(L, stq_status(false)->message, false, true); break;
	default: break;
	}
	if (ap->kind == STM_STOPPED) {
		say_add(L, reason[0] ? reason : T(S_APPS_STOPPED_WHY), true, false);
		if (ap->safe) {
			snprintf(buf, sizeof buf, T(S_STORE_SAFE_VERSION), ap->rec->version);
			say_add(L, buf, false, false);
		} else if (reason[0]) {
			say_add(L, T(S_STORE_NO_SAFE_VERSION), false, false);
		}
	} else if (ap->kind == STM_BROKEN) {
		say_add(L, T(S_APPS_BROKEN_WHY), false, false);
	} else if (ap->from_card) {
		say_add(L, T(S_STORE_SAY_CARD), true, false);
		say_add(L, T(S_STORE_SAY_CARD_BOX), false, false);
	} else if (ap->left) {
		say_add(L, T(S_STORE_SAY_LEFT), false, false);
	}
	L->said = L->nsay > 0;
	if (!L->said) {
		L->say_art = DS_PIXEL_NONE;
		L->say_full = false;
	}

	/* The four facts: Size, Version, Tested on, Asks for */
	if (ap->rec) store_size((unsigned long long)ap->rec->size, L->fact[0], sizeof L->fact[0]);
	else if (P.pack) store_size(P.pack, L->fact[0], sizeof L->fact[0]);
	snprintf(L->fact[1], sizeof L->fact[1], "%s", ap->rec && !ap->from_card ? ap->rec->version : ap->inst->version);
	{
		const device_profile *p = plat_profile();
		int here = 0, k;

		for (k = 0; ap->rec && k < ap->rec->ntested; k++) here += !strcmp(ap->rec->tested[k], p->id);
		if (!ap->rec || ap->from_card || !ap->rec->ntested) snprintf(L->fact[2], sizeof L->fact[2], "%s", T(S_STORE_NOT_YET));
		else if (here) snprintf(L->fact[2], sizeof L->fact[2], "%s", p->short_name && p->short_name[0] ? p->short_name : p->name);
		else snprintf(L->fact[2], sizeof L->fact[2], TN(S_STORE_TESTED_OTHERS, ap->rec->ntested), ap->rec->ntested);
	}
	n = stm_asks(ap, asks);
	if (n) snprintf(L->fact[3], sizeof L->fact[3], TN(S_STORE_THINGS, n), n);
	else snprintf(L->fact[3], sizeof L->fact[3], "%s", T(S_STORE_NOTHING));

	/* What it asks for, with what a waiting update adds marked */
	L->nask = store_ask_rows(ap, 0, L->ask, L->ask_name, true);
	if (!L->nask) {
		L->ask[0] = (ds_ask_row){ DS_PIXEL_NONE, T(S_APPS_ASKS_NOTHING), NULL, NULL, true };
		L->nask = 1;
		L->ask_h[0] = ds_ask_row_height(&L->ask[0], w, DS_APP_ASK_ROW, 0);
	} else {
		for (i = 0; i < L->nask; i++) L->ask_h[i] = ds_ask_row_height(&L->ask[i], w, DS_APP_ASK_ROW, DS_APP_ASK_ART);
	}
	/* The whole card is the one thing with a sentence of the system's own */
	if (stm_ask_bits(asks, n) & ZYAPP_CARD) {
		L->ask_note = T(S_APPS_ASK_CARD_MEANS);
		L->ask_note_h = ds_ask_note_height(L->ask_note, w);
	}

	/* Information: who made it, its license, its source, where it runs */
	if (app_by(ap)[0]) {
		L->info_label[L->ninfo] = T(S_APPS_MADE_BY);
		ui_fit_text(fm, app_by(ap), L->info_value[L->ninfo][0], LB_LINE, w / 2);
		L->info_lines[L->ninfo++] = 1;
	}
	if (license[0]) {
		L->info_label[L->ninfo] = T(S_APPS_LICENSE);
		ui_fit_text(fm, license, L->info_value[L->ninfo][0], LB_LINE, w / 2);
		L->info_lines[L->ninfo++] = 1;
	}
	if (ap->rec && ap->rec->source[0] && !ap->from_card) {
		const char *src = ap->rec->source;

		if (!strncmp(src, "https://", 8)) src += 8;
		L->info_label[L->ninfo] = T(S_STORE_SOURCE);
		L->info_lines[L->ninfo] = url_lines(fs, src, w - ui_text_width(fm, T(S_STORE_SOURCE)) - DS_SECTION,
		                                    L->info_value[L->ninfo]);
		L->ninfo++;
	}
	if (ap->rec && !ap->from_card) {
		bool stick = false, other = false;

		for (i = 0; i < ap->rec->nneeds; i++) {
			if (!strcmp(ap->rec->needs[i], "stick")) stick = true;
			else other = true;
		}
		/* A need this ZyperOS has no word for is not said as "every" */
		if (!other) {
			L->info_label[L->ninfo] = T(S_STORE_RUNS_ON);
			snprintf(L->info_value[L->ninfo][0], LB_LINE, "%s", T(stick ? S_STORE_RUNS_STICKS : S_STORE_RUNS_EVERY));
			L->info_lines[L->ninfo++] = 1;
		}
	}

	/* Down the page */
	L->nshots = ap->rec && !ap->from_card ? ap->rec->nshots : 0;
	L->y_say = L->y_facts = L->y_shots = L->y_text = L->y_news = L->y_asks = L->y_info = -1;
	y = DS_APP_ICON + DS_SECTION;
	if (L->said) {
		L->y_say = y;
		for (i = 0; i < L->nsay; i++)
			L->say_text_h += L->say[i].n * DS_APP_TEXT_LINE + (i < L->nsay - 1 ? DS_RELATED : 0);
		/* never lower than its picture: one line of words stands in the
		 * picture's middle */
		L->say_h = L->say_text_h;
		if (say_pictured(L) && L->say_h < store_pic_row_height(L->say_full)) L->say_h = store_pic_row_height(L->say_full);
		y += L->say_h + DS_SECTION;
	} else {
		L->y_facts = y;
		y += DS_APP_FACTS_H + DS_SECTION;
	}
	if (L->nshots > 0) {
		L->y_shots = y;
		y += DS_APP_SHOT_H + DS_APP_PART_GAP + DS_GRID * 2;
	}
	L->stops[L->nstops++] = 0;
	{
		const int about = y;

		if (L->said) {
			L->y_facts = y;
			y += DS_APP_FACTS_H + DS_APP_PART_GAP;
		}
		if (P.about.n > 0) {
			L->y_text = y;
			y += text_height(&P.about) + DS_APP_PART_GAP;
		}
		if (P.news.n > 0 && ap->inst) {
			L->y_news = y;
			y += DS_APP_CAP_H + text_height(&P.news) + DS_APP_PART_GAP;
		}
		L->y_asks = y;
		y += DS_APP_CAP_H;
		for (i = 0; i < L->nask; i++) y += L->ask_h[i];
		y += L->ask_note_h + DS_APP_PART_GAP;
		if (L->ninfo) {
			L->y_info = y;
			y += DS_APP_CAP_H;
			for (i = 0; i < L->ninfo; i++) y += DS_APP_INFO_ROW + (L->info_lines[i] - 1) * DS_LINE_SUPPORT;
		}
		L->total = y + DS_GRID;
		/* Its stops: the top; its words at the body's top, under the short
		 * head; then on by app-step to its end */
		{
			const int most = L->total - (L->view_bot - L->view_top);
			const int head = DS_HEADER + DS_GRID + DS_APP_HEAD_H + DS_GRID * 2 - L->view_top;
			int s = about - head;

			if (most > 0) {
				if (s > most) s = most;
				if (s < 1) s = most < DS_APP_STEP ? most : DS_APP_STEP;
				L->stops[L->nstops++] = s;
				while (L->stops[L->nstops - 1] < most && L->nstops < PG_STOPS) {
					s = L->stops[L->nstops - 1] + DS_APP_STEP;
					L->stops[L->nstops++] = s < most ? s : most;
				}
			}
		}
	}
}

/* ---- drawn ------------------------------------------------------------------------- */

/* The ground fading in over `h` from `y`: to it going down, or from it */
static void fade(SDL_Renderer *r, int y, int h, bool to_ground)
{
	const ds_rgb g = theme()->ground;
	const SDL_Color on = { g.r, g.g, g.b, 255 }, off = { g.r, g.g, g.b, 0 };
	const float x1 = (float)ZYPEROS_SCREEN_W;
	const SDL_Vertex v[4] = {
		{ { 0, (float)y }, to_ground ? off : on, { 0, 0 } },      { { x1, (float)y }, to_ground ? off : on, { 0, 0 } },
		{ { x1, (float)(y + h) }, to_ground ? on : off, { 0, 0 } }, { { 0, (float)(y + h) }, to_ground ? on : off, { 0, 0 } },
	};
	const int idx[6] = { 0, 1, 2, 0, 2, 3 };

	SDL_RenderGeometry(r, NULL, v, 4, idx, 6);
}

/* A part between `y` and `y + h` on the screen: clipped to the page's
 * window where it crosses an end of it, drawn free where it is whole in it
 * (so the host's check holds its words to their boxes); false where none of
 * it shows */
static bool part(SDL_Renderer *r, const SDL_Rect *win, int y, int h)
{
	if (y + h <= win->y || y >= win->y + win->h) return false;
	if (y >= win->y && y + h <= win->y + win->h) SDL_RenderSetClipRect(r, NULL);
	else SDL_RenderSetClipRect(r, win);
	return true;
}

static void draw_text(SDL_Renderer *r, const SDL_Rect *win, const pg_text *t, int x, int y)
{
	TTF_Font *f = ui_font(UI_F_META);

	for (int i = 0; i < t->n; i++) {
		if (t->air[i]) y += DS_APP_TEXT_LINE / 2;
		if (part(r, win, y, DS_APP_TEXT_LINE))
			ui_text(r, f, t->line[i], x, ui_cap_y(f, y + DS_APP_TEXT_LINE / 2), -1, UI_TEXT_SOFT);
		y += DS_APP_TEXT_LINE;
	}
}

static void draw_cap(SDL_Renderer *r, const SDL_Rect *win, const char *cap, int x, int y)
{
	TTF_Font *fs = page_font(PAGE_ACTION);

	if (part(r, win, y, DS_APP_CAP_H)) ui_text(r, fs, cap, x, ui_cap_y(fs, y + DS_LINE_SUPPORT / 2), -1, UI_TEXT_DIM);
}

/* The four facts: a rule above and below, four cells with a rule between
 * them, a caption in support over its value in meta */
static void draw_facts(SDL_Renderer *r, const pg_lay *L, int y)
{
	static const str_id CAP[4] = { S_STORE_SIZE, S_ABOUT_VERSION, S_STORE_TESTED_ON, S_STORE_ASKS_FOR };
	TTF_Font *fm = ui_font(UI_F_META), *fs = page_font(PAGE_ACTION);
	const SDL_Color edge = ui_col(theme()->edge, 255);
	const int w = L->x1 - L->x0, cell = w / 4;

	SDL_SetRenderDrawColor(r, edge.r, edge.g, edge.b, 255);
	SDL_RenderFillRect(r, &(SDL_Rect){ L->x0, y, w, DS_RULE });
	SDL_RenderFillRect(r, &(SDL_Rect){ L->x0, y + DS_APP_FACTS_H - DS_RULE, w, DS_RULE });
	for (int i = 0; i < 4; i++) {
		const int x = L->x0 + i * cell + (i ? DS_APP_FACT_PAD : 0), room = cell - (i ? DS_APP_FACT_PAD : 0) - DS_GRID;
		const char *cap = T(CAP[i]);
		char fit[LB_LINE];

		if (i) {
			SDL_SetRenderDrawColor(r, edge.r, edge.g, edge.b, 255);
			SDL_RenderFillRect(r, &(SDL_Rect){ L->x0 + i * cell, y + DS_GRID * 2, DS_RULE, DS_APP_FACTS_H - DS_GRID * 4 });
		}
		ui_text(r, fs, cap, x, ui_cap_y(fs, y + DS_APP_FACTS_H / 2 - DS_LINE_SUPPORT / 2 + 2), -1, UI_TEXT_DIM);
		/* A value is the maker's or a number: in support where meta is
		 * wider than its cell, cut only past that */
		{
			TTF_Font *f = fit_face(L->fact[i], room, fm, fs);

			ui_fit_text(f, L->fact[i], fit, sizeof fit, room);
			ui_text_tabular(r, f, fit, x, ui_cap_y(f, y + DS_APP_FACTS_H / 2 + DS_LINE_META / 2 - 2), -1, UI_TEXT);
		}
	}
}

/* The top: the icon, the name and what is under it, the button and its
 * line. `y`: its top on the screen. */
static void draw_top(app *a, const pg_lay *L, int y, float act_k)
{
	SDL_Renderer *r = a->r;
	TTF_Font *ft = ui_font(UI_F_TITLE), *fg = page_font(PAGE_GAME_TITLE), *fm = ui_font(UI_F_META),
	         *fs = page_font(PAGE_ACTION);
	const int nx = L->x0 + DS_APP_ICON + DS_APP_NAME_GAP;
	const int bh = DS_MENU_ROW, by = y + (DS_APP_ICON - bh - DS_LINE_SUPPORT) / 2;
	const int room = (L->has_btn ? L->x1 - L->btn_w - DS_SECTION : L->x1) - nx;
	TTF_Font *f = ui_text_width(ft, L->name) <= room ? ft : fg;

	store_icon_draw(a, L->ap, (SDL_Rect){ L->x0, y, DS_APP_ICON, DS_APP_ICON });
	if (ui_text_width(f, L->name) > room) {
		ui_text_marquee(r, f, L->name, nx, ui_cap_y(f, y + DS_GRID * 6 + 2), room, title_phase(a), UI_TEXT);
		redraw_now();
	} else {
		ui_text(r, f, L->name, nx, ui_cap_y(f, y + DS_GRID * 6 + 2), -1, UI_TEXT);
	}
	{
		/* The maker's words are fitted; a state of the launcher's own is
		 * set in support where meta is wider than its room */
		TTF_Font *sf = fit_face(L->sub, room, fm, fs);
		char fit[LB_LINE];

		ui_fit_text(sf, L->sub, fit, sizeof fit, room);
		ui_text(r, sf, fit, nx, ui_cap_y(sf, y + DS_GRID * 14 - 2), -1,
		        L->sub_warn ? ui_col(theme()->warning, 255) : UI_TEXT_DIM);
	}
	if (L->has_btn) {
		const SDL_Rect q = { L->x1 - L->btn_w, by, L->btn_w, bh };

		ds_action_draw(r, &L->btn, q, act_k);
		if (L->under[0])
			ui_text_tabular(r, fs, L->under, q.x + q.w / 2, ui_cap_y(fs, by + bh + DS_ACTION_UNDER), 0,
			                L->under_warn ? ui_col(theme()->warning, 255) : UI_TEXT_DIM);
	}
}

/* The short head a scrolled page keeps: the icon small, the name in
 * game-title and the button small, on the ground with a rule under it */
static void draw_head(app *a, const pg_lay *L, float k, float act_k)
{
	SDL_Renderer *r = a->r;
	TTF_Font *fg = page_font(PAGE_GAME_TITLE);
	const ds_rgb g = theme()->ground;
	const int y = DS_HEADER + DS_GRID, mid = y + DS_APP_HEAD_H / 2;
	ds_action small = L->btn;
	int bw, nx = L->x0 + DS_APP_HEAD_ICON + DS_GRID * 2 + DS_RELATED / 2, room;
	char fit[LB_LINE];
	Uint8 al = (Uint8)(255 * k);

	SDL_SetRenderDrawColor(r, g.r, g.g, g.b, al);
	SDL_RenderFillRect(r, &(SDL_Rect){ 0, y, ZYPEROS_SCREEN_W, DS_APP_HEAD_H });
	if (k < 1.0f) return;
	{
		const SDL_Color edge = ui_col(theme()->edge, 255);

		SDL_SetRenderDrawColor(r, edge.r, edge.g, edge.b, 255);
		SDL_RenderFillRect(r, &(SDL_Rect){ L->x0, y + DS_APP_HEAD_H - DS_RULE, L->x1 - L->x0, DS_RULE });
	}
	store_icon_draw(a, L->ap, (SDL_Rect){ L->x0, mid - DS_APP_HEAD_ICON / 2, DS_APP_HEAD_ICON, DS_APP_HEAD_ICON });
	small.small = true;
	bw = L->has_btn ? ds_action_width(&small, (L->x1 - L->x0) / 2) : 0;
	room = (bw ? L->x1 - bw - DS_SECTION : L->x1) - nx;
	ui_fit_text(fg, L->name, fit, sizeof fit, room);
	ui_text(r, fg, fit, nx, ui_cap_y(fg, mid), -1, UI_TEXT);
	if (bw)
		ds_action_draw(r, &small, (SDL_Rect){ L->x1 - bw, mid - DS_ACTION_SMALL_H / 2, bw, DS_ACTION_SMALL_H }, act_k);
}

static void draw_page(app *a, const stm_app *ap, unsigned now)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	TTF_Font *fm = ui_font(UI_F_META), *fs = page_font(PAGE_ACTION);
	static pg_lay L;
	SDL_Rect win;
	key_hint foot[4];
	float scroll, strip, act_k = 1.0f;
	int top, y, i, nf = 0;
	bool scrolled, more, installed, busy;

	lay(a, ap, &L);
	if (P.stop >= L.nstops) P.stop = L.nstops - 1;
	if (P.stop < 0) P.stop = 0;
	tween_to(&P.scroll, (float)L.stops[P.stop], DS_MS_MOVE, now);
	scroll = tween_at(&P.scroll, now);
	if (P.shot > L.nshots - 1) P.shot = L.nshots > 0 ? L.nshots - 1 : 0;
	tween_to(&P.strip, (float)P.shot, DS_MS_MOVE, now);
	strip = tween_at(&P.strip, now);
	if (tween_moving(&P.scroll, now) || tween_moving(&P.strip, now)) redraw_now();
	/* The button changed what it says: pressed in and back, in quick */
	if (L.g.act != P.act_was) {
		/* a ring's own steps are no change of the button */
		if (!(L.g.act >= STM_ACT_BUSY && P.act_was >= STM_ACT_BUSY)) P.act_t0 = now ? now : 1;
		P.act_was = L.g.act;
	}
	if (P.act_t0 && now - P.act_t0 < DS_MS_QUICK) {
		act_k = ds_out((float)(now - P.act_t0) / (float)DS_MS_QUICK);
		redraw_now();
	}
	scrolled = scroll > 0.5f;
	more = P.stop < L.nstops - 1;
	installed = ap->inst != NULL;
	busy = L.g.act >= STM_ACT_BUSY;

	draw_background(a);
	draw_status(a);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The page's window: under the status corner, or under the short head
	 * once it is scrolled, down to the more mark's room over the keys */
	win = (SDL_Rect){ 0, DS_HEADER + DS_GRID, ZYPEROS_SCREEN_W, L.view_bot - (DS_HEADER + DS_GRID) };
	if (scrolled) {
		win.y += DS_APP_HEAD_H;
		win.h -= DS_APP_HEAD_H;
	}
	top = L.view_top - (int)lroundf(scroll);

	if (part(r, &win, top, DS_APP_ICON)) draw_top(a, &L, top, act_k);
	if (!L.say_full) P.full_at = 0;
	else if (!P.full_at) P.full_at = now | 1;
	if (L.y_say >= 0) {
		y = top + L.y_say;
		if (say_pictured(&L) && part(r, &win, y, L.say_h)) {
			const unsigned t = L.say_full && now > P.full_at ? now - P.full_at : 0;

			store_pic_row_draw(r, L.say_art, L.say_full, L.x0 + (L.say_bar ? DS_SECTION + DS_GRID : 0), y + L.say_h / 2, t);
			if (L.say_full) redraw_at(plat_now_ms() + store_pic_full_next(t));
		}
		y += (L.say_h - L.say_text_h) / 2;
		for (i = 0; i < L.nsay; i++) {
			const pg_say *s = &L.say[i];
			const int h = s->n * DS_APP_TEXT_LINE, x = say_x(&L, s->bar);

			if (part(r, &win, y, h)) {
				if (s->bar)
					ui_round_rect(r, &(SDL_Rect){ L.x0, y + DS_RELATED, DS_GRID, h - 2 * DS_RELATED }, DS_GRID / 2,
					              ui_col(theme()->warning, 255));
				if (s->n > 1) ui_fit_drawn(s->text);    /* drawn in lines, said whole to the host's check */
				for (int k = 0; k < s->n; k++)
					ui_text(r, fm, s->lines[k], x, ui_cap_y(fm, y + k * DS_APP_TEXT_LINE + DS_APP_TEXT_LINE / 2), -1,
					        s->warn ? ui_col(theme()->warning, 255) : s->bar ? UI_TEXT : UI_TEXT_SOFT);
			}
			y += h + DS_RELATED;
		}
	}
	if (L.y_facts >= 0 && part(r, &win, top + L.y_facts, DS_APP_FACTS_H)) draw_facts(r, &L, top + L.y_facts);
	/* Its pictures, each 4:3 with the hairline every item has inside its
	 * edge, the first at the left margin: Left and Right step the strip */
	if (L.y_shots >= 0 && part(r, &win, top + L.y_shots, DS_APP_SHOT_H)) {
		const int step = DS_APP_SHOT_W + DS_APP_SHOT_GAP;

		y = top + L.y_shots;
		for (i = 0; i < L.nshots; i++) {
			SDL_Rect q = { L.x0 + i * step - (int)lroundf(strip * step), y, DS_APP_SHOT_W, DS_APP_SHOT_H };
			SDL_Texture *t;

			if (q.x + q.w <= 0 || q.x >= ZYPEROS_SCREEN_W) continue;
			t = store_shot(a, ap, i + 1, q.w, q.h);
			if (t) SDL_RenderCopy(r, t, NULL, &q);
			else store_plate(r, q, DS_RADIUS_CARD);
			ds_focus_hairline(r, (SDL_FRect){ (float)q.x, (float)q.y, (float)q.w, (float)q.h },
			                  look_square() ? 0 : DS_RADIUS_CARD);
		}
	}
	if (L.y_text >= 0) draw_text(r, &win, &P.about, L.x0, top + L.y_text);
	if (L.y_news >= 0) {
		char cap[96];

		snprintf(cap, sizeof cap, T(S_STORE_NEW_IN), ap->inst ? ap->inst->version : "");
		draw_cap(r, &win, cap, L.x0, top + L.y_news);
		draw_text(r, &win, &P.news, L.x0, top + L.y_news + DS_APP_CAP_H);
	}
	if (L.y_asks >= 0) {
		const bool none = L.ask[0].soft;

		y = top + L.y_asks;
		draw_cap(r, &win, T(S_STORE_IT_ASKS_FOR), L.x0, y);
		y += DS_APP_CAP_H;
		for (i = 0; i < L.nask; i++) {
			if (part(r, &win, y, L.ask_h[i]))
				ds_ask_row_draw(r, &L.ask[i], L.x0, y, L.x1 - L.x0, DS_APP_ASK_ROW, none ? 0 : DS_APP_ASK_ART);
			y += L.ask_h[i];
		}
		if (L.ask_note_h && part(r, &win, y, L.ask_note_h)) ds_ask_note_draw(r, L.ask_note, L.x0, y, L.x1 - L.x0);
	}
	if (L.y_info >= 0) {
		y = top + L.y_info;
		draw_cap(r, &win, T(S_STORE_INFORMATION), L.x0, y);
		y += DS_APP_CAP_H;
		for (i = 0; i < L.ninfo; i++) {
			const int h = DS_APP_INFO_ROW + (L.info_lines[i] - 1) * DS_LINE_SUPPORT;

			if (part(r, &win, y, h)) {
				ui_text(r, fm, L.info_label[i], L.x0, ui_cap_y(fm, y + DS_APP_INFO_ROW / 2), -1, UI_TEXT_DIM);
				if (L.info_lines[i] == 1 && L.info_label[i] != T(S_STORE_SOURCE)) {
					ui_text(r, fm, L.info_value[i][0], L.x1, ui_cap_y(fm, y + DS_APP_INFO_ROW / 2), 1, UI_TEXT);
				} else {
					for (int k = 0; k < L.info_lines[i]; k++)
						ui_text(r, fs, L.info_value[i][k], L.x1, ui_cap_y(fs, y + DS_APP_INFO_ROW / 2 + k * DS_LINE_SUPPORT), 1, UI_TEXT);
				}
			}
			y += h;
		}
	}
	SDL_RenderSetClipRect(r, NULL);

	/* Off the top, the short head stays over the page, and the page fades
	 * to the ground under it; and over the keys while there is more */
	if (scrolled) {
		float k = scroll / (float)DS_GRID / 4.0f;

		draw_head(a, &L, k > 1.0f ? 1.0f : k, act_k);
		fade(r, DS_HEADER + DS_GRID + DS_APP_HEAD_H, DS_APP_FADE, false);
	}
	if (more) {
		fade(r, L.view_bot - DS_APP_FADE, DS_APP_FADE, true);
		ds_more(r, ZYPEROS_SCREEN_W / 2.0f, (float)(L.view_bot + DS_RELATED), false, UI_TEXT_DIM);
	}

	/* The keys: B Back; Left/Right Pictures at the top; X Details on an app
	 * that is on the card (Favorite, Open while an update waits, Remove
	 * App). While it downloads, B. */
	foot[nf++] = (key_hint){ "B", T(S_GAMES_BACK) };
	if (!busy) {
		if (!scrolled && L.nshots > 1) foot[nf++] = (key_hint){ KEYHINT_LEFT_RIGHT, T(S_STORE_KEY_PICTURES) };
		if (installed) foot[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	}
	keyhints_draw(r, foot, nf, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD, true, 255);
#ifdef ZYPEROS_DESK
	{
		/* tools/desk's `state`: the app as the screen, the button's word
		 * (the percent while it downloads) under the cursor */
		char screen[64], word[80];

		snprintf(screen, sizeof screen, "app %s", ap->id);
		if (L.g.act == STM_ACT_BUSY) snprintf(word, sizeof word, "%d%%", L.g.percent);
		else snprintf(word, sizeof word, "%s", L.has_btn ? L.btn_word : "");
		desk_note_focus(screen, P.stop, word);
	}
#endif
}

/* The page as a question's backdrop, and while it opens and closes */
static void page_backdrop(app *a, void *ctx, float k)
{
	const stm_set *set = store_set();
	int at = stm_set_find(set, P.id);

	(void)ctx;
	if (at >= 0) draw_page(a, &set->app[at], anim_now());
	else draw_background(a);
	ui_scrim_k(a->r, 0, k);
}

static const menu_style *page_over(void)
{
	static menu_style st;

	st.backdrop = page_backdrop;
	return &st;
}

/* ---- a yes (11.105) ------------------------------------------------------------------ */

/* The page as it is now, by its id: for the frames a wait draws */
static void page_now(app *a)
{
	const stm_set *set = store_set();
	int at = stm_set_find(set, P.id);

	if (at >= 0) draw_page(a, &set->app[at], anim_now());
	else draw_background(a);
}

/* A question's rows as the panel draws them, from the question's own copy
 * of their words: these, and no others, are what a yes is given to */
static int question_rows(const stm_question *q, ds_ask_row rows[STM_ASKS], char names[STM_ASKS][STORE_ASK_NAME])
{
	for (int i = 0; i < q->n; i++) {
		const stm_qrow *r = &q->row[i];

		store_ask_name(r->bit, r->folder, names[i]);
		rows[i] = (ds_ask_row){ store_ask_art(r->bit), names[i], r->reason, NULL, false };
	}
	return q->n;
}

/* The sentence under a question's rows: what a yes to The whole card means,
 * where that is one of them */
static const char *question_note(const stm_question *q)
{
	return q->card ? T(S_APPS_ASK_CARD_MEANS) : NULL;
}

typedef enum {
	YES_NO,        /* the player said no, or left */
	YES_GIVEN,     /* a consent, for exactly the rows that were up */
	YES_OTHER,     /* the question cannot be made from the list's record: nothing was asked, nothing given */
} yes_result;

/* The one place a yes is asked and given, for Install App and Update App
 * both. `more` 0 is an install; else what zystore said a waiting version
 * adds (its status 6), from its record of build `build`.
 *
 * The question is made from the app's record in the kept list as the card
 * has it now (read again where its file changed since), by the one rule of
 * src/store_model.h: its rows, and a consent that is the bits of those
 * rows, the record's build and its card folder. Nothing but that consent
 * leaves here, and zystore is told all three (--allow, --build, --folder).
 * A status that names a thing the record has no row for, or another build,
 * makes no question (YES_OTHER). A list that changed while the question
 * was up makes the question again, from the new record. An app that asks
 * for nothing is a yes with no question and no word.
 *
 * Everything the question shows is its own copy: the list may be read
 * again under it, and no pointer into the list or the set is held across
 * the frames it runs. */
static yes_result yes_ask(app *a, unsigned more, long build, stm_consent *c)
{
	for (int round = 0; round < 3 && a->running; round++) {
		ds_ask_row rows[STM_ASKS];
		char names[STM_ASKS][STORE_ASK_NAME], text[512];
		const stm_set *set;
		stm_question q;
		int at, n, answer;

		if (store_list_stale()) store_list_reload(a, page_now);
		set = store_set();
		at = stm_set_find(set, P.id);
		if (at < 0 || !stm_question_of(&set->app[at], more, build, &q)) return YES_OTHER;
		n = question_rows(&q, rows, names);
		if (!n) {
			*c = q.consent;
			return YES_GIVEN;
		}
		if (more) cq_text(CQ_APP_UPDATE, text, sizeof text, q.name, q.version, q.had);
		else cq_text(CQ_APP_INSTALL, text, sizeof text, q.name);
		answer = confirm_ask_rows(a, more ? CQ_APP_UPDATE : CQ_APP_INSTALL, text, rows, n, question_note(&q),
		                          page_over(), NULL);
		if (answer != CQ_RIGHT || !a->running) return YES_NO;
		/* The list is another since the rows went up: what was seen is
		 * not what would be granted. Asked again, from the new record. */
		if (store_list_stale()) continue;
		*c = q.consent;
		return YES_GIVEN;
	}
	return YES_NO;
}

/* ---- the keys ---------------------------------------------------------------------- */

/* The page's app as the set has it now, or NULL: looked up again after
 * anything that ran frames */
static const stm_app *page_app(void)
{
	const stm_set *set = store_set();
	int at = stm_set_find(set, P.id);

	return at >= 0 ? &set->app[at] : NULL;
}

/* An update is asked of zystore first with no word, naming the record the
 * page shows: it installs by itself where the new version asks for nothing
 * new, and answers with what it adds where it does (status 6) */
static void update_first(app *a)
{
	const stm_app *ap;
	stm_consent c;

	if (store_list_stale()) store_list_reload(a, page_now);
	if (!(ap = page_app()) || !ap->rec) return;
	stm_consent_none(ap->rec, &c);
	P.tried = true;
	stq_ask(STM_CMD_UPDATE, P.id, &c);
}

static void install_ask(app *a)
{
	stm_consent c;

	switch (yes_ask(a, 0, 0, &c)) {
	case YES_GIVEN:
		P.tried = true;
		stq_ask(STM_CMD_INSTALL, P.id, &c);
		break;
	case YES_OTHER:
		uisound_play(DS_SOUND_DENY);
		fprintf(stderr, "store: %s: the list has no record to ask from; nothing installed\n", P.id);
		break;
	default:
		break;
	}
}

/* zystore ended a try from this page at what the app asks for (status 6):
 * an update whose new version adds something, or a yes that was for a
 * record the list no longer has (store/store.h, --build). The question is
 * put from the record as the list has it now; where zystore's answer is
 * not about that record, the list is read again and zystore asked again,
 * twice at most, and then nothing is granted. */
static void asks_ended(app *a, stm_cmd cmd, const stm_status *st)
{
	stm_consent c;
	yes_result r = YES_OTHER;

	if (cmd == STM_CMD_UPDATE && st->more) r = yes_ask(a, st->more, st->build, &c);
	if (r == YES_GIVEN) {
		stq_ask(STM_CMD_UPDATE, P.id, &c);
		return;
	}
	if (r == YES_NO) {
		P.tried = false;
		return;
	}
	if (P.again++ >= 2) {
		uisound_play(DS_SOUND_DENY);
		fprintf(stderr, "store: %s: zystore's answer is not about the record the list has; nothing granted\n", P.id);
		P.tried = false;
		return;
	}
	fprintf(stderr, "store: %s: zystore answered from another record: the list read again\n", P.id);
	store_list_reload(a, page_now);
	if (cmd == STM_CMD_UPDATE) update_first(a);
	else install_ask(a);
}

/* A: the one action. `act`: what the button says. */
static void act(app *a, stm_act what)
{
	const stm_app *ap;

	P.again = 0;
	switch (what) {
	case STM_ACT_PAUSED: {
		/* It goes on by itself; A asks now, over a phone's data too. With
		 * the consent it was started with, where that still holds for the
		 * record as the list has it now; else that consent is dropped,
		 * and A is what the button then says, the question put again. */
		stm_consent c;
		stm_cmd cmd;

		uisound_play(DS_SOUND_ACCEPT);
		if (store_list_stale()) store_list_reload(a, page_now);
		ap = page_app();
		if (ap && stq_waiting(P.id, &cmd, &c) && stm_consent_holds(&c, ap->rec)) {
			P.tried = true;
			stq_ask(cmd, P.id, &c);
			break;
		}
		stq_wait_drop(P.id);
		if (!(ap = page_app())) break;
		if (ap->inst) update_first(a);
		else install_ask(a);
		break;
	}
	case STM_ACT_GET:
		uisound_play(DS_SOUND_ACCEPT);
		install_ask(a);
		break;
	case STM_ACT_UPDATE:
		uisound_play(DS_SOUND_ACCEPT);
		update_first(a);
		break;
	case STM_ACT_OPEN:
		apps_open_id(a, P.id);
		break;
	default:
		uisound_play(DS_SOUND_DENY);
		break;
	}
}

static void texts_follow(const stm_app *ap)
{
	const char *about = NULL, *news = NULL;
	unsigned long long pack = 0;

	if (!ap->inst) {
		/* Not on the card: the list's one line is every word of it there is */
		if (!P.texts) {
			text_set(&P.about, ap->rec ? ap->rec->line : "");
			text_free(&P.news);
			P.pack = 0;
			P.texts = true;
		}
		return;
	}
	if (!store_texts(ap->id, &about, &news, &pack)) {
		P.texts = false;
		return;
	}
	if (P.texts) return;
	P.texts = true;
	text_set(&P.about, about && *about ? about : ap->rec ? ap->rec->line : "");
	text_set(&P.news, news);
	P.pack = pack;
}

/* The page begun for `id`: at its top, nothing tried from it yet */
static void page_reset(const char *id)
{
	void (*under)(app *a) = P.under;

	text_free(&P.about);
	text_free(&P.news);
	memset(&P, 0, sizeof P);
	P.under = under;
	snprintf(P.id, sizeof P.id, "%s", id);
	tween_snap(&P.scroll, 0);
	tween_snap(&P.strip, 0);
}

/* How the last page was left: MENU closes the store with it */
static bool g_left_by_menu;

bool store_page_left_by_menu(void)
{
	return g_left_by_menu;
}

void store_page_run(app *a, const char *id, bool update)
{
	bool closing = false, first = true;
	unsigned reads = 0;
	pace pc;
	int at;

	g_left_by_menu = false;
	page_reset(id);
	P.open_t0 = anim_now() | 1;
	{
		/* How an install ended while no page was up is not this page's news */
		stm_cmd cmd;
		char eid[ZYPACK_ID_MAX + 1];
		stm_status st;

		stq_take_end(&cmd, eid, sizeof eid, &st);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	pace_init(&pc, plat_now_ms());
	while (!want_quit && a->running) {
		const stm_set *set;
		const stm_app *ap;
		stm_stage g;
		unsigned now;

		if (store_pump(a)) redraw_now();
		set = store_set();
		at = stm_set_find(set, P.id);
		if (at < 0) break;              /* removed, and the list has none of it */
		ap = &set->app[at];
		/* Its pictures, and again after a look for the list ended: a new
		 * one, or a network that came */
		if (first || reads != store_reads()) {
			reads = store_reads();
			store_art_want(&ap, 1);
		}
		if (first) {
			first = false;
			/* Stopped App's Update led here: the safe version, now */
			if (update && ap->kind == STM_STOPPED && ap->safe) {
				update_first(a);
				redraw_now();
				continue;       /* it may have read the list again: looked up again */
			}
		}
		texts_follow(ap);
		if (text_more(&P.about, ui_font(UI_F_META), ZYPEROS_SCREEN_W - 2 * DS_MARGIN, 1200)) redraw_now();
		if (text_done(&P.about) && text_more(&P.news, ui_font(UI_F_META), ZYPEROS_SCREEN_W - 2 * DS_MARGIN, 1200))
			redraw_now();
		store_stage(ap, &g);

		/* A try's end. Done: the reward once, and the button says Open.
		 * At what it asks for (status 6): the question, by the one rule. */
		{
			stm_cmd cmd;
			char eid[ZYPACK_ID_MAX + 1];
			stm_status st;

			if (stq_take_end(&cmd, eid, sizeof eid, &st) && !strcmp(eid, P.id)) {
				if (st.state == STM_ST_DONE) {
					uisound_play(DS_SOUND_REWARD);
					P.tried = false;
				} else if (st.state == STM_ST_ASKS && P.tried) {
					/* frames run in it, and the list may be read again:
					 * the app is looked up again on the next pass */
					asks_ended(a, cmd, &st);
					redraw_now();
					plat_input_flush();
					memset(&a->in, 0, sizeof a->in);
					continue;
				} else if (st.state != STM_ST_OFFLINE && st.state != STM_ST_PAUSED) {
					uisound_play(DS_SOUND_DENY);
				}
			}
		}

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		{
			const select_end end = page_select(a, NULL);

			if (end == SELECT_RESUME) { g_left_by_menu = true; break; }    /* the shelf is wanted (sheet_shelf) */
			if (end || select_waits()) redraw_now();   /* the frame it keeps is drawn now */
		}
		if (!a->running) break;             /* POWER there */
		levels_keys(&a->in, BOOST_HIDE);
		now = anim_now();
		if (closing) {
			if (now - P.close_t0 >= DS_MS_EXIT) break;
		} else if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			closing = true;
			P.close_t0 = now;
			g_left_by_menu = a->in.pressed[IN_MENU] && !a->in.pressed[IN_BACK];
		} else if (a->in.pressed[IN_ACCEPT]) {
			/* a question may run in it and the list be read again: `ap`
			 * is not touched after, and looked up again on the next pass */
			act(a, g.act);
			if (!a->running) break;
			redraw_now();
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			continue;
		} else if (a->in.pressed[IN_X]) {
			/* Details, on an app that is on the card: Favorite, Open while an
			 * update waits (the version on the card still opens), Remove
			 * App. An app that is not installed has nothing more, and
			 * none while it downloads. */
			if (ap->inst && g.act < STM_ACT_BUSY) {
				const apps_more_did did = apps_more_over(a, P.id, ap->kind == STM_UPDATE && g.act == STM_ACT_UPDATE,
				                                         page_over());

				if (!a->running) break;
				if (did == APPS_MORE_OPEN) {
					apps_open_id(a, P.id);
					if (!a->running) break;
					redraw_now();
					continue;       /* what it could not start said so over the shelf */
				}
				if (did == APPS_MORE_REMOVED) store_apps_changed(a);
				/* Off the card, its page closes: its row says the rest */
				if (did == APPS_MORE_REMOVED) break;
				redraw_now();
				plat_input_flush();
				memset(&a->in, 0, sizeof a->in);
				continue;
			}
			uisound_play(DS_SOUND_DENY);
		} else if (a->in.pressed[IN_Y]) {
			/* Remove App is in Details: Y has nothing here */
			uisound_play(DS_SOUND_DENY);
		} else {
			static pg_lay K;
			const bool up = in_repeat(&a->in, IN_UP), down = !up && in_repeat(&a->in, IN_DOWN);
			const bool left = in_repeat(&a->in, IN_LEFT), right = !left && in_repeat(&a->in, IN_RIGHT);

			if (up || down || left || right) lay(a, ap, &K);
			/* Up and Down move the page between its stops, and stop at the
			 * ends with the edge sound */
			if (up || down) {
				int to = P.stop + (down ? 1 : -1);

				if (to < 0) to = 0;
				if (to > K.nstops - 1) to = K.nstops - 1;
				step_sound(a, up ? IN_UP : IN_DOWN, P.stop, to);
				P.stop = to;
			} else if (left || right) {
				/* Left and Right step the pictures by one, at the top */
				int most = K.nshots - 1, to = P.shot + (right ? 1 : -1);

				if (P.stop != 0 || K.nshots < 2) to = P.shot;
				if (to < 0) to = 0;
				if (to > most) to = most < 0 ? 0 : most;
				step_sound(a, left ? IN_LEFT : IN_RIGHT, P.shot, to);
				P.shot = to;
			}
		}

		tick_tint(a);
		tick_theme(a);
		/* Opening and closing, every frame; then what its button says, with
		 * how far a download is, and what moves asks for its own */
		if (closing || (P.under && now - P.open_t0 < DS_MS_MOVE)) redraw_now();
		if (!store_draws(a, &pc, pace_int(pace_int(store_key(), (int)g.act), g.percent))) continue;
		{
			/* It opens from 97% and clear in move, and closes in exit */
			float k = closing ? 1.0f - (float)(now - P.close_t0) / (float)DS_MS_EXIT
			                  : (float)(now - P.open_t0) / (float)DS_MS_MOVE;

			if (k >= 1.0f || !P.under) {
				draw_page(a, ap, now);
			} else {
				const SDL_Rect whole = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
				mm_pose pose;

				if (k < 0.0f) k = 0.0f;
				k = closing ? k : ds_out(k);
				pose = (mm_pose){ 0.97f + 0.03f * k, k };
				P.under(a);
				if (panel_pass_begin(a)) {
					draw_page(a, ap, now);
					panel_pass_end(a, &whole, pose);
				} else {
					draw_page(a, ap, now);
				}
				redraw_now();
			}
		}
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	text_free(&P.about);
	text_free(&P.news);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

void store_page_under(void (*under)(app *a))
{
	P.under = under;
}

/* ---- host shots ---------------------------------------------------------------------- */

void store_page_preview(app *a, const char *id, const char *what)
{
	const stm_set *set;
	const stm_app *ap;
	const unsigned now = anim_now();
	int at, stop = what && *what >= '0' && *what <= '9' ? atoi(what) : 0;

	stq_shot_mode();
	store_begin(a);
	for (int i = 0; i < 64; i++) store_pump(a);
	set = store_set();
	if ((at = stm_set_find(set, id)) < 0) {
		fprintf(stderr, "--app-page: the store has no app called %s\n", id);
		return;
	}
	ap = &set->app[at];
	page_reset(id);
	/* as a try from this page left it: what the status file says is said */
	P.tried = true;
	texts_follow(ap);
	for (int i = 0; i < 64; i++) store_pump(a);
	/* looked up again after anything that pumps: the set may be another */
	if (!(ap = page_app())) return;
	texts_follow(ap);
	text_more(&P.about, ui_font(UI_F_META), ZYPEROS_SCREEN_W - 2 * DS_MARGIN, ZYAPP_TEXT_MAX);
	text_more(&P.news, ui_font(UI_F_META), ZYPEROS_SCREEN_W - 2 * DS_MARGIN, ZYAPP_TEXT_MAX);
	{
		stm_stage g;

		store_stage(ap, &g);
		P.act_was = g.act;
	}
	P.stop = stop;
	draw_page(a, ap, now);
	tween_snap(&P.scroll, tween_at(&P.scroll, now + DS_MS_MOVE * 2));
	/* twice: the first pass asks for the pictures it draws */
	for (int i = 0; i < 64; i++) store_pump(a);
	if (!(ap = page_app())) return;
	{
		static pg_lay K;

		lay(a, ap, &K);
		if (P.stop >= K.nstops) P.stop = K.nstops - 1;
		tween_snap(&P.scroll, (float)K.stops[P.stop]);
	}
	/* The bar of a card with no room as it stands once it is full */
	if (P.full_at) P.full_at = now - 1200;
	draw_page(a, ap, now);
	if (!what) return;
	if (!strcmp(what, "x")) {
		/* Details over it, as X opens it on an app that is on the card */
		stm_stage g;

		store_stage(ap, &g);
		if (ap->inst) apps_more_over_preview(a, P.id, ap->kind == STM_UPDATE && g.act == STM_ACT_UPDATE);
		return;
	}
	if (!strcmp(what, "ask") || !strcmp(what, "more") || !strcmp(what, "ask-on") || !strcmp(what, "ask-end")) {
		/* The question as yes_ask makes it: Install App's, or Update App's
		 * with what the waiting version adds. ask-on and ask-end: the
		 * cursor on Install, with the rows' window where it opens and at
		 * its end, for what that answer reads in each (11.105) */
		ds_ask_row rows[STM_ASKS];
		char names[STM_ASKS][STORE_ASK_NAME], text[512];
		stm_ask asks[STM_ASKS];
		stm_question q;
		unsigned more = 0;
		int n = stm_asks(ap, asks);

		if (!strcmp(what, "more"))
			for (int i = 0; i < n; i++) more |= asks[i].added ? asks[i].bit : 0;
		if (!stm_question_of(ap, more, 0, &q)) return;
		n = question_rows(&q, rows, names);
		if (more) cq_text(CQ_APP_UPDATE, text, sizeof text, q.name, q.version, q.had);
		else cq_text(CQ_APP_INSTALL, text, sizeof text, q.name);
		ui_scrim(a->r, 0);
		if (!strcmp(what, "ask-on") || !strcmp(what, "ask-end"))
			confirm_preview_rows_at(a, CQ_APP_INSTALL, text, rows, n, question_note(&q),
			                        !strcmp(what, "ask-end") ? DS_CONFIRM_ROWS + 1 : 0);
		else
			confirm_preview_rows(a, more ? CQ_APP_UPDATE : CQ_APP_INSTALL, text, rows, n, question_note(&q));
	}
}
