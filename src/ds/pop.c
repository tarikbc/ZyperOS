/* SPDX-License-Identifier: GPL-3.0-only */
/* The pop-up pill at the top (src/ds/pop.h) */
#include "ds/pop.h"

#include "config.h"   /* CFG_NO_COLOR: a lift in no system's color */
#include "design.h"
#include "ds/glyph.h"
#include "platform.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

/* Its measures, from the second card's lab: eight grid steps high, at the
 * inset under the top edge, where the volume bar is (DESIGN.md 11.6, which
 * comes first where the two meet: plat_draw_osd draws after it); the mark
 * 40 across, 22 in from the pill's left end, the line two grid steps after
 * it and 32 clear of its right end */
#define POP_H     (DS_GRID * 8)
#define POP_TOP   DS_INSET
#define POP_MARK  40
#define POP_PAD_L 22
#define POP_GAP   (DS_GRID * 2)
#define POP_PAD_R 32
#define POP_RISE  24.0f
/* Its facts, each on a line of its own, and each a line or two */
#define POP_FACTS 3
#define POP_LINES (POP_FACTS * 2)

static struct {
	char text[768];
	char lines[POP_LINES][LB_LINE];
	int n;            /* its lines, laid out as it is said */
	unsigned hold;
	int mark;
	unsigned at;
	bool on;
} g_pop;

/* The line's room: the standard panel, less the pads and the mark */
static int pop_room(int mark)
{
	return DS_PANEL_W - POP_PAD_L - (mark >= 0 ? POP_MARK + POP_GAP : 0) - POP_PAD_R;
}

/* Its lines: each fact (a '\n' between two) on a line of its own, a fact
 * longer than the room two, balanced, never cut nor sliding (DESIGN.md 12:
 * a UI string is never cut to fit) */
static int pop_lay(TTF_Font *f, const char *text, int room, char (*lines)[LB_LINE])
{
	char fact[sizeof g_pop.text];
	const char *at = text;
	int n = 0;

	for (int k = 0; k < POP_FACTS && *at; k++) {
		const char *end = strchr(at, '\n');
		size_t len = end ? (size_t)(end - at) : strlen(at);

		snprintf(fact, sizeof fact, "%.*s", (int)len, at);
		n += ui_balance_lines(f, fact, room, 2, lines + n);
		at += len + (end ? 1 : 0);
	}
	return n;
}

/* Each fact said whole to the host's fit check, as it is drawn in lines
 * (a question's sentences are the same, confirm_show) */
static void pop_said(void)
{
	char fact[sizeof g_pop.text];
	const char *at = g_pop.text;

	while (*at) {
		const char *end = strchr(at, '\n');
		size_t len = end ? (size_t)(end - at) : strlen(at);

		snprintf(fact, sizeof fact, "%.*s", (int)len, at);
		ui_fit_drawn(fact);
		at += len + (end ? 1 : 0);
	}
}

void ds_pop_say(int mark, const char *text, unsigned now)
{
	/* A new line while it is up stays where it is: back to full, no slide */
	bool up = ds_pop_up(now);
	TTF_Font *f = ui_font(UI_F_META);

	snprintf(g_pop.text, sizeof g_pop.text, "%s", text ? text : "");
	g_pop.mark = mark;
	g_pop.n = f ? pop_lay(f, g_pop.text, pop_room(mark), g_pop.lines) : 0;
	/* As long as there is to read: hold-short for one line, hold-long for
	 * two, hold-line more for each line after */
	g_pop.hold = g_pop.n <= 1 ? DS_MS_HOLD_SHORT
	           : DS_MS_HOLD_LONG + (unsigned)(g_pop.n - 2) * DS_MS_HOLD_LINE;
	g_pop.at = up ? now - DS_MS_QUICK : now;
	g_pop.on = true;
}

bool ds_pop_up(unsigned now)
{
	if (g_pop.on && now - g_pop.at >= DS_MS_QUICK + g_pop.hold + DS_MS_FADE_OUT)
		g_pop.on = false;
	return g_pop.on;
}

void ds_pop_clear(void)
{
	g_pop.on = false;
}

const char *ds_pop_text(void)
{
	return g_pop.on ? g_pop.text : "";
}

void ds_pop_draw(SDL_Renderer *r, unsigned now)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(UI_F_META);
	unsigned since;
	float k, rise = 0.0f;
	int tw = 0, w, h, x, y, mx, n = g_pop.n, lh, i;

	if (!ds_pop_up(now) || !f) return;
	since = now - g_pop.at;
	if (since < DS_MS_QUICK) {
		float e = ds_out((float)since / DS_MS_QUICK);

		k = e;
		rise = POP_RISE * (1.0f - e);
	} else if (since < DS_MS_QUICK + g_pop.hold) {
		k = 1.0f;
	} else {
		k = 1.0f - (float)(since - DS_MS_QUICK - g_pop.hold) / DS_MS_FADE_OUT;
	}
	if (k <= 0.0f) return;
	ui_fit_frame();   /* the pill is a layer over what was drawn (the host's fit check) */
	pop_said();
	/* As wide as its longest line and at most the standard panel, as the
	 * song pop-up is (pop_lay) */
	mx = g_pop.mark >= 0 ? POP_MARK + POP_GAP : 0;
	if (n < 1) return;
	for (i = 0; i < n; i++)
		if (ui_text_width(f, g_pop.lines[i]) > tw) tw = ui_text_width(f, g_pop.lines[i]);
	lh = ui_font_line(UI_F_META);
	w = POP_PAD_L + mx + tw + POP_PAD_R;
	h = POP_H + (n - 1) * lh;
	x = (ZYPEROS_SCREEN_W - w) / 2;
	y = POP_TOP - (int)(rise + 0.5f);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	ui_lift_k(r, &(SDL_Rect){ x, y, w, h }, CFG_NO_COLOR, UI_LIFT_FOCUS_SMALL, k);
	/* The pill: **edge**, and **surface** at 93% inside it */
	ui_round_rect(r, &(SDL_Rect){ x, y, w, h }, POP_H / 2, ui_col(t->edge, (Uint8)(255 * k + 0.5f)));
	ui_round_rect(r, &(SDL_Rect){ x + DS_FRAME, y + DS_FRAME, w - 2 * DS_FRAME, h - 2 * DS_FRAME },
	              POP_H / 2 - DS_FRAME, ui_col(t->surface, (Uint8)(237 * k + 0.5f)));
	if (g_pop.mark >= 0 && g_pop.mark < UI_GLYPH_COUNT)
		ui_glyph_draw(r, (ui_glyph)g_pop.mark, x + POP_PAD_L + POP_MARK / 2, y + h / 2, POP_MARK,
		              ui_fade(ui_col(t->text_soft, 255), k));
	for (i = 0; i < n; i++)
		ui_text(r, f, g_pop.lines[i], x + POP_PAD_L + mx, ui_cap_y(f, y + h / 2 - (n - 1) * lh / 2 + i * lh), -1,
		        ui_fade(ui_col(t->text, 255), k));
}
