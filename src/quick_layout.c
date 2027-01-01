/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings, where each tile stands (src/quick_layout.h has the rules).
 *
 * A page is tried as a run of the tiles in their order: its first tiles
 * stand wide, its levels are pills under them, the rest is a grid. A row
 * that has fewer tiles than its columns shares the width among those it has,
 * so no row ever has a hole; such a row is uneven, and the pages are the
 * split of the order into the fewest runs, then the one with the fewest
 * uneven pages, with the early pages as full as they go. Pure numbers. */
#include "quick_layout.h"

#include <stddef.h>
#include <string.h>

static const char *const WORDS[QUICK_TILES] = {
	[QUICK_SONG] = "song", [QUICK_BRIGHTNESS] = "brightness", [QUICK_VOLUME] = "volume",
	[QUICK_GAMEVOL] = "game-volume",
	[QUICK_CABLE] = "cable", [QUICK_WIFI] = "wifi", [QUICK_BLUETOOTH] = "bluetooth", [QUICK_NIGHT] = "night",
	[QUICK_RUMBLE] = "rumble", [QUICK_LIGHTS] = "lights", [QUICK_RECORD] = "record",
	[QUICK_NETWORK] = "network", [QUICK_TRANSFER] = "transfer", [QUICK_LOCK] = "lock",
	[QUICK_POWER] = "power", [QUICK_APPEARANCE] = "appearance", [QUICK_AUTO_OFF] = "auto-off",
	[QUICK_SSH] = "ssh", [QUICK_SHARE_SCREEN] = "share-screen", [QUICK_SHARE_GAMES] = "share-games",
	[QUICK_COLORS] = "colors", [QUICK_SAVER] = "screensaver", [QUICK_PLAYER2] = "player-2",
	[QUICK_MUTE] = "mute", [QUICK_WIFI_INFO] = "wifi-info",
};

const char *quick_id_word(quick_id id)
{
	return (unsigned)id < QUICK_TILES ? WORDS[id] : "";
}

quick_id quick_id_parse(const char *word)
{
	if (word)
		for (int i = 0; i < QUICK_TILES; i++)
			if (!strcmp(word, WORDS[i])) return (quick_id)i;
	return QUICK_TILES;
}

/* The two heights a page's rows can have, the tall ones first: wide, small */
static const int SIZES[4][2] = {
	{ QUICK_TILE_TALL, QUICK_TILE_TALL }, { QUICK_TILE_H, QUICK_TILE_TALL },
	{ QUICK_TILE_TALL, QUICK_TILE_H },    { QUICK_TILE_H, QUICK_TILE_H },
};
#define SIZE_LEAST 3

/* A canvas's numbers: the row's width, the room for the tiles, the columns */
typedef struct {
	int w, h, bw, view_h;   /* view_h: what every page must fit in, the room of a sheet with pages */
	int n_small, n_wide;   /* columns of small tiles, of wide ones */
	int small_w, wide_w;   /* the least of each (the last column takes the rest) */
} grid;

static grid grid_of(int canvas_w, int canvas_h)
{
	grid g = { .w = canvas_w, .h = canvas_h, .bw = canvas_w - 2 * QUICK_MARGIN };
	g.view_h = quick_page_room(canvas_h, QUICK_PAGES_MAX);
	g.n_small = (g.bw + QUICK_GAP) / (QUICK_TILE_W + QUICK_GAP);
	g.n_wide = (g.bw + QUICK_GAP) / (QUICK_WIDE_W + QUICK_GAP);
	if (g.n_small < 1) g.n_small = 1;
	if (g.n_wide < 1) g.n_wide = 1;
	g.small_w = (g.bw - (g.n_small - 1) * QUICK_GAP) / g.n_small;
	g.wide_w = (g.bw - (g.n_wide - 1) * QUICK_GAP) / g.n_wide;
	return g;
}

int quick_wide_say(int canvas_w)
{
	return grid_of(canvas_w, 0).wide_w - QUICK_WIDE_PAD;
}

/* Column `i` of `n` in the row: the columns share the width to the unit */
static int col_x(const grid *g, int i, int n)
{
	return QUICK_MARGIN + (int)((long)i * (g->bw + QUICK_GAP) / n);
}
static int col_w(const grid *g, int i, int n)
{
	return col_x(g, i + 1, n) - QUICK_GAP - col_x(g, i, n);
}

/* Nothing of the tile is cut in a place `w` wide, drawn as a small tile:
 * the name on its whole width, and at the mark's right the switch or the
 * meter, or the value's word */
static bool whole_small(int w, const quick_item *it)
{
	return it->name_w <= w - QUICK_SMALL_PAD && (it->gauge || it->say_w <= w - QUICK_SMALL_SAY);
}
/* ...and as a wide one: the name beside the mark, on one line or two, in
 * the room the switch leaves, and the state's word under it */
static bool whole_wide(int w, const quick_item *it)
{
	return it->two_w <= w - QUICK_WIDE_PAD - (it->gauge ? QUICK_GAUGE_W : 0) && it->say_w <= w - QUICK_WIDE_PAD;
}
static bool fits_small(const grid *g, const quick_item *it)
{
	return whole_small(g->small_w, it);
}

/* items[i] is in the row of the level before it, on a page from `from` */
static bool beside(const quick_item *items, int from, int i)
{
	return i > from && items[i].level && items[i].beside && items[i - 1].level;
}

/* One page of the tiles items[from..to): how its tiles divide */
typedef struct {
	int levels;                 /* the levels' rows */
	int n;                      /* its tiles that are not levels */
	int wide;                   /* the first of them, in wide places */
	int tail;                   /* the others */
	int rest, lng;              /* of the tail: names that fit a small tile, names that do not */
	bool one_row;               /* the tail is one row of wide places */
	int rows;                   /* the tail's rows */
	bool uneven;                /* a row has fewer tiles than its columns */
} page;

static page page_split(const grid *g, const quick_item *items, int from, int to, int wide)
{
	page p = { 0 };
	for (int i = from; i < to; i++) {
		if (items[i].level) { p.levels += !beside(items, from, i); continue; }
		if (p.n++ < wide) continue;
		if (fits_small(g, &items[i])) p.rest++; else p.lng++;
	}
	p.wide = p.n < wide ? p.n : wide;
	p.tail = p.n - p.wide;
	p.one_row = p.tail > 0 && p.tail <= g->n_wide;
	p.rows = p.one_row ? 1 : (p.rest + g->n_small - 1) / g->n_small + (p.lng + g->n_wide - 1) / g->n_wide;
	p.uneven = p.wide % g->n_wide != 0
	        || (p.one_row ? p.tail != g->n_wide : p.rest % g->n_small != 0 || p.lng % g->n_wide != 0);
	return p;
}

static int page_height(const grid *g, const page *p, int size)
{
	int wide_rows = (p->wide + g->n_wide - 1) / g->n_wide;
	int h = wide_rows * (SIZES[size][0] + QUICK_GAP) + p->levels * (QUICK_PILL_H + QUICK_GAP)
	      + p->rows * (SIZES[size][1] + QUICK_GAP) - QUICK_GAP;
	return h < 0 ? 0 : h;
}

/* The page of items[from..to): one row of wide tiles, or two or three where
 * one leaves an uneven row and more do not */
static page page_of(const grid *g, const quick_item *items, int from, int to)
{
	page p = page_split(g, items, from, to, g->n_wide);
	if (p.uneven)
		for (int rows = 2; rows <= 3 && rows * g->n_wide <= p.n; rows++) {
			page q = page_split(g, items, from, to, rows * g->n_wide);
			if (!q.uneven && page_height(g, &q, SIZE_LEAST) <= g->view_h) return q;
		}
	return p;
}

/* The tallest rows the page fits with: an index of SIZES, or -1 if it does
 * not fit a screen at all */
static int page_size(const grid *g, const page *p)
{
	for (int s = 0; s <= SIZE_LEAST; s++)
		if (page_height(g, p, s) <= g->view_h) return s;
	return -1;
}

/* A run may be a page: it fits, and the song and the levels stand on the
 * first page */
static bool run_ok(const grid *g, const quick_item *items, int from, int to, page *out)
{
	for (int i = from; i < to; i++)
		if (from > 0 && (items[i].song || items[i].level)) return false;
	*out = page_of(g, items, from, to);
	return page_size(g, out) >= 0;
}

/* The split of items[0..n) into pages: breaks[k] is where page k ends.
 * Fewest pages, then fewest uneven ones, then the early pages full. Returns
 * the pages, 0 if some tile fits no page; *uneven the pages with such a row. */
static int split_pages(const grid *g, const quick_item *items, int n, int *breaks, int *uneven)
{
	int cost_h[QUICK_TILES + 1], cost_p[QUICK_TILES + 1], next[QUICK_TILES + 1];
	cost_h[n] = cost_p[n] = 0; next[n] = n;
	for (int i = n - 1; i >= 0; i--) {
		cost_h[i] = cost_p[i] = -1; next[i] = -1;
		for (int j = n; j > i; j--) {   /* the fullest page first, so a tie keeps it */
			page p;
			if (cost_p[j] < 0 || !run_ok(g, items, i, j, &p)) continue;
			int h = cost_h[j] + (p.uneven ? 1 : 0), pg = cost_p[j] + 1;
			if (cost_p[i] < 0 || pg < cost_p[i] || (pg == cost_p[i] && h < cost_h[i])) {
				cost_h[i] = h; cost_p[i] = pg; next[i] = j;
			}
		}
	}
	if (cost_p[0] < 0 || cost_p[0] > QUICK_PAGES_MAX) return 0;
	int k = 0;
	for (int i = 0; i < n; i = next[i]) breaks[k++] = next[i];
	*uneven = cost_h[0];
	return k;
}

static void put(quick_plan *out, const quick_item *it, quick_form form, int pg, int row, int x, int y, int w, int h)
{
	out->at[out->n++] = (quick_place){ .id = it->id, .form = form, .page = pg, .row = row,
	                                   .x = x, .y = y, .w = w, .h = h };
}

/* One group of tiles in rows of `cols` columns, `h` high. A wide
 * place has the name beside the mark when the word fits. */
static void rows_put(const grid *g, const quick_item *const *list, int n, int cols, int h, int pg,
                     int *row, int *y, quick_plan *out)
{
	for (int i = 0; i < n; ) {
		int k = n - i < cols ? n - i : cols;
		/* A partial USB grid row still has two slots. Only the two
		 * full-width controls are passed as a single column. */
		const int slots = out->usb ? cols : k;

		for (int c = 0; c < k; c++, i++) {
			const quick_item *it = list[i];
			int w = col_w(g, c, slots);
			quick_form f = it->level ? QUICK_FORM_PILL : it->id == QUICK_SONG ? QUICK_FORM_SONG
			             : w >= g->wide_w && whole_wide(w, it) ? QUICK_FORM_WIDE : QUICK_FORM_SMALL;
			const int th = it->level ? QUICK_PILL_H : h;

			put(out, it, f, pg, *row, col_x(g, c, slots), *y + (h - th) / 2, w, th);
		}
		*y += h + QUICK_GAP;
		(*row)++;
	}
}

/* Where the pages' tiles begin, one height for all, so nothing jumps as a
 * page turns: what the tallest page (`used`) leaves free stands half above it
 * and half below, on the grid of 8: the step under the half between the top
 * line and the dots; the nearest one on a sheet of one page, whose room ends
 * at no dots */
static int pages_top(const grid *g, int pages, int used)
{
	const int free_h = quick_page_room(g->h, pages) - used;

	return QUICK_TOP_H + (free_h <= 0 ? 0 : pages == 1 ? (free_h + 8) / 16 * 8 : free_h / 16 * 8);
}

/* Write page `pg`, the tiles items[from..to), from `y` down, at the heights
 * of `size` */
static void page_put(const grid *g, const quick_item *items, int from, int to, int pg, int y, int size,
                     quick_plan *out)
{
	page p = page_of(g, items, from, to);
	int row = 0, hw = SIZES[size][0], hs = SIZES[size][1];
	const quick_item *wide[QUICK_TILES], *rest[QUICK_TILES], *lng[QUICK_TILES];
	int nw = 0, nr = 0, nl = 0;

	for (int i = from; i < to; i++) {
		const quick_item *it = &items[i];
		if (it->level) continue;
		if (nw < p.wide) wide[nw++] = it;
		else if (p.one_row || fits_small(g, it)) rest[nr++] = it;
		else lng[nl++] = it;
	}
	rows_put(g, wide, nw, g->n_wide, hw, pg, &row, &y, out);
	for (int i = from; i < to; i++)
		if (items[i].level && !beside(items, from, i)) {
			const int n = i + 1 < to && beside(items, from, i + 1) ? 2 : 1;

			for (int c = 0; c < n; c++)
				put(out, &items[i + c], QUICK_FORM_PILL, pg, row, col_x(g, c, n), y, col_w(g, c, n), QUICK_PILL_H);
			row++;
			y += QUICK_PILL_H + QUICK_GAP;
		}
	/* The tail: one row of wide places, or the small grid and then the
	 * names that need a wide place */
	rows_put(g, rest, nr, p.one_row ? g->n_wide : g->n_small, hs, pg, &row, &y, out);
	rows_put(g, lng, nl, g->n_wide, hs, pg, &row, &y, out);
}

/* Every page fits with the pair of heights `size`. Asked of each page: one of
 * many small rows wants the wide ones tall and one of many wide rows the small
 * ones, so what one page fits with at its tallest is not what the others do */
static bool pages_fit(const grid *g, const quick_item *items, const int *breaks, int pages, int size)
{
	for (int k = 0, from = 0; k < pages; from = breaks[k++]) {
		page p = page_of(g, items, from, breaks[k]);
		if (page_height(g, &p, size) > g->view_h) return false;
	}
	return true;
}

/* Lay `items` out; the pages, 0 if it cannot be done */
static int lay(const grid *g, const quick_item *items, int n, quick_plan *out)
{
	int breaks[QUICK_TILES], uneven = 0;
	int pages = split_pages(g, items, n, breaks, &uneven);
	if (!pages) return 0;
	int size = 0, used = 0;
	while (size < SIZE_LEAST && !pages_fit(g, items, breaks, pages, size)) size++;
	for (int k = 0, from = 0; k < pages; from = breaks[k++]) {
		page p = page_of(g, items, from, breaks[k]);
		int h = page_height(g, &p, size);
		if (h > used) used = h;
	}
	for (int k = 0, from = 0; k < pages; from = breaks[k++])
		page_put(g, items, from, breaks[k], k, pages_top(g, pages, used), size, out);
	out->pages = pages;
	out->uneven = uneven;
	out->wide_h = SIZES[size][0];
	out->small_h = SIZES[size][1];
	return pages;
}

bool quick_layout(int canvas_w, int canvas_h, const quick_item *items, int n, quick_plan *out)
{
	const grid g = grid_of(canvas_w, canvas_h);

	memset(out, 0, sizeof *out);
	if (n <= 0 || n > QUICK_TILES || !lay(&g, items, n, out)) return false;
	return quick_plan_fault(canvas_w, canvas_h, items, n, out) == NULL;
}

/* Option A. Filter before packing: four buttons around the two original
 * sliders, then six slots per page. With no track, Rumble (or Mute)
 * returns to the top row. Extras use the very next free slot. */
bool quick_usb_layout(int canvas_w, int canvas_h, const quick_item *items, int n, quick_plan *out)
{
	const grid g = grid_of(canvas_w, canvas_h);
	const bool tall = 3 * QUICK_TILE_TALL + 2 * QUICK_GAP <= g.view_h;
	const int height = tall ? QUICK_TILE_TALL : QUICK_TILE_H;
	const quick_item *by_id[QUICK_TILES] = { NULL }, *buttons[QUICK_TILES];
	int count = 0, used = 0;

	*out = (quick_plan){ .usb = true, .wide_h = height, .small_h = height };
	if (n <= 0 || n > QUICK_TILES) return false;
	for (int i = 0; i < n; i++) {
		const quick_id id = items[i].id;

		if ((unsigned)id >= QUICK_TILES || by_id[id]) return false;
		by_id[id] = &items[i];
	}
	const quick_id shortcut = by_id[QUICK_RUMBLE] ? QUICK_RUMBLE : QUICK_MUTE;
	const bool song = by_id[QUICK_SONG] && by_id[QUICK_SONG]->song;
	const quick_id order[] = {
		song ? QUICK_SONG : QUICK_TILES, QUICK_NIGHT, song ? QUICK_TILES : shortcut,
		QUICK_TRANSFER, QUICK_SHARE_SCREEN,
		QUICK_WIFI, QUICK_BLUETOOTH, QUICK_WIFI_INFO, QUICK_LOCK, QUICK_POWER,
		song ? shortcut : QUICK_TILES, QUICK_APPEARANCE, QUICK_AUTO_OFF,
		song ? QUICK_TILES : QUICK_SONG, QUICK_LIGHTS, QUICK_RECORD, QUICK_PLAYER2, QUICK_NETWORK, QUICK_SHARE_GAMES,
	};
	for (size_t i = 0; i < sizeof order / sizeof order[0]; i++) {
		const quick_id id = order[i];

		if (id != QUICK_TILES && by_id[id]) buttons[count++] = by_id[id];
	}
	/* In the in-game mixer the extra level takes the lower right slot.
	 * Enter it from its left neighbor; Left and Right adjust the mix. */
	if (by_id[QUICK_GAMEVOL]) {
		const int at = count < 3 ? count : 3;

		memmove(&buttons[at + 1], &buttons[at], (size_t)(count - at) * sizeof *buttons);
		buttons[at] = by_id[QUICK_GAMEVOL];
		count++;
	}
	/* Over a game without Night Mode, sharing or radios, only Music,
	 * Lock and Power precede the shortcut. Fill page one with Appearance. */
	if (song && count > 4 && buttons[3]->id == shortcut) {
		buttons[3] = buttons[4];
		buttons[4] = by_id[shortcut];
	}
	int row = 0, y = 0;
	const int top_count = count < 2 ? count : 2;
	const int first = count < 4 ? count : 4;
	rows_put(&g, buttons, top_count, 2, height, 0, &row, &y, out);
	for (int id = QUICK_BRIGHTNESS; id <= QUICK_VOLUME; id++) {
		if (!by_id[id]) continue;
		if (row && tall) y += QUICK_GAP;
		rows_put(&g, &by_id[id], 1, 1, QUICK_PILL_H, 0, &row, &y, out);
	}
	if (first > top_count) {
		if (tall) y += QUICK_GAP;
		rows_put(&g, buttons + top_count, first - top_count, 2, height, 0, &row, &y, out);
	}
	used = y;
	out->pages = 1;
	for (int i = first; i < count; i += 6) {
		const int take = count - i < 6 ? count - i : 6;

		row = y = 0;
		rows_put(&g, buttons + i, take, 2, height, out->pages++, &row, &y, out);
		if (y > used) used = y;
	}
	const int top = pages_top(&g, out->pages, used - QUICK_GAP);
	for (int i = 0; i < out->n; i++) out->at[i].y += top;
	return quick_plan_fault(canvas_w, canvas_h, items, n, out) == NULL;
}

int quick_step(const quick_plan *plan, int from, int dx, int dy)
{
	if (from < 0 || from >= plan->n) return -1;
	const quick_place *a = &plan->at[from];
	int best = -1, best_over = 0;
	long best_d = 0;
	/* Up and down within a row of two levels */
	for (int i = 0; dy && a->form == QUICK_FORM_PILL && i < plan->n; i++) {
		const quick_place *b = &plan->at[i];
		if (b->form == QUICK_FORM_PILL && b->page == a->page && b->row == a->row && (dy > 0 ? b->x > a->x : b->x < a->x))
			return i;
	}
	for (int i = 0; i < plan->n; i++) {
		const quick_place *b = &plan->at[i];
		if (i == from || b->page != a->page) continue;
		long d;
		int over = 0;
		if (dx) {
			if (b->row != a->row || (dx > 0 ? b->x <= a->x : b->x >= a->x)) continue;
			d = dx > 0 ? b->x - a->x : a->x - b->x;
		} else if (dy) {
			if (dy > 0 ? b->row <= a->row : b->row >= a->row) continue;
			/* The nearest row, and in it the tile that the cursor's own
			 * tile covers most; its left end where none is under it, or
			 * where two are covered as much. The columns share the width in
			 * whole units (col_x), so one unit is no difference. */
			int rows = dy > 0 ? b->row - a->row : a->row - b->row;
			int l = a->x > b->x ? a->x : b->x, r = (a->x + a->w < b->x + b->w ? a->x + a->w : b->x + b->w);
			over = r > l ? r - l : 0;
			d = (long)rows * 100000 + (b->x < a->x ? a->x - b->x : b->x - a->x);
			/* The same row as the best one's so far: the cover first */
			if (best >= 0 && b->row == plan->at[best].row && (over > best_over + 1 || over < best_over - 1)) {
				if (over < best_over) continue;
				best_d = d + 1;
			}
		} else {
			return -1;
		}
		if (best < 0 || d < best_d) { best = i; best_d = d; best_over = over; }
	}
	/* ...and into one: from above its first, from under it its last */
	for (int i = 0; dy && best >= 0 && plan->at[best].form == QUICK_FORM_PILL && i < plan->n; i++) {
		const quick_place *b = &plan->at[i], *at = &plan->at[best];
		if (b->form == QUICK_FORM_PILL && b->page == at->page && b->row == at->row && (dy > 0 ? b->x < at->x : b->x > at->x))
			best = i;
	}
	return best;
}

const char *quick_plan_fault(int canvas_w, int canvas_h, const quick_item *items, int n, const quick_plan *plan)
{
	grid g = grid_of(canvas_w, canvas_h);
	int seen[QUICK_TILES] = { 0 }, slots = 0;

	if (plan->pages < 1 || plan->pages > QUICK_PAGES_MAX) return "the pages are not 1 to QUICK_PAGES_MAX";
	for (int i = 0; i < plan->n; i++) {
		const quick_place *a = &plan->at[i];
		const quick_item *it = NULL;
		for (int k = 0; k < n; k++)
			if (items[k].id == a->id) it = &items[k];
		if (!it) return "a tile is placed that was not given";
		if (seen[a->id]++) return "a tile is placed twice";
		if (a->page < 0 || a->page >= plan->pages) return "a tile stands on no page";
		if (a->x < QUICK_MARGIN || a->x + a->w > canvas_w - QUICK_MARGIN) return "a tile leaves the margins";
		if (a->y < QUICK_TOP_H || a->y + a->h > QUICK_TOP_H + quick_page_room(canvas_h, plan->pages))
			return "a tile leaves the page's height";
		if (it->level && a->page != 0) return "a level is not on the first page";
		if (it->song && (a->page || i)) return "the song is not first";
		const bool slider = a->id == QUICK_BRIGHTNESS || a->id == QUICK_VOLUME;
		if (plan->usb && slider) {
			if (a->row != (a->id == QUICK_BRIGHTNESS ? 1 : 2)) return "a slider changed row";
			if (a->form != QUICK_FORM_PILL || a->w != g.bw || a->h != QUICK_PILL_H) return "a slider changed size";
		}
		if (plan->usb && !slider) {
			const int page = slots < 4 ? 0 : 1 + (slots - 4) / 6;
			const int col = slots % 2;
			const int row = page ? (slots - 4) % 6 / 2 : slots < 2 ? 0 : 3;

			if (a->page != page || a->row != row) return "a USB slot was skipped";
			if (a->x != col_x(&g, col, 2) || a->w != col_w(&g, col, 2)) return "a tile is not half a row";
			slots++;
		}
		/* No cut word: the room for the name in the form it is drawn in */
		if (a->form == QUICK_FORM_SMALL && it->name_w > a->w - QUICK_SMALL_PAD) return "a name is cut in its tile";
		if (a->form == QUICK_FORM_SMALL && !whole_small(a->w, it)) return "a value's word is cut beside its mark";
		if (a->form == QUICK_FORM_WIDE && it->two_w > a->w - QUICK_WIDE_PAD - (it->gauge ? QUICK_GAUGE_W : 0))
			return "a name is cut beside its mark";
		if (a->form == QUICK_FORM_PILL && it->say_w > a->w - QUICK_PILL_SAY) return "a level's word is cut beside its mark";
		if (a->form == QUICK_FORM_WIDE && !whole_wide(a->w, it)) return "a state's word is cut under its name";
		long cover = 0;
		for (int k = 0; k < plan->n; k++) {
			const quick_place *b = &plan->at[k];
			if (b->page != a->page || b->y >= a->y + a->h || b->y + b->h <= a->y) continue;
			if (k != i && b->x < a->x + a->w + QUICK_GAP && b->x + b->w + QUICK_GAP > a->x) return "two tiles are nearer than the gap";
			cover += b->w + QUICK_GAP;
		}
		/* The USB grid is checked slot by slot above. Its sliders and
		 * every row of the adaptive grid must cover the entire width. */
		if ((!plan->usb || slider) && cover != g.bw + QUICK_GAP) return "a row has a hole";
		for (int k = 0; k < plan->n; k++) {
			const quick_place *b = &plan->at[k];
			if (k == i || b->page != a->page || b->x >= a->x + a->w || b->x + b->w <= a->x) continue;
			if (b->y < a->y + a->h + QUICK_GAP && b->y + b->h + QUICK_GAP > a->y) return "two rows are nearer than the gap";
		}
	}
	if (plan->usb && plan->pages != 1 + (slots + 1) / 6) return "a USB page is empty";
	for (int k = 0; k < n; k++)
		if (!seen[items[k].id]) return "a tile is left out";
	return NULL;
}
