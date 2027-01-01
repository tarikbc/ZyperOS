/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings' layout (src/quick_layout.h), as numbers: no page has a
 * hole, no name and no state's word is cut, nothing leaves the page, for
 * every set of parts a handheld can have, with a song to play and with
 * none, on every canvas, with short names and long ones.
 *
 *   make check-quick
 *
 * A width is a number here: the check tries each tile with a name that fits
 * a small tile and with one that does not, alone and in pairs, and with a
 * state's word too long to stand beside a small tile's mark, so it holds
 * for a language nobody has written yet. The real words of the eleven
 * languages are the launcher's to measure (tools/quick-fit-check.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/quick_layout.h"

static int checks, fails;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

/* The canvases there are (src/canvasfit.h): 4:3, the square one, 16:9 at
 * the least height and a larger 16:9, and 4:3 on the larger glass of the
 * Brick Pro, the R36H Pro Max and the R36 Ultra X */
static const int CANVAS[][2] = { { 1024, 768 }, { 1056, 1056 }, { 1368, 768 }, { 1624, 912 }, { 1184, 888 },
                                  { 1256, 944 }, { 1344, 1008 } };
#define CANVASES (int)(sizeof CANVAS / sizeof CANVAS[0])

#define SHORT_W 150   /* "Rumble": fits a small tile on every canvas */
#define LONG_W  330   /* a name too long for a small tile, in one or two words */
#define SAY_W    60   /* "Off" */
#define SAY_LONG 264  /* a state's word too long beside a small tile's mark ("Not connected") */
#define NAME_PT  465  /* the longest name there is, Auto Off in Portuguese: two words of 250 at most */

static quick_item item(quick_id id, int name_w, int two_w)
{
	const bool level = id == QUICK_BRIGHTNESS || id == QUICK_VOLUME || id == QUICK_GAMEVOL, song = id == QUICK_SONG;

	return (quick_item){
		.id = id, .name_w = name_w, .two_w = two_w, .say_w = level || song ? 0 : SAY_W,
		.level = level, .beside = id == QUICK_GAMEVOL, .song = song,
		.gauge = id == QUICK_WIFI || id == QUICK_BLUETOOTH || id == QUICK_NIGHT || id == QUICK_RUMBLE
		      || id == QUICK_LIGHTS || id == QUICK_NETWORK || id == QUICK_SSH || id == QUICK_MUTE,
	};
}

/* A new card's tiles for a handheld with these parts, in the card's order.
 * The song is a part too: its tile is there only with something to play. */
enum {
	P_WIFI = 1, P_BT = 2, P_NIGHT = 4, P_RUMBLE = 8, P_LIGHTS = 16, P_RECORD = 32, P_DEV = 64, P_SONG = 128,
	P_CABLE = 256,   /* a computer on the cable */
	P_SHARE = 512,   /* Share Screen; over a port only while one runs */
	P_GAMES = 1024,  /* Share Games: a radio, or a port that two handhelds' cable works on */
	P_NETWORK = 2048,  /* Private Network, signed in */
	PARTS_ALL = 4095
};

static int card(unsigned parts, quick_item *out)
{
	static const struct { quick_id id; unsigned needs, not_with; } ROWS[] = {
		{ QUICK_SONG, P_SONG, 0 }, { QUICK_CABLE, P_CABLE, 0 },
		{ QUICK_WIFI, P_WIFI, 0 }, { QUICK_BRIGHTNESS, 0, 0 }, { QUICK_VOLUME, 0, 0 },
		{ QUICK_BLUETOOTH, P_BT, 0 }, { QUICK_NIGHT, P_NIGHT, 0 }, { QUICK_RUMBLE, P_RUMBLE, 0 },
		{ QUICK_LIGHTS, P_LIGHTS, 0 }, { QUICK_RECORD, P_RECORD, 0 }, { QUICK_NETWORK, P_NETWORK, 0 },
		{ QUICK_TRANSFER, 0, P_CABLE }, { QUICK_SHARE_GAMES, P_GAMES, 0 }, { QUICK_SHARE_SCREEN, P_SHARE, 0 },
		{ QUICK_LOCK, 0, 0 }, { QUICK_POWER, 0, 0 }, { QUICK_SSH, P_WIFI | P_DEV, 0 },
		{ QUICK_APPEARANCE, 0, 0 }, { QUICK_AUTO_OFF, 0, 0 },
	};
	int n = 0;
	for (size_t i = 0; i < sizeof ROWS / sizeof ROWS[0]; i++)
		if ((parts & ROWS[i].needs) == ROWS[i].needs && !(parts & ROWS[i].not_with))
			out[n++] = item(ROWS[i].id, SHORT_W, SHORT_W);
	return n;
}

static void describe(char *out, size_t cap, int c, unsigned parts, int a, int b, int says, const char *fault)
{
	snprintf(out, cap, "canvas %dx%d, parts %u, long names at %d and %d, long words %d: %s", CANVAS[c][0], CANVAS[c][1],
	         parts, a, b, says, fault ? fault : "no plan");
}

/* The rules see a broken plan: each fault a plan can have is found */
static void rules_are_red(void)
{
	quick_item it[QUICK_TILES];
	quick_plan good, p;
	int n = card(PARTS_ALL, it);
	const int w = 1024, h = 768;

	ck(quick_layout(w, h, it, n, &good), "the full card lays out on 4:3");
	ck(quick_plan_fault(w, h, it, n, &good) == NULL, "a good plan has no fault");

	int tile = -1;   /* a small tile that is not the last of its row */
	for (int i = 0; i + 1 < good.n; i++)
		if (good.at[i].form == QUICK_FORM_SMALL && good.at[i + 1].row == good.at[i].row
		    && good.at[i + 1].page == good.at[i].page) { tile = i; break; }
	ck(tile >= 0, "the full card has a row of small tiles");
	if (tile < 0) return;

	p = good; p.at[tile].w -= 8;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a row with a hole");
	p = good; p.at[tile].w += 8;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: two tiles nearer than the gap");
	p = good; p.at[0].x -= 8; p.at[0].w += 8;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a tile outside the margin");
	p = good; p.at[good.n - 1].y += 400;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a tile under the page");
	p = good; p.at[tile].id = p.at[tile + 1].id;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a tile twice");
	p = good; p.n--;
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a tile left out");
	p = good;
	for (int i = 0; i < p.n; i++)
		if (p.at[i].form == QUICK_FORM_PILL) { p.at[i].page = 1; break; }
	ck(quick_plan_fault(w, h, it, n, &p) != NULL, "red: a level off the first page");

	quick_item cut[QUICK_TILES];
	memcpy(cut, it, sizeof cut);
	for (int i = 0; i < n; i++)
		if (cut[i].id == good.at[tile].id) cut[i].name_w = good.at[tile].w;   /* wider than its room */
	ck(quick_plan_fault(w, h, cut, n, &good) != NULL, "red: a name cut in its tile");
	for (int i = 0; i < good.n; i++)
		if (good.at[i].form == QUICK_FORM_WIDE) {
			memcpy(cut, it, sizeof cut);
			for (int k = 0; k < n; k++)
				if (cut[k].id == good.at[i].id) cut[k].two_w = good.at[i].w;
			ck(quick_plan_fault(w, h, cut, n, &good) != NULL, "red: a name cut beside its mark");
			memcpy(cut, it, sizeof cut);
			for (int k = 0; k < n; k++)
				if (cut[k].id == good.at[i].id) cut[k].say_w = good.at[i].w;
			ck(quick_plan_fault(w, h, cut, n, &good) != NULL, "red: a state's word cut under its name");
			break;
		}
	/* a value's word beside a small tile's mark: Lock Screen's place, with a word too long for it */
	for (int i = 0; i < good.n; i++)
		if (good.at[i].form == QUICK_FORM_SMALL && good.at[i].id == QUICK_LOCK) {
			memcpy(cut, it, sizeof cut);
			for (int k = 0; k < n; k++)
				if (cut[k].id == QUICK_LOCK) cut[k].say_w = good.at[i].w - QUICK_SMALL_SAY + 1;
			ck(quick_plan_fault(w, h, cut, n, &good) != NULL, "red: a value's word cut beside its mark");
			for (int k = 0; k < n; k++)
				if (cut[k].id == QUICK_LOCK) cut[k].say_w--;
			ck(quick_plan_fault(w, h, cut, n, &good) == NULL, "a value's word that just fits is no fault");
			break;
		}
}

/* The words that were cut: Auto Off's name in Portuguese with Never in
 * Vietnamese beside it, on every canvas, alone on a page's last row and
 * not: the name stands whole, beside its mark or on the tile's width */
static void longest_words(void)
{
	quick_item it[QUICK_TILES];
	quick_plan p;
	int bad = 0, wide = 0;

	for (int c = 0; c < CANVASES; c++)
		for (unsigned parts = 0; parts <= PARTS_ALL; parts++) {
			int n = card(parts, it);
			for (int k = 0; k < n; k++)
				if (it[k].id == QUICK_AUTO_OFF) { it[k].name_w = NAME_PT; it[k].two_w = 250; it[k].say_w = SAY_LONG; }
			if (!quick_layout(CANVAS[c][0], CANVAS[c][1], it, n, &p)) { bad++; continue; }
			for (int i = 0; i < p.n; i++)
				if (p.at[i].id == QUICK_AUTO_OFF) wide += p.at[i].form == QUICK_FORM_WIDE;
		}
	ck(bad == 0, "the longest name there is, with the longest word, is whole on every card");
	ck(wide > 0, "...and stands beside its mark on two lines");
}

/* Where a page's tiles stand in its height, by the rule written out here and
 * not asked of the layout. With pages: every page begins at one height, so
 * nothing jumps as a page turns; what the tallest one leaves free between
 * the top line and the foot's dots stands half above, on the step of 8 under
 * the half. One page, whose foot has no
 * dots: its upper half is room too, and the room above and below the tiles
 * differs by one step at most. NULL, or what is wrong. */
static const char *room_fault(int canvas_h, const quick_plan *p)
{
	const int to_foot = canvas_h - QUICK_PEEK - QUICK_DOTS_H - QUICK_TOP_H;
	int first = -1, most = 0;

	for (int pg = 0; pg < p->pages; pg++) {
		int top = -1, bottom = 0;
		for (int i = 0; i < p->n; i++) {
			const quick_place *a = &p->at[i];
			if (a->page != pg) continue;
			if (top < 0 || a->y < top) top = a->y;
			if (a->y + a->h > bottom) bottom = a->y + a->h;
		}
		if (top < 0) continue;
		const int above = top - QUICK_TOP_H;
		if (p->pages > 1) {
			if (first < 0) first = above;
			if (above != first) return "a page begins higher or lower than the first one";
			if (bottom - top > most) most = bottom - top;
		} else {
			const int below = QUICK_TOP_H + to_foot + QUICK_DOTS_H / 2 - bottom;
			if (above - below > 8 || below - above > 8)
				return "one page's room above its tiles and below them differ by more than a step";
		}
	}
	if (p->pages > 1 && first != (to_foot > most ? (to_foot - most) / 16 * 8 : 0))
		return "the pages do not begin where the tallest one stands in the middle";
	return NULL;
}

/* Every tile that is given stands on the sheet, in the order it was given:
 * never on an earlier page than the one before it, and from left to right in
 * its row. NULL, or what is wrong. */
static const char *order_fault(const quick_item *it, int n, const quick_plan *p)
{
	int page = 0;

	if (p->n != n) return "a tile that the handheld has is not on the sheet";
	for (int k = 0; k < n; k++) {
		const quick_place *a = NULL;
		for (int i = 0; i < p->n; i++)
			if (p->at[i].id == it[k].id) a = &p->at[i];
		if (!a) return "a tile that the handheld has is not on the sheet";
		if (a->page < page) return "a tile stands on an earlier page than the one before it";
		page = a->page;
		for (int m = 0; m < k; m++)
			for (int i = 0; i < p->n; i++)
				if (p->at[i].id == it[m].id && p->at[i].page == a->page && p->at[i].row == a->row && p->at[i].x > a->x)
					return "a row's tiles are not in the card's order";
	}
	return NULL;
}

/* Wi-Fi's adapter taken out of an R36S, and put in again: Appearance and Auto
 * Off are there each time */
static void without_wifi(void)
{
	const unsigned r36s = P_SONG | P_NIGHT | P_GAMES | P_SHARE;
	quick_item it[QUICK_TILES];
	quick_plan p;

	for (int c = 0; c < CANVASES; c++)
		for (int k = 0; k < 4; k++) {
			const unsigned parts = r36s | (k & 1 ? P_WIFI : 0) | (k & 2 ? P_CABLE : 0);
			const int n = card(parts, it);
			bool looks = false, off = false;
			char line[160];

			(void)quick_layout(CANVAS[c][0], CANVAS[c][1], it, n, &p);
			for (int i = 0; i < p.n; i++) {
				looks |= p.at[i].id == QUICK_APPEARANCE;
				off |= p.at[i].id == QUICK_AUTO_OFF;
			}
			snprintf(line, sizeof line, "canvas %dx%d, an R36S %s Wi-Fi%s: Appearance and Auto Off are there (%d of %d tiles)",
			         CANVAS[c][0], CANVAS[c][1], k & 1 ? "with" : "without", k & 2 ? ", on a computer" : "", p.n, n);
			ck(looks && off && p.n == n, line);
		}
}

/* Every set of parts, every canvas, no long name, one, and each pair; and
 * with no long name and with one, every state's word long */
static void every_card(void)
{
	quick_item it[QUICK_TILES], base[QUICK_TILES];
	quick_plan p;
	char line[200];
	int plans = 0, bad = 0, uneven[3] = { 0 }, of[3] = { 0 };
	int one = 0, more = 0, off = 0;

	for (int c = 0; c < CANVASES; c++)
		for (unsigned parts = 0; parts <= PARTS_ALL; parts++) {
			int n = card(parts, base);
			for (int a = -1; a < n; a++)
				for (int b = a < 0 ? -1 : a; b < n; b++)
					for (int says = 0; says < (b > a ? 1 : 2); says++) {
						memcpy(it, base, sizeof it);
						/* One long word, and two words that are long together */
						if (a >= 0 && !it[a].level && !it[a].song) { it[a].name_w = LONG_W; it[a].two_w = LONG_W; }
						if (b > a && !it[b].level && !it[b].song) { it[b].name_w = LONG_W; it[b].two_w = LONG_W / 2; }
						for (int k = 0; says && k < n; k++)
							if (it[k].say_w) it[k].say_w = SAY_LONG;
						plans++;
						bool ok = quick_layout(CANVAS[c][0], CANVAS[c][1], it, n, &p);
						const char *fault = quick_plan_fault(CANVAS[c][0], CANVAS[c][1], it, n, &p);
						if (!fault) fault = order_fault(it, n, &p);
						of[(a >= 0) + (b > a)]++;
						if (ok && !fault) {
							const char *room = room_fault(CANVAS[c][1], &p);
							uneven[(a >= 0) + (b > a)] += p.uneven > 0;
							if (p.pages == 1) one++; else more++;
							if (room && off++ < 6) {
								describe(line, sizeof line, c, parts, a, b, says, room);
								printf("  FAIL %s\n", line);
							}
							continue;
						}
						if (bad++ < 12) {
							describe(line, sizeof line, c, parts, a, b, says, fault);
							printf("  FAIL %s\n", line);
						}
					}
		}
	checks++;
	if (bad) { fails++; printf("  FAIL %d of %d cards break a rule\n", bad, plans); }
	else printf("  %d cards: every tile there in its order, no hole, no cut name or word, nothing off the page\n", plans);
	checks++;
	if (off) { fails++; printf("  FAIL %d cards have a page's tiles at a wrong height\n", off); }
	else printf("  %d cards of one page: the room above the tiles and below them within a step; %d with pages: every page begins at one height\n", one, more);
	/* A row that shares its width is no fault; how often it comes is said,
	 * so a change that makes it common is seen */
	for (int k = 0; k < 3; k++) printf("  with %d long names: %d of %d cards have a row of fewer tiles\n", k, uneven[k], of[k]);
}

/* The cursor: every tile is reached from the first of its page, a step
 * stays on the page, and a step that goes somewhere comes back to its row */
static void cursor_walks(void)
{
	quick_item it[QUICK_TILES];
	quick_plan p;
	int bad = 0;

	for (int c = 0; c < CANVASES; c++)
		for (unsigned parts = 0; parts <= PARTS_ALL; parts++) {
			int n = card(parts, it);
			if (!quick_layout(CANVAS[c][0], CANVAS[c][1], it, n, &p)) continue;
			for (int pg = 0; pg < p.pages; pg++) {
				bool seen[QUICK_TILES] = { false };
				int todo[QUICK_TILES], nt = 0;
				for (int i = 0; i < p.n; i++)
					if (p.at[i].page == pg) { todo[nt++] = i; seen[i] = true; break; }
				while (nt) {
					int at = todo[--nt];
					static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
					for (int d = 0; d < 4; d++) {
						int to = quick_step(&p, at, D[d][0], D[d][1]);
						if (to < 0) continue;
						if (p.at[to].page != pg) bad++;
						if (D[d][0] && p.at[to].row != p.at[at].row) bad++;
						int back = quick_step(&p, to, -D[d][0], -D[d][1]);
						if (back < 0 || p.at[back].row != p.at[at].row) bad++;
						if (!seen[to]) { seen[to] = true; todo[nt++] = to; }
					}
				}
				for (int i = 0; i < p.n; i++)
					if (p.at[i].page == pg && !seen[i]) bad++;
			}
		}
	ck(bad == 0, "the cursor reaches every tile, stays on its page and comes back to its row");
}

/* Up or Down from a tile that covers a whole row (a level, the song): the
 * first tile of the row it goes to, not the one that is a unit wider than it
 * because the columns share the width in whole units. On the canvases, and on
 * every width there could be. */
static void full_row_to_first(void)
{
	quick_item it[QUICK_TILES];
	quick_plan p;
	int bad = 0, steps = 0;

	for (int c = -CANVASES; c <= 1920 - 960; c++) {
		const int w = c < 0 ? CANVAS[c + CANVASES][0] : 960 + c, h = c < 0 ? CANVAS[c + CANVASES][1] : 768;

		for (int without = -1; without < 32; without++) {
			const unsigned parts = without < 0 ? PARTS_ALL : PARTS_ALL & ~(1u << without);
			int n = card(parts, it);

			if ((without >= 0 && parts == PARTS_ALL) || !quick_layout(w, h, it, n, &p)) continue;
			for (int i = 0; i < p.n; i++) {
				int beside = 0;

				for (int k = 0; k < p.n; k++) beside += k != i && p.at[k].page == p.at[i].page && p.at[k].row == p.at[i].row;
				for (int dy = -1; !beside && dy < 2; dy += 2) {
					int to = quick_step(&p, i, 0, dy);

					if (to < 0) continue;
					steps++;
					if (quick_step(&p, to, -1, 0) >= 0 && bad++ < 4)
						printf("  FAIL %d wide: from the full row %d to a tile that is not the first of row %d\n", w,
						       p.at[i].row, p.at[to].row);
				}
			}
		}
	}
	ck(steps > 1000 && bad == 0, "up and down from a tile of a whole row go to the first tile of the next");
}

static int at_id(const quick_plan *p, quick_id id)
{
	for (int i = 0; i < p->n; i++)
		if (p->at[i].id == id) return i;
	return -1;
}

/* Game Volume beside Volume, on every card and canvas, against the same card
 * without it: as many pages, every other tile where it was, the two halves
 * equal and as high as the row, and up and down through both of them */
static void split_row(void)
{
	quick_item it[QUICK_TILES + 1], with[QUICK_TILES + 1];
	quick_plan a, b;
	int bad = 0, moved = 0, halves = 0, order = 0, cards = 0, cut = 0;

	for (int c = 0; c < CANVASES; c++)
		for (unsigned parts = 0; parts <= PARTS_ALL; parts++) {
			const int n = card(parts, it);
			int m = 0;

			for (int k = 0; k < n; k++) {
				with[m++] = it[k];
				if (it[k].id != QUICK_VOLUME) continue;
				with[m++] = (quick_item){ .id = QUICK_GAMEVOL, .level = true, .beside = true, .name_w = SHORT_W,
				                          .two_w = SHORT_W, .say_w = SAY_W };
			}
			cards++;
			if (!quick_layout(CANVAS[c][0], CANVAS[c][1], it, n, &a)
			    || !quick_layout(CANVAS[c][0], CANVAS[c][1], with, m, &b)) { bad++; continue; }
			moved += a.pages != b.pages || b.n != a.n + 1;
			for (int i = 0; i < a.n; i++) {
				const quick_place *was = &a.at[i], *is = &b.at[at_id(&b, was->id)];

				if (was->id == QUICK_VOLUME) continue;
				moved += was->x != is->x || was->y != is->y || was->w != is->w || was->h != is->h
				      || was->page != is->page || was->form != is->form || was->row != is->row;
			}
			const int l = at_id(&b, QUICK_VOLUME), g = at_id(&b, QUICK_GAMEVOL), w = at_id(&a, QUICK_VOLUME);
			const int br = at_id(&b, QUICK_BRIGHTNESS), under = quick_step(&a, w, 0, 1);
			const quick_place *v = &b.at[l], *gv = &b.at[g], *whole = &a.at[w];
			const int d = v->w - gv->w;

			halves += v->x != whole->x || gv->x + gv->w != whole->x + whole->w || v->y != whole->y || gv->y != whole->y
			       || v->h != whole->h || gv->h != whole->h || d > 1 || d < -1 || gv->x != v->x + v->w + QUICK_GAP;
			order += quick_step(&b, br, 0, 1) != l || quick_step(&b, l, 0, 1) != g || quick_step(&b, g, 0, -1) != l
			      || quick_step(&b, l, 0, -1) != br;
			if (under < 0) { order += quick_step(&b, g, 0, 1) >= 0; continue; }
			const int next = quick_step(&b, g, 0, 1);
			order += next < 0 || b.at[next].row != a.at[under].row;
			/* from every tile of the row under them */
			for (int i = 0; next >= 0 && i < b.n; i++)
				if (b.at[i].page == b.at[next].page && b.at[i].row == b.at[next].row) order += quick_step(&b, i, 0, -1) != g;
			for (int k = 0; k < m; k++)
				if (with[k].id == QUICK_GAMEVOL) with[k].say_w = gv->w;
			cut += quick_plan_fault(CANVAS[c][0], CANVAS[c][1], with, m, &b) == NULL;
		}
	ck(cards > 0 && !bad, "Volume's row in two halves lays out on every card");
	ck(!moved, "...with as many pages, and no other tile moves");
	ck(!halves, "...the halves equal, with the gap between them, at the row's own place and height");
	ck(!order, "...and up and down go through both: Brightness, Volume, Game Volume, the tiles, and back the same way");
	ck(!cut, "red: a level's word cut in its half");
}

static void words(void)
{
	int bad = 0;
	for (int i = 0; i < QUICK_TILES; i++) {
		const char *w = quick_id_word((quick_id)i);
		if (!w[0] || quick_id_parse(w) != (quick_id)i) bad++;
	}
	ck(bad == 0, "every tile has a word for the card, and the word reads back");
	ck(quick_id_parse("no-such-tile") == QUICK_TILES && quick_id_parse(NULL) == QUICK_TILES, "an unknown word is no tile");
}

/* The order is independent of the tile registry and of what is plugged in.
 * A radio can be Wi-Fi alone, Bluetooth alone, both or neither. File
 * Transfer is absent over games and Share Screen needs its helper. Use the
 * cable bit for USB at home and the developer bit for the game mixer. */
static void usb_cards(void)
{
	quick_item it[QUICK_TILES];
	quick_plan p;
	int bad = 0, plans = 0;

	for (int c = 0; c < CANVASES; c++)
		for (unsigned parts = 0; parts <= PARTS_ALL; parts++) {
			const int w = CANVAS[c][0], h = CANVAS[c][1];
			const bool wifi = parts & P_WIFI, bt = parts & P_BT, home = parts & P_CABLE;
			const bool mix = parts & P_DEV, music = parts & P_SONG;
			const quick_id partner = parts & P_RUMBLE ? QUICK_RUMBLE : QUICK_MUTE;
			int n = 0, at[QUICK_TILES];

			if (parts & P_SONG) it[n++] = item(QUICK_SONG, SHORT_W, SHORT_W);
			if (parts & P_LIGHTS) it[n++] = item(QUICK_LIGHTS, SHORT_W, SHORT_W);
			if (parts & P_RECORD) it[n++] = item(QUICK_RECORD, SHORT_W, SHORT_W);
			if (parts & P_GAMES) it[n++] = item(QUICK_SHARE_GAMES, SHORT_W, SHORT_W);
			if (parts & P_NETWORK) it[n++] = item(QUICK_NETWORK, SHORT_W, SHORT_W);
			it[n++] = item(QUICK_AUTO_OFF, NAME_PT, 250);
			it[n++] = item(QUICK_APPEARANCE, LONG_W, LONG_W);
			it[n++] = item(QUICK_LOCK, SHORT_W, SHORT_W);
			it[n++] = item(QUICK_VOLUME, SHORT_W, SHORT_W);
			if (mix) it[n++] = item(QUICK_GAMEVOL, SHORT_W, SHORT_W);
			if (home) it[n++] = item(QUICK_TRANSFER, SHORT_W, SHORT_W);
			else it[n++] = item(QUICK_PLAYER2, SHORT_W, SHORT_W);
			if (parts & P_SHARE) it[n++] = item(QUICK_SHARE_SCREEN, LONG_W, LONG_W / 2);
			if (wifi) it[n++] = item(QUICK_WIFI, SHORT_W, SHORT_W);
			if (wifi && !bt) it[n++] = item(QUICK_WIFI_INFO, SHORT_W, SHORT_W);
			if (bt) it[n++] = item(QUICK_BLUETOOTH, SHORT_W, SHORT_W);
			it[n++] = item(QUICK_POWER, SHORT_W, SHORT_W);
			it[n++] = item(partner, SHORT_W, SHORT_W);
			it[n++] = item(QUICK_BRIGHTNESS, SHORT_W, SHORT_W);
			if (parts & P_NIGHT) it[n++] = item(QUICK_NIGHT, SHORT_W, SHORT_W);

			plans++;
			const int width = w - 2 * QUICK_MARGIN;
			const int pages = n <= 6 ? 1 : 1 + (n - 6 + 5) / 6;
			if (!quick_usb_layout(w, h, it, n, &p) || room_fault(h, &p) || p.n != n || p.pages != pages) {
				bad++;
				continue;
			}
			/* Every row, including a lone last tile. The two level rows
			 * occupy places 2 and 3 only on the first page. */
			for (int i = 0; i < n; i++) {
				const quick_place *q = &p.at[i];
				at[q->id] = i;
				if (q->page != i / 6) bad++;
				if (i == 2 || i == 3) {
					if (q->id != (i == 2 ? QUICK_BRIGHTNESS : QUICK_VOLUME) || q->row != i - 1
					    || q->form != QUICK_FORM_PILL || q->w != width || q->h != QUICK_PILL_H) bad++;
					continue;
				}
				if (q->row != (i < 6 ? (i < 2 ? 0 : 3) : i % 6 / 2)
				    || q->w != (width - QUICK_GAP + i % 2) / 2
				    || q->x != QUICK_MARGIN + (i % 2) * ((width + QUICK_GAP) / 2)) bad++;
				if (i % 2 && quick_step(&p, i - 1, 1, 0) != i) bad++;
				if (i % 2 == 0 && i >= 6 && i % 6 && quick_step(&p, i - 2, 0, 1) != i) bad++;
			}
			if (p.at[0].id != (music ? QUICK_SONG : parts & P_NIGHT ? QUICK_NIGHT : partner)
			    || ((parts & P_NIGHT) && at[QUICK_NIGHT] != (int)music)
			    || p.at[at[partner]].page != (int)music
			    || quick_step(&p, 0, 0, 1) != 2 || quick_step(&p, 2, 0, 1) != 3
			    || quick_step(&p, 3, 0, 1) != 4 || quick_step(&p, 4, 0, -1) != 3
			    || (mix && (at[QUICK_GAMEVOL] != 5 || quick_step(&p, 5, 0, -1) != 3))
			    || (home && (parts & P_NIGHT) && at[QUICK_TRANSFER] != 4)
			    || (home && (parts & P_NIGHT) && (parts & P_SHARE) && at[QUICK_SHARE_SCREEN] != 5 + mix)
			    || (wifi && at[QUICK_WIFI] > at[bt ? QUICK_BLUETOOTH : QUICK_WIFI_INFO])
			    || (wifi && at[QUICK_WIFI] > at[QUICK_LOCK]) || (bt && at[QUICK_BLUETOOTH] > at[QUICK_LOCK])
			    || at[QUICK_LOCK] > at[QUICK_POWER] || at[QUICK_POWER] > at[QUICK_APPEARANCE]
			    || at[QUICK_APPEARANCE] > at[QUICK_AUTO_OFF]
			    || (music && (at[partner] < at[QUICK_POWER] || at[partner] > at[QUICK_AUTO_OFF]))
			    || ((parts & P_LIGHTS) && at[QUICK_LIGHTS] < at[QUICK_AUTO_OFF])
			    || ((parts & P_RECORD) && at[QUICK_RECORD] < at[QUICK_AUTO_OFF])
			    || (!home && at[QUICK_PLAYER2] < at[QUICK_AUTO_OFF])
			    || ((parts & P_NETWORK) && at[QUICK_NETWORK] < at[QUICK_AUTO_OFF])
			    || ((parts & P_GAMES) && at[QUICK_SHARE_GAMES] != n - 1)) bad++;
		}
	printf("  %d USB cards, %d failed\n", plans, bad);
	ck(!bad, "USB: packed pairs, both original levels on page one, Music first when present, all extras reachable");
	/* Break a good plan without changing the set of tiles. */
	const int w = 1024, h = 768;
	const quick_item sample[] = {
		item(QUICK_SONG, 0, 0), item(QUICK_NIGHT, SHORT_W, SHORT_W), item(QUICK_BRIGHTNESS, 0, 0),
		item(QUICK_VOLUME, 0, 0), item(QUICK_TRANSFER, SHORT_W, SHORT_W), item(QUICK_SHARE_SCREEN, SHORT_W, SHORT_W),
		item(QUICK_RUMBLE, SHORT_W, SHORT_W),
	};
	const int n = (int)(sizeof sample / sizeof sample[0]);
	ck(quick_usb_layout(w, h, sample, n, &p) && p.pages == 2 && p.at[6].id == QUICK_RUMBLE, "a lone Rumble on page two");
	quick_plan cut = p;
	cut.at[6].w = w - 2 * QUICK_MARGIN;
	ck(quick_plan_fault(w, h, sample, n, &cut) != NULL, "red: one button takes an entire row");
	cut = p;
	cut.at[6].row++;
	ck(quick_plan_fault(w, h, sample, n, &cut) != NULL, "red: page two skips a row");
	cut = p;
	cut.at[0].id = QUICK_NIGHT;
	cut.at[1].id = QUICK_SONG;
	ck(quick_plan_fault(w, h, sample, n, &cut) != NULL, "red: Music appears second");
	cut = p;
	cut.at[3].w /= 2;
	ck(quick_plan_fault(w, h, sample, n, &cut) != NULL, "red: the master volume was shortened");
	quick_item film[QUICK_TILES];
	memcpy(film, sample, sizeof sample);
	film[0].song = false;
	ck(quick_usb_layout(w, h, film, n, &p) && p.at[0].id == QUICK_NIGHT && p.at[1].id == QUICK_RUMBLE
	   && p.at[6].id == QUICK_SONG && p.at[6].form == QUICK_FORM_SONG, "a film keeps MP4 after the original first page");
}

int main(void)
{
	rules_are_red();
	longest_words();
	without_wifi();
	every_card();
	cursor_walks();
	full_row_to_first();
	split_row();
	words();
	usb_cards();
	printf("check-quick: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
