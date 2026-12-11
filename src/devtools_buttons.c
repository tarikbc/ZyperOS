/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' Buttons and Input page (DESIGN.md 11.77): every control
 * the handheld has, lit while held, and its test, which shows what the
 * kernel sends and lets nothing navigate or fire (src/devtools.h). */
#include "devtools_page.h"

#include "ds/gauge.h"       /* ds_ring_fill */
#include "inengine.h"       /* ie_code */
#include "inmodel.h"        /* in_info_of */
#include "panel.h"
#include "stickcal.h"
#include "uisound.h"

#include <stdlib.h>
#include <string.h>

/* The controls' picture at the body's left, and the column of rows beside
 * it. The picture is a drawing: its places below are its own shape (a
 * handheld's front, flattened), not places on the screen. Six rows stand
 * beside it, and the readout's line goes under both */
#define BT_PAD_W   400
#define BT_PAD_H   (6 * DT_ROW_H)
#define BT_COL_GAP (3 * DS_GRID)
/* The glyphs in the picture: the face buttons, the other keys, the d-pad,
 * a stick's gauge; and a log row's glyph */
#define BT_FACE    48
#define BT_KEY     44
#define BT_DPAD    108
#define BT_STICK   30
#define BT_DOT     7
#define BT_LOG     32

static struct {
	dt_capture cap;          /* the test, and how the last one ended */
	bool       start;        /* A asked for one */
	int        last_code, last_value;
	bool       last_seen;
	int        axis_ref[DEV_STICKS][2];   /* where each axis was at its last push */
} g_bt;

static const device_profile *prof(void) { return plat_profile(); }

static bool has(in_button b) { return dev_button_of(prof(), b) != NULL; }

static float lit(app *a, in_button b) { return a->in.held[b] ? 1.0f : 0.0f; }

static void glyph(app *a, in_button b, int cx, int cy, int size)
{
	ui_button_pressed(a->r, in_info_of(b)->name, cx, cy, size, UI_BUTTON_PLAIN, lit(a, b), 1.0f, 1.0f);
}

/* Where stick `i` is, of full scale each way (STICKCAL_FULL), as the kernel
 * last said; a shot's stand-in; false before it said */
static bool stick_at(int i, int *x, int *y)
{
	if (dt_shooting()) {
		*x = i ? -560 : 1240;
		*y = i ? 300 : -820;
		return true;
	}
	return plat_stick_at(i, x, y);
}

/* A stick: its well a ring in **edge**, the push a dot in **accent-ink**
 * where the kernel says it is, its click lit as the ring in **accent-ink** */
static void stick_draw(app *a, int i, int cx, int cy, int rad)
{
	const ds_theme *t = theme();
	const bool click = a->in.held[i ? IN_R3 : IN_L3];
	int x, y;

	ds_ring_fill(a->r, (float)cx, (float)cy, (float)rad, click ? 6.0f : 3.0f, 1.0f,
	             dt_col(click ? t->accent_ink : t->edge));
	if (stick_at(i, &x, &y)) {
		const float k = (float)rad / STICKCAL_FULL;
		const int dx = (int)(x * k), dy = (int)(y * k);

		ui_round_rect(a->r, &(SDL_Rect){ cx + dx - BT_DOT, cy + dy - BT_DOT, 2 * BT_DOT, 2 * BT_DOT }, BT_DOT,
		              dt_col(t->accent_ink));
	}
}

/* Every control the handheld has, each lit while the hand holds it (the
 * engine's `held`, on every handheld alike): the shoulders over the d-pad,
 * SELECT, START and MENU, the face buttons; under them the volume keys,
 * POWER, and the sticks or the F keys */
static void pad_draw(app *a, int px, int py)
{
	const device_profile *p = prof();
	const int fx = px + 330, fy = py + 132, fd = 46, by = py + 250, rw = ui_rocker_width(BT_KEY);
	float arm[UI_DPAD_ARMS] = { lit(a, IN_UP), lit(a, IN_DOWN), lit(a, IN_LEFT), lit(a, IN_RIGHT) };

	glyph(a, IN_L2, px + 40, py + 24, BT_KEY);
	glyph(a, IN_L1, px + 122, py + 24, BT_KEY);
	glyph(a, IN_R1, px + 278, py + 24, BT_KEY);
	glyph(a, IN_R2, px + 360, py + 24, BT_KEY);
	ui_dpad(a->r, px + 70, fy, BT_DPAD, arm, 1.0f, 1.0f);
	/* SELECT, START and MENU down the middle, room for a word's pill */
	glyph(a, IN_SELECT, px + 196, fy - 52, BT_KEY);
	glyph(a, IN_START, px + 196, fy, BT_KEY);
	glyph(a, IN_MENU, px + 196, fy + 52, BT_KEY);
	glyph(a, IN_X, fx, fy - fd, BT_FACE);
	glyph(a, IN_Y, fx - fd, fy, BT_FACE);
	glyph(a, IN_ACCEPT, fx + fd, fy, BT_FACE);
	glyph(a, IN_BACK, fx, fy + fd, BT_FACE);
	/* B's hold under way: its ring fills round it (DS_MS_HOLD_TEST_END) */
	if (g_bt.cap.on)
		ds_ring_fill(a->r, (float)fx, (float)(fy + fd), BT_FACE / 2.0f + DS_GRID + 2.0f, 6.0f,
		             devtools_cap_ring(&g_bt.cap, dt_now()), dt_col(theme()->accent_ink));
	/* the volume rocker from the picture's left edge, POWER beside it */
	ui_rocker(a->r, px + rw / 2, by, BT_KEY, lit(a, IN_VOLDN), lit(a, IN_VOLUP), 1.0f, 1.0f);
	ui_power(a->r, px + rw + 2 * DS_GRID + BT_KEY / 2, by, BT_KEY, lit(a, IN_POWER), 1.0f, 1.0f);
	if (p->input.stick[DEV_STICK_L].present || p->input.stick[DEV_STICK_R].present) {
		if (p->input.stick[DEV_STICK_L].present) stick_draw(a, DEV_STICK_L, px + 278, by, BT_STICK);
		if (p->input.stick[DEV_STICK_R].present) stick_draw(a, DEV_STICK_R, px + 360, by, BT_STICK);
	} else {
		if (has(IN_BRIGHTDN)) glyph(a, IN_BRIGHTDN, px + 266, by, BT_KEY);
		if (has(IN_BRIGHTUP)) glyph(a, IN_BRIGHTUP, px + 346, by, BT_KEY);
		if (has(IN_L3)) glyph(a, IN_L3, px + 266, by, BT_KEY);
		if (has(IN_R3)) glyph(a, IN_R3, px + 346, by, BT_KEY);
	}
}

/* The facts beside the picture while no test runs; the first is the row A
 * starts the test on */
static int facts(dt_row *rows, char (*v)[64])
{
	const device_profile *p = prof();
	int n = 0, sticks = p->input.stick[0].present + p->input.stick[1].present;

	rows[n++] = (dt_row){ "Start Test", "", false };
	snprintf(v[n], 64, "%d", p->input.n_keys);
	rows[n] = (dt_row){ "Key Codes", v[n], false };
	n++;
	if (!sticks) snprintf(v[n], 64, "None");
	else snprintf(v[n], 64, "%d \xc2\xb7 %s", sticks, stickcal_kept(db_dev()) ? "Calibrated" : "Default");
	rows[n] = (dt_row){ "Sticks", v[n], false };
	n++;
	/* What the engine does with MENU on every handheld (src/inengine.h) */
	rows[n++] = (dt_row){ "MENU", "On Let Go", false };
	if (g_bt.cap.ended == DT_CAP_ON) snprintf(v[n], 64, "None Yet");
	else snprintf(v[n], 64, "%d \xc2\xb7 %s", g_bt.cap.ended_events,
	              g_bt.cap.ended == DT_CAP_END_HOLD ? "B Held" : "Idle 10 s");
	rows[n] = (dt_row){ "Last Test", v[n], false };
	return n + 1;
}

/* An event's button, as a log row draws it before its code; its width. The
 * volume keys are their own pills ("VOL+"), narrower than the rocker */
static int event_glyph(app *a, in_button b, int x, int mid)
{
	const char *name = in_info_of(b)->name;
	float arm[UI_DPAD_ARMS] = { 0 };
	int w;

	switch (b) {
	case IN_UP: case IN_DOWN: case IN_LEFT: case IN_RIGHT:
		arm[b == IN_UP ? UI_DPAD_UP : b == IN_DOWN ? UI_DPAD_DOWN : b == IN_LEFT ? UI_DPAD_LEFT : UI_DPAD_RIGHT] = 1.0f;
		w = BT_LOG + 4;
		ui_dpad(a->r, x + w / 2, mid, w, arm, 1.0f, 1.0f);
		return w;
	case IN_POWER:
		ui_power(a->r, x + BT_LOG / 2, mid, BT_LOG, 0.0f, 1.0f, 1.0f);
		return BT_LOG;
	default:
		w = ui_button_width(name, BT_LOG);
		ui_button(a->r, name, x + w / 2, mid, BT_LOG, UI_BUTTON_PLAIN);
		return w;
	}
}

static void body(app *a, const SDL_Rect *r)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(UI_F_META);
	const int cx = r->x + BT_PAD_W + BT_COL_GAP, cw = r->w - BT_PAD_W - BT_COL_GAP;
	const int bottom = r->y + BT_PAD_H, under = r->y + BT_PAD_H + 2 * DS_GRID;
	char line[160];
	int y, i, left_w = 0;

	pad_draw(a, r->x, r->y);
	/* The readout under the picture and the rows: the last thing the kernel
	 * said, its name, its code and its value */
	if (g_bt.cap.on && g_bt.last_seen) {
		char code[64];

		devtools_code_text(g_bt.last_code, code, sizeof code);
		snprintf(line, sizeof line, "%s \xc2\xb7 %d", code, g_bt.last_value);
		dt_fits(f, line, r->w - 2 * DT_ROW_IN);
		dt_line_draw(a, r->x + DT_ROW_IN, under, line, t->text, -1);
		left_w = ui_text_width(f, line);
	} else {
		dt_line_draw(a, r->x + DT_ROW_IN, under, g_bt.cap.on ? "Press any key" : "A starts the test",
		             t->text_soft, -1);
	}
	/* ...and where the sticks are, raw, at its right during the test */
	if (g_bt.cap.on) {
		int x[2] = { 0, 0 }, y[2] = { 0, 0 };
		bool l = prof()->input.stick[DEV_STICK_L].present && stick_at(DEV_STICK_L, &x[0], &y[0]);
		bool rs = prof()->input.stick[DEV_STICK_R].present && stick_at(DEV_STICK_R, &x[1], &y[1]);

		if (l || rs) {
			char sl[48] = "", sr[48] = "";

			if (l) snprintf(sl, sizeof sl, "L %d, %d", x[0], y[0]);
			if (rs) snprintf(sr, sizeof sr, "R %d, %d", x[1], y[1]);
			snprintf(line, sizeof line, "%s%s%s", sl, l && rs ? " \xc2\xb7 " : "", sr);
			/* beside the code's line, with room between them */
			dt_fits(f, line, r->w - 2 * DT_ROW_IN - left_w - 4 * DS_GRID);
			dt_line_draw(a, r->x + r->w - DT_ROW_IN, under, line, t->text_soft, 1);
		}
	}
	if (!g_bt.cap.on) {
		dt_row rows[8];
		char v[8][64];
		int n = facts(rows, v);

		for (i = 0, y = r->y; i < n && y + DT_ROW_H <= bottom; i++, y += DT_ROW_H)
			dt_row_draw(a, cx, y, cw, &rows[i], i == 0);
		dt_foot(a, r, (key_hint[]){ { "A", "Start Test" }, { "Y", "Snapshot" },
		                            { "L1/R1", "Page" }, { "B", "Back" } }, 4);
		return;
	}
	/* The test: its count, then what came, newest first */
	{
		const unsigned idle = dt_now() - g_bt.cap.last;

		snprintf(line, sizeof line, "%d event%s", g_bt.cap.events, g_bt.cap.events == 1 ? "" : "s");
		dt_line_draw(a, cx + DT_ROW_IN, r->y, line, t->text_soft, -1);
		/* the idle's last five seconds, counted down */
		if (!g_bt.cap.b_down && idle + 5000 > DS_MS_HOLD_TEST_IDLE && idle < DS_MS_HOLD_TEST_IDLE) {
			snprintf(line, sizeof line, "Stops in %u s", (DS_MS_HOLD_TEST_IDLE - idle + 999) / 1000);
			dt_line_draw(a, cx + cw - DT_ROW_IN, r->y, line, t->text_dim, 1);
		}
	}
	for (i = 0, y = r->y + DT_ROW_H; i < g_bt.cap.nlog && y + DT_ROW_H <= bottom; i++, y += DT_ROW_H) {
		const dt_event *e = &g_bt.cap.log[i];
		char code[24], val[48];
		int x = cx + DT_ROW_IN, mid = y + DT_ROW_H / 2;

		if (e->b != IN_NONE) x += event_glyph(a, e->b, x, mid) + 2 * DS_GRID;
		/* the code as evtest writes it, in decimal; the value as the
		 * kernel sends it, 1 down, 0 up, 2 a repeat, and its time */
		snprintf(code, sizeof code, "%d", e->code);
		ui_text_tabular(a->r, f, code, x, ui_cap_y(f, mid), -1, dt_col(t->text_soft));
		if (e->kind == DT_EV_DOWN) snprintf(val, sizeof val, "1");
		else snprintf(val, sizeof val, "%d \xc2\xb7 %u ms", e->kind == DT_EV_UP ? 0 : 2, e->ms);
		dt_fits(f, val, cx + cw - DT_ROW_IN - x - ui_text_tabular_width(f, code) - DT_ROW_IN);
		ui_text_tabular(a->r, f, val, cx + cw - DT_ROW_IN, ui_cap_y(f, mid), 1,
		                dt_col(e->kind == DT_EV_DOWN ? t->accent_ink : t->text));
	}
	dt_foot(a, r, (key_hint[]){ { "B", "Hold to Stop" } }, 1);
}

static void enter(void) { g_bt.start = false; }

static void leave(void) { g_bt.start = false; }

static void keys(app *a)
{
	if (a->in.pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		g_bt.start = true;
	} else if (a->in.pressed[IN_UP] || a->in.pressed[IN_DOWN]) {
		/* one row to choose: its ends */
		uisound_play(DS_SOUND_EDGE);
	}
}

static bool back(app *a) { (void)a; return false; }

static void snap(FILE *f)
{
	const device_profile *p = prof();
	dt_row rows[8];
	char v[8][64];
	int n = facts(rows, v), i;

	for (i = 1; i < n; i++) fprintf(f, "%s: %s\n", rows[i].l, rows[i].v);
	fprintf(f, "\nKey codes (button, evdev code):\n");
	for (i = 0; i < p->input.n_keys; i++) {
		char code[64];

		devtools_code_text(p->input.keys[i].code, code, sizeof code);
		fprintf(f, "%s\t%s\n", in_info_of(p->input.keys[i].b)->name, code);
	}
	if (g_bt.cap.nlog) {
		fprintf(f, "\nThe last test, newest first (ms from its start, code, value):\n");
		for (i = 0; i < g_bt.cap.nlog; i++) {
			const dt_event *e = &g_bt.cap.log[i];
			char code[64], val[48];

			devtools_code_text(e->code, code, sizeof code);
			devtools_event_text(e, val, sizeof val);
			fprintf(f, "%u\t%s\t%s\n", e->at - g_bt.cap.start, code, val);
		}
	}
}

/* The codes it sends; its sticks are on the page (a page's name and its
 * line share a menu row) */
static void line(char *out, size_t n)
{
	snprintf(out, n, "%d Keys", prof()->input.n_keys);
}

static unsigned tick(unsigned now)
{
	(void)now;
	return (unsigned)g_bt.cap.ended * 1000u + (unsigned)g_bt.cap.ended_events;
}

/* ---- the test ------------------------------------------------------------------ */

/* What the handheld sends, as it comes (plat_in_capture) */
static void watch(int type, int code, int value)
{
	const device_profile *p = prof();
	const unsigned now = plat_now_ms();
	int i;

	if (type == 1) {
		devtools_cap_key(&g_bt.cap, code, ie_code(p, code), value, now);
		g_bt.last_code = code;
		g_bt.last_value = value;
		g_bt.last_seen = true;
		return;
	}
	/* A stick moved past its dead middle's width since it last counted:
	 * input, for the idle's clock (a resting stick's noise is not) */
	for (i = 0; type == 3 && i < DEV_STICKS; i++) {
		const dev_stick *s = &p->input.stick[i];
		int xy;

		if (!s->present || (code != s->axis_x && code != s->axis_y)) continue;
		xy = code == s->axis_y;
		if (abs(value - g_bt.axis_ref[i][xy]) > s->dead) {
			g_bt.axis_ref[i][xy] = value;
			devtools_cap_push(&g_bt.cap, now);
		}
	}
}

static bool wants_run(void) { return g_bt.start; }

/* The test's own loop, until B's hold or the idle ends it; true when POWER
 * was held its time, for the shell to turn the handheld off */
static bool run(app *a, int lv)
{
	bool power = false;
	float k;

	g_bt.start = false;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	g_bt.last_seen = false;
	memset(g_bt.axis_ref, 0, sizeof g_bt.axis_ref);
	devtools_cap_start(&g_bt.cap, plat_now_ms());
	/* The sticks read as they are: no push of theirs is the d-pad */
	plat_sticks_raw(true);
	plat_in_capture(true, watch);
	fprintf(stderr, "devtools: button test on\n");
	while (!want_quit && a->running) {
		dt_cap_end end;

		dt_set_now(plat_now_ms());
		plat_input_poll(&a->in);
		if (a->in.quit_requested) { a->running = false; break; }
		/* POWER held its time (a press only shows, plat_in_capture) */
		if (a->in.pressed[IN_POWER]) {
			power = true;
			break;
		}
		end = devtools_cap_step(&g_bt.cap, dt_now());
		if (end != DT_CAP_ON) {
			fprintf(stderr, "devtools: button test off: %s, %d events\n",
			        end == DT_CAP_END_HOLD ? "B held" : "nothing pressed", g_bt.cap.ended_events);
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		dt_page_draw(a);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	g_bt.cap.on = false;
	plat_in_capture(false, NULL);
	plat_sticks_raw(false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return power;
}

/* ---- its shots ------------------------------------------------------------------ */

/* A test under way: a few presses as the kernel sends them, a chord and a
 * repeat among them, A and R1 held, B held 2.25 s of its five */
static void shot_test(app *a)
{
	const device_profile *p = prof();
	const int up = dev_code_of(&p->input, IN_UP), b = dev_code_of(&p->input, IN_BACK);
	const int menu = dev_code_of(&p->input, IN_MENU), vol = dev_code_of(&p->input, IN_VOLUP);
	unsigned t = 1000;

	devtools_cap_start(&g_bt.cap, t);
	devtools_cap_key(&g_bt.cap, up, IN_UP, 1, t += 400);
	devtools_cap_key(&g_bt.cap, up, IN_UP, 0, t += 212);
	devtools_cap_key(&g_bt.cap, menu, IN_MENU, 1, t += 300);
	devtools_cap_key(&g_bt.cap, vol, IN_VOLUP, 1, t += 150);
	devtools_cap_key(&g_bt.cap, vol, IN_VOLUP, 2, t += 250);
	devtools_cap_key(&g_bt.cap, vol, IN_VOLUP, 0, t += 33);
	devtools_cap_key(&g_bt.cap, menu, IN_MENU, 0, t += 120);
	devtools_cap_key(&g_bt.cap, dev_code_of(&p->input, IN_R1), IN_R1, 1, t += 500);
	devtools_cap_key(&g_bt.cap, dev_code_of(&p->input, IN_ACCEPT), IN_ACCEPT, 1, t += 90);
	devtools_cap_key(&g_bt.cap, b, IN_BACK, 1, t += 400);
	dt_set_now(t + 2250);
	g_bt.last_code = b;
	g_bt.last_value = 1;
	g_bt.last_seen = true;
	a->in.held[IN_R1] = a->in.held[IN_ACCEPT] = a->in.held[IN_BACK] = true;
}

static bool shot(app *a, const char *what)
{
	const bool test = !strcmp(what, "buttons-test");

	if (!test && strcmp(what, "buttons")) return false;
	memset(&g_bt.cap, 0, sizeof g_bt.cap);
	if (test) shot_test(a);
	dt_page_draw(a);
	if (test) {
		memset(a->in.held, 0, sizeof a->in.held);
		memset(&g_bt.cap, 0, sizeof g_bt.cap);
	}
	return true;
}

const dt_page_ops devtools_buttons_ops = {
	.enter = enter, .leave = leave, .keys = keys, .back = back, .body = body, .snap = snap,
	.line = line, .tick = tick, .wants_run = wants_run, .run = run, .shot = shot,
};
