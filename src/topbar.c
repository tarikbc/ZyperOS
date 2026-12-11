/* SPDX-License-Identifier: GPL-3.0-only */
/* See topbar.h. */
#include "topbar.h"

#include <stdint.h>
#include <string.h>

#include "design.h"
#include "home.h"
#include "look.h"
#include "theme.h"
#include "ui.h"

static bool marks_same(const status_marks *a, const status_marks *b)
{
	return a->wifi == b->wifi && a->bt == b->bt && a->batt == b->batt &&
	       a->charging == b->charging && a->held == b->held &&
	       a->blink_off == b->blink_off && a->pct_w == b->pct_w &&
	       a->calc == b->calc && a->calc_step == b->calc_step &&
	       a->xfer == b->xfer && a->xfer_moving == b->xfer_moving &&
	       a->xfer_pct == b->xfer_pct && a->phones == b->phones &&
	       a->usb == b->usb && a->update == b->update &&
	       a->update_pct == b->update_pct && a->muted == b->muted;
}

/* The marks as a texture: painted by status_marks_render when what they show,
 * the theme or the renderer changes - a minute's clock does not touch it, a
 * blink does, once a second - and blitted every frame at the row's right end.
 * One for the launcher, as the volume bar's is. The battery's words' room is
 * not painted in it but left by the blit: the battery at the row's right end,
 * and the marks before it that room and its gap further left, so a room that
 * changes, as Both's glides from one of its words to the other
 * (src/cornerturn.h), moves them without painting them again. The
 * calculating dots stand in their room, painted. */
static void marks_blit(SDL_Renderer *r, const status_marks *m, int theme)
{
	/* 302 for every mark at once (a plug waiting, System Update, File
	 * Transfer, the rune, headphones, the fan, the mute switch down and the
	 * battery, seven gaps) and the calculating dots' room, and the gap
	 * between them */
	static uint32_t      px[(STATUS_PAD * 2 + 302 + STATUS_PCT_GAP + STATUS_CALC_W) *
	                        (STATUS_PAD * 2 + STATUS_ROW)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static status_marks  painted;
	static int           painted_theme = -1, tw, th;
	static unsigned      painted_gen;
	status_marks p = *m;
	int w, h, mw, room = 0, x, y = TOPBAR_TOP - STATUS_PAD, cut;

	/* As painted: the words' room left to the blit */
	if (!p.calc) {
		room = p.pct_w;
		p.pct_w = 0;
	}
	mw = status_marks_width(&p);
	if (!mw) return;
	status_marks_size(&p, 1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r || w != tw || h != th) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		tw = w;
		th = h;
		painted_theme = -1;
	}
	/* and again when the look changed under the same theme (look_gen) */
	if (theme != painted_theme || !marks_same(&p, &painted) || look_gen() != painted_gen) {
		status_marks_render(px, w, h, w, 1.0f, theme, &p);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = p;
		painted_theme = theme;
		painted_gen = look_gen();
	}
	x = TOPBAR_RIGHT - mw - STATUS_PAD;
	if (room <= 0 || p.batt < 0 || mw <= STATUS_BATT_W) {
		SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x, y, w, h });
		return;
	}
	/* Cut in the middle of the gap before the battery, clear of both
	 * marks' edges: the battery where it is, the marks before it moved
	 * left by the room and the gap between the words and the battery */
	cut = STATUS_PAD + mw - STATUS_BATT_W - STATUS_GAP / 2;
	SDL_RenderCopy(r, tex, &(SDL_Rect){ 0, 0, cut, h },
	               &(SDL_Rect){ x - room - STATUS_PCT_GAP, y, cut, h });
	SDL_RenderCopy(r, tex, &(SDL_Rect){ cut, 0, w - cut, h }, &(SDL_Rect){ x + cut, y, w - cut, h });
}

void topbar_song_mark(SDL_Renderer *r, int x, int theme, bool paused)
{
	static uint32_t      px[(STATUS_NOTE + STATUS_PAD * 2) * (STATUS_ROW + STATUS_PAD * 2)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static int           painted = -1;     /* theme * 2 + paused */
	static unsigned      painted_gen;
	int w, h, want = theme * 2 + (paused ? 1 : 0);

	status_note_size(1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		painted = -1;
	}
	if (want != painted || look_gen() != painted_gen) {
		status_note_render(px, w, h, w, 1.0f, theme, paused);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = want;
		painted_gen = look_gen();
	}
	SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x - STATUS_PAD, TOPBAR_TOP - STATUS_PAD, w, h });
}

void topbar_draw(SDL_Renderer *r, topbar *t, topbar_drawn *out)
{
	const ds_theme *th = theme_at(t->theme);
	TTF_Font *fb = page_font(PAGE_CHROME);
	const char *words[CTURN_FACES] = { t->batt, t->batt2 };
	cturn_frame fr = { .face_out = -1, .face_in = 0, .alpha_in = 255, .wait = CTURN_NEVER };
	int mw, n = 0, k;

	memset(out, 0, sizeof *out);
	out->turn_wait = CTURN_NEVER;
	/* MENU > Battery Icon > Percentage or Time Left: room left of the mark
	 * for "82%" or "3 h 20 min", digits in cells, so 9% to 10% moves only
	 * itself; the three dots' room while a time is on its way. Both: the
	 * room of the one there, gliding to the other's as they turn */
	t->marks.pct_w = 0;
	if (t->marks.calc) {
		t->marks.pct_w = STATUS_CALC_W;
	} else if (t->batt && t->batt[0]) {
		cturn_face f[CTURN_FACES];

		n = t->turn && t->batt2 && t->batt2[0] ? 2 : 1;
		for (k = 0; k < n; k++) {
			int w = ui_text_tabular_width(fb, words[k]);

			if (w > out->batt_natural) out->batt_natural = w;
			f[k] = (cturn_face){ t->keys[k], w > STATUS_PCT_MAX ? STATUS_PCT_MAX : w };
		}
		if (!t->turn) fr.room = f[0].w;
		else if (t->posed) cturn_at(t->turn, t->now, f, n, &fr);
		else cturn_step(t->turn, t->now, f, n, &fr);
		t->marks.pct_w = fr.room;
		out->turn_wait = fr.wait;
	}
	if (t->turn && !n) cturn_reset(t->turn);
	marks_blit(r, &t->marks, t->theme);
	if (n) {
		/* In the mark's own colour: the caller's, or warning when it is
		 * low; the one going out and the one coming in at their opacity */
		SDL_Color c = status_batt_level(t->marks.batt, t->marks.charging)
		            ? ui_col(th->warning, 255) : t->soft;
		int x = TOPBAR_RIGHT - STATUS_BATT_W - STATUS_PCT_GAP, y = ui_cap_y(fb, TOPBAR_MID);

		if (fr.face_out >= 0 && fr.alpha_out > 0)
			ui_text_tabular(r, fb, words[fr.face_out], x, y, 1, ui_fade(c, fr.alpha_out / 255.0f));
		if (fr.face_in >= 0 && fr.alpha_in > 0)
			ui_text_tabular(r, fb, words[fr.face_in], x, y, 1,
			                fr.alpha_in < 255 ? ui_fade(c, fr.alpha_in / 255.0f) : c);
	}
	mw = status_marks_width(&t->marks);
	out->marks_w = mw;
	out->marks = (SDL_Rect){ TOPBAR_RIGHT - mw, TOPBAR_TOP, mw, STATUS_ROW };
	if (t->clock && t->clock[0]) {
		int w = topbar_clock(r, t->clock, t->theme, 1.0f);

		out->clock = (SDL_Rect){ TOPBAR_CLOCK_X, TOPBAR_TOP, w, STATUS_ROW };
	}
}

int topbar_clock(SDL_Renderer *r, const char *clock, int theme, float k)
{
	TTF_Font *fc = page_font(PAGE_ACTION);

	if (!fc || !clock || !clock[0]) return 0;
	/* Digits in cells, so 9:59 to 10:00 moves nothing but the hour */
	return ui_text_tabular(r, fc, clock, TOPBAR_CLOCK_X, ui_cap_y(fc, TOPBAR_MID), -1,
	                       ui_fade(ui_col(theme_at(theme)->text, 255), k));
}

int topbar_half(const topbar_drawn *d)
{
	const int mid = canvas_w / 2;
	int half = mid, gap = DS_GRID * 3;

	if (d->clock.w && mid - (d->clock.x + d->clock.w + gap) < half)
		half = mid - (d->clock.x + d->clock.w + gap);
	if (d->marks.w && d->marks.x - gap - mid < half)
		half = d->marks.x - gap - mid;
	return half < 0 ? 0 : half;
}
