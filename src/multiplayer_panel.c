/* SPDX-License-Identifier: GPL-3.0-only */
#include "multiplayer_panel.h"
#include "codepage.h"
#include "design.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/panel.h"
#include "ds/sysart.h"
#include "home.h"
#include "i18n.h"
#include "keyhints.h"
#include "linebreak.h"
#include "meshart.h"
#include "panel.h"
#include "platform.h"
#include "private.h"
#include "quickart_tex.h"
#include "theme.h"
#include "tourdraw.h"
#include "ui.h"

#include <string.h>

/* The selected title slides only after the first pause, as on the shelf. */
static struct { int sel; float from; unsigned at, since; } focus = { .sel = -1 };

void multiplayer_panel_fresh(void)
{
	focus.sel = -1;
	focus.since = anim_now();
}

#ifdef ZYPEROS_DESK
void multiplayer_panel_aged(unsigned ms) { focus.since = anim_now() - ms; }
#endif

static float cursor(unsigned now)
{
	float t = (float)(now - focus.at) / DS_MS_QUICK;
	return t >= 1 ? (float)focus.sel : focus.from + (focus.sel - focus.from) * ds_out(t);
}

/* The grounds of `shown` rows `h` high from `top`, the first of them the list's
 * `from`, and the one that glides to the selected */
static void grounds(SDL_Renderer *r, const ds_page_frame *f, int top, int h, int pitch, int shown, int from, int n, int sel, unsigned now)
{
	SDL_Rect row = { f->x0, top, f->body.w, h };
	float at;

	if (sel != focus.sel) {
		focus.from = focus.sel < 0 || focus.sel >= n ? (float)sel : cursor(now);
		focus.sel = sel;
		focus.at = now;
	}
	for (int i = 0; i < shown; i++) {
		row.y = top + pitch * i;
		ui_round_rect(r, &row, DS_RADIUS_ROW, ui_col(theme()->raised, 255));
	}
	at = cursor(now) - (float)from;
	if (at < 0 || at > shown - 1) at = at < 0 ? 0 : shown - 1;
	row.y = top + (int)(at * pitch + 0.5f);
	ui_round_rect(r, &row, DS_RADIUS_ROW, ui_col(theme()->accent, 255));
}

static void title_line(SDL_Renderer *r, int face, const char *s, int x, int y, int w, bool active, unsigned since, SDL_Color ink)
{
	TTF_Font *f = ui_font(face);
	char buf[512];
	if (active && ui_text_width(f, s) > w) {
		ui_text_marquee(r, f, s, x, ui_cap_y(f, y), w, since, ink);
	} else {
		ui_fit_text(f, s, buf, sizeof buf, w);
		ui_text(r, f, buf, x, ui_cap_y(f, y), -1, ink);
	}
}

/* The page's instruction and its supporting line, fitted with the same line
 * breaker as File Transfer */
typedef struct { char lines[2][3][LB_LINE]; int count[2], gap, height; } page_note;

static page_note note_fit(const menu_row *note, int w)
{
	const char *text[] = { note->label, note->value };
	page_note n = {0};
	for (int i = 0; i < 2; i++)
		if (text[i] && *text[i]) n.count[i] = ui_sentence_lines(ui_font(UI_F_META), text[i], w, 3, n.lines[i]);
	n.gap = n.count[0] && n.count[1] ? DS_GRID : 0;
	n.height = (n.count[0] + n.count[1]) * DS_LINE_META + n.gap;
	return n;
}

static void note_draw(SDL_Renderer *r, const menu_row *note, page_note *n, int y)
{
	for (int i = 0; i < 2; i++) {
		for (int j = 0; j < n->count[i]; j++, y += DS_LINE_META)
			ui_text(r, ui_font(UI_F_META), n->lines[i][j], ZYPEROS_SCREEN_W / 2, ui_line_y(UI_F_META, y), 0,
			        i ? UI_TEXT_DIM : UI_TEXT_SOFT);
		if (n->count[i] > 1) ui_fit_drawn(i ? note->value : note->label);
		if (!i) y += n->gap;
	}
}

/* Two rows per host in the snapshot: its name, then the trusted local system
 * tag and its game's title. The remote text selects no art. */
static void rooms(SDL_Renderer *r, const ds_page_frame *f, const menu_row *rows, int n, int sel, const menu_row *note, unsigned now)
{
	const ds_theme *th = theme();
	page_note under = note_fit(note, f->body.w);
	const int h = ui_font_line(UI_F_MENU) + ui_font_line(UI_F_META) + 2 * DS_GRID;
	int top = f->body_y, end = f->foot_y - HOT_FOOT + DS_GRID - under.height, available = end - 2 * DS_GRID - top;
	int gap = DS_LIST_ROW_GAP;
	if (n < 1 || sel < 0 || sel >= n) return;
	/* As many rows as fit, and the one under the cursor among them */
	const int pitch = h + gap, fit = (available + gap) / pitch;
	const int shown = n < fit ? n : fit, from = sel < shown ? 0 : sel - shown + 1;
	grounds(r, f, top, h, pitch, shown, from, n, sel, now);
	for (int i = from; i < from + shown; i++) {
		const menu_row *host = rows + 2 * i, *game = host + 1;
		const int cy = top + pitch * (i - from) + h / 2, inset = 3 * DS_GRID;
		const int art = h - 2 * DS_GRID, x = f->x0 + inset + art + inset;
		const int width = f->x1 - inset - x;
		const SDL_Color ink = i == sel ? ui_col(th->on_accent, 255) : UI_TEXT;
		ds_sysart_draw(r, home_art_key(game->label), f->x0 + inset, cy, art, 255);
		title_line(r, UI_F_MENU, host->label, x, cy - DS_LINE_META / 2, width, false, 0, ink);
		title_line(r, UI_F_META, game->value, x, cy + DS_LINE_MENU / 2 - DS_GRID / 2, width, i == sel, now - focus.at,
		           i == sel ? ink : UI_TEXT_DIM);
	}
	note_draw(r, note, &under, end);
}

/* A drawing's middle and its words' left, from the row's: the first page's list's */
#define LOST_ART  (9 * DS_GRID)
#define LOST_TEXT (17 * DS_GRID)

static void path_draw(SDL_Renderer *r, int x, int end, int cy, bool live, unsigned now)
{
	const int pitch = 3 * DS_GRID, w = 3 * DS_GRID / 2, h = DS_GRID;
	int offset = live ? (int)(now % 1100) * pitch / 1100 : 0;
	for (int at = x + offset - pitch; at < end; at += pitch) {
		int l = at < x ? x : at, right = at + w > end ? end : at + w;
		if (right - l >= h)
			ui_round_rect(r, &(SDL_Rect){ l, cy - h / 2, right - l, h }, h / 2,
			              ui_col(live ? theme()->accent_ink : theme()->track, 255));
	}
}

/* Use the same handheld, phone and keyed art as the other network pages.
 * The far device stays faint until it joins, and nothing goes between two
 * that are held. No texture work on a game frame. */
static void pair_art(SDL_Renderer *r, const char *mark, int cx, int cy, int reach, unsigned look, unsigned now)
{
	const bool live = look & MP_PAGE_LIVE, moves = live && !(look & MP_PAGE_HELD);
	int cell = reach < 200 ? 6 : 8;
	int before = reach - 10 * cell - DS_GRID, after = 6 * cell + DS_GRID;
	path_draw(r, cx - before, cx - after, cy, moves, now);
	path_draw(r, cx + after, cx + before, cy, moves, now);
	meshart_draw(r, MA_HANDHELD, &(SDL_Rect){ cx - reach, cy, 0, 0 }, cell, 255);
	meshart_draw(r, look & MP_PAGE_PHONE ? MA_PHONE : MA_HANDHELD,
	             &(SDL_Rect){ cx + reach, cy, 0, 0 }, cell, live ? 255 : 118);
	quickart_draw(r, quickart_at(mark), QUICKART_COLOR, cx, cy, 12 * cell, 255);
}

/* This game stands still for the other handheld. That one is gone: the two
 * and what was between them, then what the player can do, as the first page's
 * rows, and the selected one's words. Or it is there, and the game goes on by
 * itself: the two, and what lets it. */
static void stands_still(SDL_Renderer *r, const ds_page_frame *f, const menu_row *rows, int n, int sel, const char *way,
                         const menu_row *note, unsigned look, unsigned now)
{
	if (look & MP_PAGE_HELD) {
		const int start = f->body_y - 4 * DS_GRID, end = f->foot_y - DS_HINTS_ROW / 2, scene = 24 * 8, gap = 6 * DS_GRID;
		page_note under = note_fit(note, f->body.w);
		const int top = start + (end - start - scene - gap - under.height) / 2;

		if (look & MP_PAGE_LOST)
			meshart_lost(r, &(SDL_Rect){ f->x0, top, f->body.w, scene }, scene / 24, !strcmp(way, "cable"), now - focus.since);
		else pair_art(r, way, ZYPEROS_SCREEN_W / 2, top + scene / 2, 31 * DS_GRID, look, now);
		note_draw(r, note, &under, top + scene + gap);
		return;
	}
	const int cell = 6, scene = 24 * cell, h = DS_QUICK_ART, pitch = h + DS_LIST_ROW_GAP;
	const int end = f->foot_y - HOT_FOOT + DS_GRID, list = n * pitch - DS_LIST_ROW_GAP;
	page_note under = note_fit(note, f->body.w);
	/* Two lines of words have their place also where a row has one, so nothing moves with the cursor */
	const int words = under.height > 2 * DS_LINE_META ? under.height : 2 * DS_LINE_META;
	/* The two stand as near to the heading as to the rows */
	const int start = f->body_y - 4 * DS_GRID, air = (end - start - scene - list - words) / 3;
	const int top = start + scene + (air > 0 ? air : 0);

	meshart_lost(r, &(SDL_Rect){ f->x0, start, f->body.w, scene }, cell, !strcmp(way, "cable"), now - focus.since);
	grounds(r, f, top, h, pitch, n, 0, n, sel, now);
	for (int i = 0; i < n; i++) {
		const int cy = top + pitch * i + h / 2, x = f->x0 + LOST_TEXT;

		quickart_draw(r, quickart_at(rows[i].value), i == sel ? QUICKART_LIT : QUICKART_COLOR, f->x0 + LOST_ART, cy, DS_QUICK_ART, 255);
		title_line(r, UI_F_MENU, rows[i].label, x, cy, f->x1 - 3 * DS_GRID - x, i == sel, now - focus.at,
		           i == sel ? ui_col(theme()->on_accent, 255) : UI_TEXT);
	}
	/* as far from the rows as from the keys */
	note_draw(r, note, &under, top + list + (f->foot_y - DS_HINTS_ROW / 2 - top - list - under.height) / 2);
}

static void game_line(SDL_Renderer *r, const ds_page_frame *f, const menu_row *game, int cy, unsigned now, unsigned look)
{
	if (!game->label || !*game->label) return;
	const char *art = game->value ? home_art_key(game->value) : NULL;
	int inset = art ? 9 * DS_GRID : 0;
	int w = ui_text_width(ui_font(UI_F_MENU), game->label) + inset;
	int maxw = f->body.w - 2 * DS_SECTION;
	if (w > maxw) w = maxw;
	int x = f->x0 + (f->body.w - w) / 2;
	if (look & MP_PAGE_COUNT) {
		float line = (float)(look >> MP_TIME_SHIFT) / DS_MS_HOLD_DEMO;
		SDL_FRect ring = { x - DS_SECTION, cy - 5 * DS_GRID, w + 2 * DS_SECTION, 10 * DS_GRID };
		tour_demo_ring(r, &ring, DS_RADIUS_ROW, 0.0f, 0.0f, line);
	}
	if (art) ds_sysart_draw(r, art, x, cy, 7 * DS_GRID, 255);
	title_line(r, UI_F_MENU, game->label, x + inset, cy, w - inset, true, now, UI_TEXT);
}

static void digits(SDL_Renderer *r, const char *code, int cx, int y)
{
	const int group = 4 * HOT_CELL_H + 3 * HOT_CELL_GAP, gap = 6 * DS_GRID;
	if (strlen(code) == 4) codepage_cells(r, cx - group / 2, y, group, HOT_CELL_H, code);
	else if (strlen(code) == 9 && code[4] == ' ') {
		char left[5] = {0};
		memcpy(left, code, 4);
		codepage_cells(r, cx - group - gap / 2, y, group, HOT_CELL_H, left);
		codepage_cells(r, cx + gap / 2, y, group, HOT_CELL_H, code + 5);
	}
}

/* The printed MENU glyph and the actual localized row names stay in
 * the closing snapshot. The last line is the guest's connection choice. */
static int guest_path(SDL_Renderer *r, const ds_page_frame *f, const menu_row *guest, int end)
{
	if (!guest->label || !guest->value) return end;
	const int cx = ZYPEROS_SCREEN_W / 2;
	TTF_Font *font = ui_font(UI_F_META);
	char lines[3][LB_LINE];
	int count = ui_balance_lines(font, guest->label, f->body.w, 3, lines);
	int top = end - (count + 1) * DS_LINE_META - DS_GRID;
	for (int i = 0; i < count; i++)
		ui_text(r, font, lines[i], cx, ui_line_y(UI_F_META, top + i * DS_LINE_META), 0, UI_TEXT);
	if (count > 1) ui_fit_drawn(guest->label);
	const int y = end - DS_LINE_META;
	ui_text(r, font, guest->value, cx, ui_line_y(UI_F_META, y), 0, ui_col(theme()->accent_ink, 255));
	return top - DS_GRID;
}

static void detail(SDL_Renderer *r, const ds_page_frame *f, const menu_row *rows, unsigned look, unsigned now)
{
	const char *code = rows[MP_ART].value, *art = rows[MP_ART].label;
	const int cx = ZYPEROS_SCREEN_W / 2, top = f->body_y;
	const int end = guest_path(r, f, &rows[MP_GUEST], f->foot_y - HOT_FOOT);
	const int mid = (top + end) / 2;
	const bool number = code && *code, game = rows[MP_GAME].label && *rows[MP_GAME].label;
	const bool guide = rows[MP_GUEST].label != NULL;
	const int art_y = (number || game) ? top + (guide ? 8 : 11) * DS_GRID : mid - 6 * DS_GRID;
	if (look & MP_PAGE_SINGLE)
		quickart_draw(r, quickart_at(art), QUICKART_COLOR, cx, art_y, 26 * DS_GRID, 255);
	else pair_art(r, art, cx, art_y, (guide ? 24 : 31) * DS_GRID, look, now);
	const int body = art_y + (guide ? 9 : 13) * DS_GRID;
	int y;
	if (number) {
		int row = body + 2 * DS_GRID;
		digits(r, code, cx, row);
		y = row + HOT_CELL_H;
	} else if (game) {
		game_line(r, f, rows + MP_GAME, body + 5 * DS_GRID, now, look);
		y = body + 10 * DS_GRID;
		if (look & MP_PAGE_BAR) {
			const int w = f->body.w - 2 * DS_SECTION;
			y += DS_GRID;
			ds_bar(r, f->x0 + DS_SECTION, y, w, (int)((long)w * (look >> MP_TIME_SHIFT) / MP_BAR_FULL), 255);
			y += DS_BAR + DS_GRID;
		}
	} else y = body;
	/* Under the illustration */
	page_note under = note_fit(&rows[MP_NOTE], f->body.w);
	note_draw(r, &rows[MP_NOTE], &under, y + (end - y - under.height) / 2);
}

void multiplayer_panel(app *a, const char *heading, const menu_row *rows, int n, int sel, unsigned look, mm_pose pose)
{
	const SDL_Rect screen = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
	const unsigned now = anim_now();
	if (n < MP_FIRST) return;
	bool posed = (pose.scale != 1.0f || pose.alpha != 1.0f) && panel_pass_begin(a);
	/* Apply the same rule to the live rows and the closing snapshot.
	 * The list has the other handhelds' names. */
	const char *code = rows[MP_ART].value;
	if ((look & (MP_PAGE_PRIVATE | MP_PAGE_ROOMS)) || (code && *code)) private_mark();
	codepage_state st = look & MP_PAGE_WARN ? CODEPAGE_WARN : look & MP_PAGE_WAIT ? CODEPAGE_WAITS :
	                    look & MP_PAGE_LIVE ? CODEPAGE_HERE : CODEPAGE_STILL;
	ds_page_frame f = codepage_page(a, heading, rows[MP_HEAD].label, st, now);
	if (look & MP_PAGE_ROOMS) rooms(a->r, &f, rows + MP_FIRST, (n - MP_FIRST) / 2, sel, &rows[MP_NOTE], now);
	else if (look & (MP_PAGE_LOST | MP_PAGE_HELD))
		stands_still(a->r, &f, rows + MP_FIRST, n - MP_FIRST, sel, rows[MP_ART].label, &rows[MP_NOTE], look, now);
	else detail(a->r, &f, rows, look, now);
	ds_panel_legend(a->r, rows[MP_HEAD].value, f.x0, f.x1, f.foot_y);
	if (posed) panel_pass_end(a, &screen, pose);
}

void multiplayer_panel_held(app *a, const char *status, const char *line, bool cable, bool there)
{
	const key_hint keys[] = { { "X", T(S_GAMEMENU_QUIT) } };
	const char *hints = g_tiles_hints ? keyhints_legend(keys, 1) : "";     /* none while it takes none (ask_settle) */
	menu_row rows[MP_FIRST] = {0};

	rows[MP_HEAD] = (menu_row){ status, hints, false };
	rows[MP_ART].label = cable ? "cable" : "wifi-3";
	rows[MP_NOTE].label = line;
	panel_show(a, PANEL_MULTIPLAYER, T(S_MULTIPLAYER_ROW), rows, MP_FIRST, 0, 0,
	           MP_PAGE_HELD | MP_PAGE_WAIT | (there ? MP_PAGE_LIVE : 0), NULL, false, 0, NULL);
}

void multiplayer_lost_line(char *out, size_t n, unsigned left)
{
	snprintf(out, n, "%s · %u:%02u", T(S_LINK_LOST), left / 60, left % 60);
}

void multiplayer_panel_away(app *a, bool cable, unsigned left)
{
	const key_hint keys[] = { { "X", T(S_GAMEMENU_QUIT) } };
	const char *hints = g_tiles_hints ? keyhints_legend(keys, 1) : "";     /* none while it takes none (ask_settle) */
	menu_row rows[MP_FIRST] = {0};
	char status[96];

	multiplayer_lost_line(status, sizeof status, left);
	rows[MP_HEAD] = (menu_row){ status, hints, false };
	rows[MP_ART].label = cable ? "cable" : "wireless";
	rows[MP_NOTE] = (menu_row){ T(cable ? S_MULTIPLAYER_CABLE : S_MULTIPLAYER_WAITS), T(S_MULTIPLAYER_LINK_BACK), false };
	panel_show(a, PANEL_MULTIPLAYER, T(S_MULTIPLAYER_ROW), rows, MP_FIRST, 0, 0,
	           MP_PAGE_HELD | MP_PAGE_LOST | MP_PAGE_WARN, NULL, false, 0, NULL);
}
