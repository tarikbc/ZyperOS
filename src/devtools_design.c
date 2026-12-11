/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' Design System page (DESIGN.md 11.80): the tokens as this
 * handheld draws them (src/design.h), in four sections Left/Right go round:
 * the theme's colors with each one's contrast on the ground, the type's
 * sizes in its own font, the motion's times with A playing each, and Zyper
 * in his poses. The same tokens the web mock and the site read
 * (tools/designdef.py), so a color here is the one there. */
#include "devtools_page.h"

#include "devtools.h"
#include "panel.h"
#include "uisound.h"
#include "zyperdraw.h"
#include "zyperrig.h"

#include <string.h>

static const char *const SECTION[] = { "Colors", "Type", "Motion", "Zyper" };
#define DS_SECTIONS ((int)(sizeof SECTION / sizeof SECTION[0]))

static const struct { const char *name; int ms; } MOTION[] = {
	{ "press", DS_MS_PRESS }, { "quick", DS_MS_QUICK }, { "move", DS_MS_MOVE }, { "exit", DS_MS_EXIT },
	{ "turn", DS_MS_TURN }, { "spin", DS_MS_SPIN }, { "zyper-hop", DS_MS_ZYPER_HOP },
	{ "zyper-pop", DS_MS_ZYPER_POP }, { "hold-short", DS_MS_HOLD_SHORT }, { "dev-read", DS_MS_DEV_READ },
};
#define DS_MOTIONS ((int)(sizeof MOTION / sizeof MOTION[0]))

static struct {
	int      sec, sel, top;
	unsigned played_at;      /* A's start of the motion chosen; 0 none */
	zr_rig   rig;
} g_ds;

/* The theme's roles, in DESIGN.md's order */
static int roles(const ds_theme *t, const char **name, ds_rgb *rgb)
{
	int n = 0;

#define ROLE(f) do { name[n] = #f; rgb[n] = t->f; n++; } while (0)
	ROLE(ground); ROLE(surface); ROLE(raised); ROLE(edge); ROLE(track); ROLE(text); ROLE(text_soft);
	ROLE(text_dim); ROLE(accent); ROLE(on_accent); ROLE(accent_ink); ROLE(light); ROLE(favorite);
	ROLE(warning); ROLE(ink);
#undef ROLE
	return n;
}

static unsigned hex(ds_rgb c) { return (unsigned)c.r << 16 | (unsigned)c.g << 8 | c.b; }

static void colors_draw(app *a, const SDL_Rect *box)
{
	const ds_theme *t = theme();
	const char *name[20];
	ds_rgb rgb[20];
	dt_row rows[20];
	char v[20][40];
	const int n = roles(t, name, rgb), sw = 4 * DS_GRID;
	SDL_Rect list = { box->x + sw + 2 * DS_GRID, box->y, box->w - sw - 2 * DS_GRID, box->h };
	int i, top;

	for (i = 0; i < n; i++) {
		const int c = devtools_contrast(hex(rgb[i]), hex(t->ground));

		snprintf(v[i], sizeof v[i], "#%06X \xc2\xb7 %d.%d:1", hex(rgb[i]), c / 100, c % 100 / 10);
		rows[i] = (dt_row){ name[i], v[i], false };
	}
	top = dt_list(a, &list, rows, n, g_ds.sel, g_ds.top);
	g_ds.top = top;
	for (i = top; i < n && (i - top + 1) * DT_ROW_H <= list.h; i++) {
		const int y = list.y + (i - top) * DT_ROW_H + (DT_ROW_H - sw) / 2;

		ui_round_rect(a->r, &(SDL_Rect){ box->x, y, sw, sw }, DS_RADIUS_ROW, dt_col(t->edge));
		ui_round_rect(a->r, &(SDL_Rect){ box->x + 2, y + 2, sw - 4, sw - 4 }, DS_RADIUS_ROW, dt_col(rgb[i]));
	}
}

static void type_draw(app *a, const SDL_Rect *box)
{
	static const struct { ui_font_role role; const char *name; int size; } TYPE[] = {
		{ UI_F_TITLE, "title", DS_TYPE_TITLE }, { UI_F_LABEL, "label", DS_TYPE_LABEL },
		{ UI_F_MENU, "menu", DS_TYPE_MENU }, { UI_F_META, "meta", DS_TYPE_META },
	};
	const ds_theme *t = theme();
	int y = box->y, i;

	for (i = 0; i < (int)(sizeof TYPE / sizeof TYPE[0]); i++) {
		char line[48];
		const int h = ui_font_line(TYPE[i].role);

		if (y + h > box->y + box->h) break;
		snprintf(line, sizeof line, "%s \xc2\xb7 %d", TYPE[i].name, TYPE[i].size);
		ui_text(a->r, ui_font(TYPE[i].role), "Zyper 0123", box->x + DT_ROW_IN, ui_line_y(TYPE[i].role, y), -1,
		        dt_col(i == g_ds.sel ? t->text : t->text_soft));
		dt_line_draw(a, box->x + box->w - DT_ROW_IN, y + (h - ui_font_line(UI_F_META)) / 2, line, t->text_dim, 1);
		y += h + DS_GRID;
	}
}

static void motion_draw(app *a, const SDL_Rect *box, unsigned now)
{
	const ds_theme *t = theme();
	dt_row rows[DS_MOTIONS];
	char v[DS_MOTIONS][24];
	SDL_Rect list = *box;
	int i;

	list.h -= 5 * DS_GRID;
	for (i = 0; i < DS_MOTIONS; i++) {
		snprintf(v[i], sizeof v[i], "%d ms", MOTION[i].ms);
		rows[i] = (dt_row){ MOTION[i].name, v[i], false };
	}
	g_ds.top = dt_list(a, &list, rows, DS_MOTIONS, g_ds.sel, g_ds.top);
	/* the motion chosen, a dot across the track in its time, eased out */
	{
		const int y = box->y + box->h - 3 * DS_GRID, w = box->w - 2 * DT_ROW_IN, d = 3 * DS_GRID;
		float k = 0.0f;

		if (g_ds.played_at) {
			k = (float)(now - g_ds.played_at) / (float)MOTION[g_ds.sel].ms;
			if (k > 1.0f) k = 1.0f;
			k = 1.0f - (1.0f - k) * (1.0f - k) * (1.0f - k);
		}
		ui_round_rect(a->r, &(SDL_Rect){ box->x + DT_ROW_IN, y + d / 2 - 2, w, 4 }, 2, dt_col(t->track));
		ui_round_rect(a->r, &(SDL_Rect){ box->x + DT_ROW_IN + (int)(k * (w - d)), y, d, d }, d / 2,
		              dt_col(t->accent_ink));
	}
}

static void zyper_draw(app *a, const SDL_Rect *box, unsigned now)
{
	static const char *const POSE[] = { "Rest", "Tongue", "Blink", "Asleep" };
	const ds_theme *t = theme();
	const int n = 4, cell = box->w / n, h = box->h - 4 * DS_GRID > 3 * cell / 4 ? 3 * cell / 4 : box->h - 4 * DS_GRID;
	int i;

	for (i = 0; i < n; i++) {
		zr_pose p = zr_pose_at(&g_ds.rig, now);
		const float cx = (float)(box->x + cell * i + cell / 2), cy = (float)(box->y + h / 2 + DS_GRID);

		if (i == 1) p.tongue = 1.0f;
		if (i == 2) p.blink = 1.0f;
		if (i == 3) { p.blink = 1.0f; p.mouth = 1.0f; p.tongue = 0.0f; }
		draw_zyper_pose(a->r, cx, cy, (float)h * 0.55f, &p, 0.0f, 255);
		dt_line_draw(a, (int)cx, box->y + h + 2 * DS_GRID, POSE[i], i == g_ds.sel ? t->text : t->text_soft, 0);
	}
}

static int count(void)
{
	const char *name[20];
	ds_rgb rgb[20];

	switch (g_ds.sec) {
	case 0: return roles(theme(), name, rgb);
	case 1: return 4;
	case 2: return DS_MOTIONS;
	default: return 4;
	}
}

static void body(app *a, const SDL_Rect *r)
{
	SDL_Rect box = { r->x, r->y + DT_ROW_H + DS_GRID, r->w, 0 };
	const unsigned now = plat_now_ms();

	box.h = dt_content_bottom(r) - box.y;
	dt_tabs(a, r->x + DT_ROW_IN, r->y, SECTION, DS_SECTIONS, g_ds.sec);
	switch (g_ds.sec) {
	case 0: colors_draw(a, &box); break;
	case 1: type_draw(a, &box); break;
	case 2: motion_draw(a, &box, now); break;
	default: zyper_draw(a, &box, now); break;
	}
	{
		/* A only where it does something: the motion's play, Zyper's hop */
		const key_hint all[] = { { "A", "Play" }, { KEYHINT_LEFT_RIGHT, "Section" }, { "Y", "Snapshot" },
		                         { "L1/R1", "Page" }, { "B", "Back" } };
		const int skip = g_ds.sec >= 2 ? 0 : 1;

		dt_foot(a, r, all + skip, 5 - skip);
	}
}

static void enter(void)
{
	g_ds.sel = g_ds.top = 0;
	g_ds.played_at = 0;
	zr_init(&g_ds.rig, plat_now_ms(), 7);
}

static void leave(void) { }

static void keys(app *a)
{
	const int dir = in_repeat(&a->in, IN_LEFT) ? -1 : in_repeat(&a->in, IN_RIGHT) ? 1 : 0;

	if (dir) {
		g_ds.sec = (g_ds.sec + dir + DS_SECTIONS) % DS_SECTIONS;
		g_ds.sel = g_ds.top = 0;
		g_ds.played_at = 0;
		moved_sound(a, dir < 0 ? IN_LEFT : IN_RIGHT);
	}
	if (in_repeat(&a->in, IN_UP)) g_ds.sel = list_step_heard(a, IN_UP, count(), g_ds.sel);
	if (in_repeat(&a->in, IN_DOWN)) g_ds.sel = list_step_heard(a, IN_DOWN, count(), g_ds.sel);
	if (a->in.pressed[IN_ACCEPT]) {
		if (g_ds.sec == 2) {
			g_ds.played_at = plat_now_ms();
			uisound_play(DS_SOUND_ACCEPT);
		} else if (g_ds.sec == 3) {
			zr_works(&g_ds.rig, plat_now_ms());
			uisound_play(DS_SOUND_REWARD);
		} else {
			uisound_play(DS_SOUND_DENY);
		}
	}
}

static bool back(app *a) { (void)a; return false; }

static void snap(FILE *f)
{
	const ds_theme *t = theme();
	const char *name[20];
	ds_rgb rgb[20];
	const int n = roles(t, name, rgb);
	int i;

	fprintf(f, "Theme: %s\n", t->name);
	for (i = 0; i < n; i++) {
		const int c = devtools_contrast(hex(rgb[i]), hex(t->ground));

		fprintf(f, "%s\t#%06X\t%d.%02d:1 on ground\n", name[i], hex(rgb[i]), c / 100, c % 100);
	}
	fprintf(f, "\nType: title %d, label %d, menu %d, meta %d\n", DS_TYPE_TITLE, DS_TYPE_LABEL, DS_TYPE_MENU,
	        DS_TYPE_META);
	for (i = 0; i < DS_MOTIONS; i++) fprintf(f, "%s\t%d ms\n", MOTION[i].name, MOTION[i].ms);
}

static void line(char *out, size_t n)
{
	snprintf(out, n, "%s", theme()->name);
}

static unsigned tick(unsigned now)
{
	zr_tick(&g_ds.rig, now);
	if (g_ds.sec == 3 || (g_ds.played_at && now - g_ds.played_at < (unsigned)MOTION[g_ds.sel].ms + 50))
		redraw_at(now + 16);
	return (unsigned)(g_ds.sec * 64 + g_ds.sel) * 131u + (unsigned)g_ds.top +
	       (g_ds.sec == 3 || g_ds.played_at ? now / 16 : 0);
}

static bool no_run(void) { return false; }

static bool shot(app *a, const char *what)
{
	int sec;

	for (sec = 0; sec < DS_SECTIONS; sec++) {
		char id[32];

		snprintf(id, sizeof id, sec ? "design-%s" : "design", sec ? SECTION[sec] : "");
		for (char *p = id; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
		if (strcmp(what, id)) continue;
		enter();
		g_ds.sec = sec;
		dt_page_draw(a);
		return true;
	}
	return false;
}

const dt_page_ops devtools_design_ops = {
	.enter = enter, .leave = leave, .keys = keys, .back = back, .body = body, .snap = snap,
	.line = line, .tick = tick, .wants_run = no_run, .run = NULL, .shot = shot,
};
