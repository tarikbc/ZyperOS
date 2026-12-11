/* SPDX-License-Identifier: GPL-3.0-only */
/* A row of tabs (src/ds/tabs.h). Moved from src/menu_panel.c, where it was
 * MENU's tab row (menu_tab_row, menu_tabs_draw, menu_tabs_bar), so MENU >
 * Storage's cards draw the same part. */
#include "ds/tabs.h"

#include "design.h"
#include "ds/layout.h"
#include "ui.h"

float ds_tabs_p(const ds_tabs *t, unsigned now)
{
	unsigned el;

	if (!t || !t->t0) return 1.0f;
	el = now - t->t0;
	if (el >= DS_MS_MOVE) return 1.0f;
	return ds_out((float)el / DS_MS_MOVE);
}

bool ds_tabs_turn(ds_tabs *t, int dir, unsigned now)
{
	int to = t->at + dir;

	if (t->ends && (to < 0 || to >= t->count)) return false;
	t->from = t->at;
	t->at = (to + t->count) % t->count;
	t->dir = dir;
	t->t0 = now;
	if (!t->t0) t->t0 = 1;
	return true;
}

/* How many tabs a row that goes round shows either side of the one that is
 * on, as far as they reach: the next and the one after, and the same back;
 * with only a few tabs, as many as fit without a name shown twice */
#define TAB_SIDE 2
/* What reaches an end of the band fades into it over this: eight grid units */
#define TAB_FADE (DS_GRID * 8)
/* Between the tab on and the one beside it, and between two others: four
 * grid units and five */
#define TAB_GAP   (DS_GRID * 4)
#define TAB_APART (DS_GRID * 5)

/* A row that goes round, as MENU's (DESIGN.md 11.3): the tab in **label**
 * **text**, centered as the heading was, and the tabs either side of it in
 * **meta** **text-dim**, going on round, laid out from it outward across
 * the whole band between the L1 and R1 glyphs (`lo` to `hi`); what reaches
 * an end fades into it over TAB_FADE, so a long name is shown as far as it
 * fits and never cut hard (2026-11-12: the full width up to Zyper's icon
 * (if present), fading away at the ends before the shoulder buttons).
 * Returns the tab's name's width, for the bar under it, and its center in
 * *on_cx. `dx` and `op` draw it moved and faded, for a move. */
static int row_round(SDL_Renderer *r, const ds_tabs *tabs, int at, int cx, int cy,
                     int lo, int hi, int dx, float op, int *on_cx)
{
	TTF_Font *fh = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	const char *cur = tabs->name(at);
	const int count = tabs->count;
	const int side = TAB_SIDE < (count - 1) / 2 ? TAB_SIDE : (count - 1) / 2;
	int aw = ui_text_width(fh, cur), cur_x = cx - aw / 2, k, x;
	SDL_Color dim = UI_TEXT_DIM, txt = UI_TEXT;

	dim.a = (Uint8)(dim.a * op);
	txt.a = (Uint8)(op * 255.0f + 0.5f);
	/* back: the tab before, ending a gap left of the name, then the one
	 * before that, while any of it is still inside */
	for (k = 1, x = cur_x - TAB_GAP; k <= side && x + dx > lo; k++) {
		const char *t = tabs->name((at - k + 2 * count) % count);

		x -= ui_text_width(fm, t);
		ui_text_faded(r, fm, t, x + dx, ui_cap_y(fm, cy), lo, hi, TAB_FADE, dim);
		x -= TAB_APART;
	}
	/* on: the tab after, then the one after that */
	for (k = 1, x = cx + aw / 2 + TAB_GAP; k <= side && x + dx < hi; k++) {
		const char *t = tabs->name((at + k) % count);

		ui_text_faded(r, fm, t, x + dx, ui_cap_y(fm, cy), lo, hi, TAB_FADE, dim);
		x += ui_text_width(fm, t) + TAB_APART;
	}
	ui_text_faded(r, fh, cur, cur_x + dx, ui_cap_y(fh, cy), lo, hi, TAB_FADE, txt);
	*on_cx = cx;
	return aw;
}

/* A row that ends, as Storage's cards: every tab in its place, first to
 * last, the one on in **label** **text** and the others in **meta**
 * **text-dim**, TAB_GAP from the one on and TAB_APART from each other, the
 * group centered on `cx`; where that would cross an end of the band, centered
 * in the band, and drawn whole. Wider than the band, the tab on stays whole
 * in it, as near the middle as it can be, and the others fade into the
 * band's ends as a row that goes round does. Nothing is drawn twice, so a
 * short row shows every tab. Where its group starts, whether it fits, and
 * the name on's width and center. */
static int ends_place(const ds_tabs *tabs, int at, int cx, int lo, int hi, int *x0, bool *fits,
                      int *on_cx)
{
	TTF_Font *fh = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	int k, x, w = 0, aw = 0, off = 0;

	for (k = 0; k < tabs->count; k++) {
		int tw = ui_text_width(k == at ? fh : fm, tabs->name(k));

		if (k) w += k == at || k - 1 == at ? TAB_GAP : TAB_APART;
		if (k == at) { off = w; aw = tw; }
		w += tw;
	}
	x = cx - w / 2;
	*fits = w <= hi - lo;
	if (*fits && (x < lo || x + w > hi)) x = lo + (hi - lo - w) / 2;
	if (!*fits) {
		if (x + off < lo) x = lo - off;
		if (x + off + aw > hi) x = hi - off - aw;
	}
	*x0 = x;
	*on_cx = cx;
	for (k = 0; k < tabs->count; k++) {
		int tw = ui_text_width(k == at ? fh : fm, tabs->name(k));

		if (k) x += k == at || k - 1 == at ? TAB_GAP : TAB_APART;
		if (k == at) { aw = tw; *on_cx = x + tw / 2; }
		x += tw;
	}
	return aw;
}

static int row_ends(SDL_Renderer *r, const ds_tabs *tabs, int at, int cx, int cy,
                    int lo, int hi, int dx, float op, int *on_cx)
{
	TTF_Font *fh = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META);
	SDL_Color dim = UI_TEXT_DIM, txt = UI_TEXT;
	bool fits;
	int k, x, aw = ends_place(tabs, at, cx, lo, hi, &x, &fits, on_cx), fade;

	dim.a = (Uint8)(dim.a * op);
	txt.a = (Uint8)(op * 255.0f + 0.5f);
	for (k = 0; k < tabs->count; k++) {
		TTF_Font *f = k == at ? fh : fm;

		if (k) x += k == at || k - 1 == at ? TAB_GAP : TAB_APART;
		/* the whole group in the band is drawn whole, and the tab on
		 * always; only the others of a group wider than it fade */
		fade = fits || k == at ? 0 : TAB_FADE;
		ui_text_faded(r, f, tabs->name(k), x + dx, ui_cap_y(f, cy), lo, hi, fade, k == at ? txt : dim);
		x += ui_text_width(f, tabs->name(k));
	}
	return aw;
}

int ds_tabs_draw(SDL_Renderer *r, const ds_tabs *t, float p, int cx, int cy,
                 int zone_l, int zone_r, int names_r, int *bar_cx)
{
	const int size = 40, gpad = 12;
	int lw = ui_button_width("L1", size), rw = ui_button_width("R1", size);
	int lo = zone_l + lw + gpad, hi = zone_r - rw - gpad;
	int (*row)(SDL_Renderer *, const ds_tabs *, int, int, int, int, int, int, float, int *) =
		t->ends ? row_ends : row_round;
	int aw, w, on, was;

	if (names_r > 0 && names_r < hi) hi = names_r;
	ui_button(r, "L1", zone_l + lw / 2, cy, size, UI_BUTTON_PLAIN);
	ui_button(r, "R1", zone_r - rw / 2, cy, size, UI_BUTTON_PLAIN);
	if (p < 1.0f && t->from != t->at) {
		/* the old one gone in the first two fifths, as its rows are; the
		 * tab it came from slides out the way the press went and the new
		 * one in from the other side, in **move** on **out**, and the
		 * glyphs hold still */
		float op = 1.0f - p * 2.5f;
		int ow;

		if (op > 0.0f) {
			ow = row(r, t, t->from, cx, cy, lo, hi, (int)(-t->dir * DS_TAB_MOVE_NAME * p), op, &was);
		} else if (t->ends) {
			int x0;
			bool fits;

			ow = ends_place(t, t->from, cx, lo, hi, &x0, &fits, &was);
		} else {
			ow = ui_text_width(ui_font(UI_F_LABEL), t->name(t->from));
			was = cx;
		}
		aw = row(r, t, t->at, cx, cy, lo, hi, (int)(t->dir * DS_TAB_MOVE_NAME * (1.0f - p)), p, &on);
		w = (int)(ow + (aw - ow) * p + 0.5f);
		if (bar_cx) *bar_cx = (int)(was + (on - was) * p + 0.5f);
	} else {
		w = aw = row(r, t, t->at, cx, cy, lo, hi, 0, 1.0f, &on);
		if (bar_cx) *bar_cx = on;
	}
	(void)aw;
	return w;
}

void ds_tabs_bar(SDL_Renderer *r, int cx, int rule_y, int w)
{
	ui_round_rect(r, &(SDL_Rect){ cx - w / 2, rule_y + DS_RULE / 2 - DS_BAR / 2, w, DS_BAR },
	              DS_BAR / 2, ui_col(theme()->accent_ink, 255));
}
