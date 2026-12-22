/* SPDX-License-Identifier: GPL-3.0-only */
/* The Script, a Board Test's page. See boardtest_script.h. */
#include "boardtest_script.h"

#include "aout_route.h"
#include "design.h"
#include "ds/mark.h"
#include "i18n.h"
#include "keyhints.h"
#include "levels.h"
#include "menu_runner.h"
#include "panel.h"
#include "platform.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"   /* idle_due */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdlib.h>
#include <string.h>

#define LINES_VIS  9           /* the lines at once */
#define LINE_BYTES 400         /* the bytes of one, at their most */

/* The text as it is drawn, and where each line drawn starts and how long it
 * is, made as far down as was looked at */
static struct {
	char *text;
	struct { int at, len; } *row;
	int   n, cap, at, top;
} g_sc;

/* The bytes of the character at s, or 0 for bytes that are none */
static int char_len(const unsigned char *s, size_t left)
{
	int n = *s < 0x80 ? 1 : *s >= 0xf0 && *s < 0xf5 ? 4 : *s >= 0xe0 && *s < 0xf0 ? 3 : *s >= 0xc2 && *s < 0xe0 ? 2 : 0, i;

	if (!n || (size_t)n > left) return 0;
	for (i = 1; i < n; i++)
		if ((s[i] & 0xc0) != 0x80) return 0;
	return n;
}

/* The script's text for the screen: a tab as four spaces, and what is no
 * letter as "?", so nothing in it is hidden from who reads it */
static char *script_text(const char *raw, size_t len)
{
	char *out = malloc(len * 4 + 1), *to = out;
	size_t i = 0;
	int n;

	while (out && i < len) {
		const unsigned char c = (unsigned char)raw[i];

		if (c == '\t') {
			memcpy(to, "    ", 4);
			to += 4;
			i++;
		} else if ((c < 0x20 && c != '\n') || c == 0x7f || !(n = char_len((const unsigned char *)raw + i, len - i))) {
			*to++ = '?';
			i++;
		} else {
			memcpy(to, raw + i, (size_t)n);
			to += n;
			i += (size_t)n;
		}
	}
	if (out) *to = '\0';
	return out;
}

void boardtest_script_set(const char *raw, size_t len)
{
	free(g_sc.text);
	free(g_sc.row);
	memset(&g_sc, 0, sizeof g_sc);
	if (raw) g_sc.text = script_text(raw, len);
}

static void piece(const char *s, int len, char out[LINE_BYTES + 1])
{
	memcpy(out, s, (size_t)len);
	out[len] = '\0';
}

/* How much of the line at s, len bytes of it, fits in w: up to a space where
 * there is one after the first word */
static int line_fit(const char *s, int len, int w)
{
	char buf[LINE_BYTES + 1];
	TTF_Font *f = ui_font(UI_F_META);
	int lo = 0, hi = len < LINE_BYTES ? len : LINE_BYTES, i, first;

	while (hi < len && hi > 0 && ((unsigned char)s[hi] & 0xc0) == 0x80) hi--;
	piece(s, hi, buf);
	if (ui_text_width(f, buf) <= w) return hi;
	/* lo fits and hi does not */
	while (hi - lo > 1) {
		int mid = (lo + hi) / 2;

		while (mid > lo && ((unsigned char)s[mid] & 0xc0) == 0x80) mid--;
		if (mid == lo) {
			for (mid = lo + 1; mid < hi && ((unsigned char)s[mid] & 0xc0) == 0x80; mid++)
				;
			if (mid == hi) break;
		}
		piece(s, mid, buf);
		if (ui_text_width(f, buf) <= w) lo = mid;
		else hi = mid;
	}
	if (!lo) return hi;            /* one letter wider than the panel */
	for (first = 0; first < lo && s[first] == ' '; first++)
		;
	for (i = lo; i > first; i--)
		if (s[i] == ' ') return i;
	return lo;
}

/* The lines down to `want`, or the script's last; how many there are so far */
static int script_rows(app *a, int want)
{
	const int w = menu_std_width(a);

	while (g_sc.text && g_sc.n < want && g_sc.text[g_sc.at]) {
		const char *s = g_sc.text + g_sc.at;
		const int len = (int)strcspn(s, "\n"), take = line_fit(s, len, w);

		if (g_sc.n == g_sc.cap) {
			const int cap = g_sc.cap ? g_sc.cap * 2 : 64;
			void *more = realloc(g_sc.row, (size_t)cap * sizeof *g_sc.row);

			if (!more) break;
			g_sc.row = more;
			g_sc.cap = cap;
		}
		g_sc.row[g_sc.n].at = g_sc.at;
		g_sc.row[g_sc.n++].len = take;
		g_sc.at += take;
		/* The space it broke at is not the next line's; its end is no line */
		if (take < len && s[take] == ' ') g_sc.at++;
		else if (take == len && s[len]) g_sc.at++;
	}
	return g_sc.n;
}

static void script_header(app *a, const SDL_Rect *r)
{
	const int lh = ui_font_line(UI_F_META), n = script_rows(a, g_sc.top + LINES_VIS + 1);
	const float mid = (float)r->x + (float)r->w / 2;
	const SDL_Color dim = ui_col(theme()->text_dim, 255);
	char buf[LINE_BYTES + 1];
	int i;

	for (i = 0; i < LINES_VIS && g_sc.top + i < n; i++) {
		piece(g_sc.text + g_sc.row[g_sc.top + i].at, g_sc.row[g_sc.top + i].len, buf);
		if (buf[0]) ui_text(a->r, ui_font(UI_F_META), buf, r->x, ui_line_y(UI_F_META, r->y + i * lh), -1, UI_TEXT_SOFT);
	}
	if (g_sc.top > 0) ds_more(a->r, mid, (float)(r->y - DS_GRID - DS_MORE_H), true, dim);
	if (n > g_sc.top + LINES_VIS) ds_more(a->r, mid, (float)(r->y + LINES_VIS * lh + DS_GRID), false, dim);
}

void boardtest_script_draw(app *a)
{
	menu_style st = { .fixed_w = menu_std_width(a), .accent = MENU_ZYPEROS, .header = script_header };
	const key_hint back[] = { { "B", T(S_REPORT_KEY_BACK) } };
	menu_row rows[1] = { MENU_NOTE(keyhints_legend(back, 1)) };

	/* The lines, the mark under them, and the half pad a header keeps */
	st.header_h = LINES_VIS * ui_font_line(UI_F_META) + DS_GRID + DS_MORE_H + menu_pad() / 2;
	menu_draw_styled(a, &st, T(S_BOARDTEST_SCRIPT), rows, 1, -1);
}

void boardtest_script_screen(app *a)
{
	bool done = false;
	int lv = panel_open();
	float k;

	g_sc.top = 0;
	while (!done && !want_quit && a->running) {
		int b, dir;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); return; }
		if (menu_leaving(a)) done = true;
		dir = in_repeat(&a->in, IN_DOWN) ? 1 : in_repeat(&a->in, IN_UP) ? -1 : 0;
		if (dir) {
			const int was = g_sc.top;

			b = dir > 0 ? IN_DOWN : IN_UP;
			if (dir < 0 && g_sc.top > 0) g_sc.top--;
			if (dir > 0 && script_rows(a, g_sc.top + LINES_VIS + 1) > g_sc.top + LINES_VIS) g_sc.top++;
			step_sound(a, (in_button)b, was, g_sc.top);
		}
		if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
		levels_keys(&a->in, BOOST_HIDE);
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		boardtest_script_draw(a);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_BOARDTEST_SCRIPT), g_sc.top, "");
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running);
}
