/* SPDX-License-Identifier: GPL-3.0-only */
#include "lights_screen.h"
#include "menu_panel.h"
#include "menu_pick.h"
#include "design.h"
#include "look.h"
#include "theme.h"
#include "shelfbuild.h"

#include "app.h"
#include "coreopt_defs.h"
#include "panel.h"
#include "platform.h"

#include <SDL.h>
#include <SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* MENU > Side Lights: a switch for each part of what the lights show
 * (src/sidelights.h, sys_menu_lights_rows). Each change goes to the card at
 * once and the gauge reads it again, so the lights follow the row. The row
 * under the cursor plays its part on the lights, On or Off, while the
 * cursor stays on it (side_lights_preview_step, each pass of the menu).
 *
 * Where the lights are RGB (plat_rgb_lights), a rule and the look at rest
 * under the parts (sys_menu_lights_rest_rows): Color, Effect and
 * Brightness, each opening its list on A, and each zone a switch. Their
 * rows show the look at rest on the lights while the cursor is on them, and
 * a list the choice under its cursor (side_lights_preview_rest), saved only
 * when A takes it.
 *
 * Where the lights are one whose device tree names its colours
 * (side_one_read: the R36S's red and green), a rule and Color under the
 * parts: Left and Right step the light at rest through what it can show,
 * Off too where it can go dark, saved at once, so the light shows it as it
 * changes. A turns two over, and opens the list of three. */
#define LIGHTS_ROWS (LP_COUNT + LIGHTS_REST_ROWS)
#define ID_REST 100          /* a row's id: a part, ID_REST + LR_*, or -1 the rule */

typedef struct {
	unsigned char sound[LIGHTS_ROWS];
	int ids[LIGHTS_ROWS];
	menu_choice choice[LIGHTS_ROWS];
	int sel;                      /* the menu's cursor (menu_style.sel_out) */
	side_lights_preview pv;
} lights_page;

/* The page that is open, for its lists' cursor (LIGHTS_REST_HOVER) */
static lights_page *g_lights_pg;

/* The zones' words and their rows' names, from the profile */
static const char *g_zone_word[SIDE_ZONES_MAX + 1], *g_zone_name[SIDE_ZONES_MAX];
static int g_zones;

/* The one light's two colours as its tree names them, read once: the tree
 * does not change while the launcher runs. Read under
 * ZYPEROS_DEVTOOLS_ROOT where that is set, the stand-in tree a computer's
 * shots and checks give (src/devtools_page.h, dt_path). False where the
 * lights are not one such LED: no Color row. */
static bool lights_one_colors(side_one *out)
{
	static int known = -1;
	static side_one colors;

	if (known < 0) known = plat_one_light() && side_one_read(getenv("ZYPEROS_DEVTOOLS_ROOT"), &colors);
	if (known) *out = colors;
	return known == 1;
}

/* What the setting's line needs that it does not hold: the theme's accent
 * now, for Theme Accent, and the zones' words (side_lights_env). Before any
 * read or write of the setting. */
void lights_rest_env(void)
{
	const dev_light_zone *z = plat_light_zones();
	const ds_rgb ac = DS_ACCENT[look_now()->accent];

	for (g_zones = 0; z && z[g_zones].word && g_zones < SIDE_ZONES_MAX; g_zones++) {
		g_zone_word[g_zones] = z[g_zones].word;
		g_zone_name[g_zones] = T((str_id)z[g_zones].name);
	}
	g_zone_word[g_zones] = NULL;
	side_lights_env((unsigned)ac.r << 16 | (unsigned)ac.g << 8 | ac.b, g_zones ? g_zone_word : NULL);
}

/* The theme's accent changed (Theme, its Reset): the line again where the
 * lights show it, Theme Accent at rest, so the gauge has its new colour */
void lights_accent_changed(void)
{
	side_lights on;
	side_rest r;

	if (!plat_rgb_lights()) return;
	lights_rest_env();
	on = plat_side_lights();
	r = side_rest_of(on);
	if (r.effect != SL_REST_OFF && r.color == SIDE_COLOR_ACCENT) plat_side_lights_set(on);
}

/* A list of the look at rest: the choice under its cursor on the lights
 * (lights_rest_at, below) */
static void lights_rest_at(void *ctx, int k);
static const ds_hover LIGHTS_REST_HOVER = { .at = lights_rest_at };

/* Color, Effect and Brightness's choices, in the order their Left and
 * Right go, with Effect's notes and Brightness's one */
static void lights_choices(lights_page *pg, int n, side_lights on)
{
	const side_rest r = side_rest_of(on);
	static const char *ones[SL_ONE_RESTS];
	side_one_rest rests[SL_ONE_RESTS];
	side_one one;
	static const char *colors[1 + DS_ACCENTS], *effects[SL_REST_EFFECTS], *enotes[SL_REST_EFFECTS];
	static const char *glows[SL_GLOW_LEVELS], *gnotes[SL_GLOW_LEVELS];
	int i;

	for (i = 0; i <= DS_ACCENTS; i++) colors[i] = side_rest_color_name(i);
	for (i = 0; i < SL_REST_EFFECTS; i++) {
		effects[i] = side_rest_effect_name((side_rest_effect)i);
		enotes[i] = side_rest_effect_note((side_rest_effect)i);
	}
	for (i = 0; i < SL_GLOW_LEVELS; i++) {
		glows[i] = side_glow_name((side_glow)i);
		gnotes[i] = side_glow_note();
	}
	memset(pg->choice, 0, sizeof pg->choice);
	for (i = 0; i < n; i++) {
		switch (pg->ids[i]) {
		case ID_REST + LR_COLOR:
			pg->choice[i] = (menu_choice){ .n = 1 + DS_ACCENTS, .cur = (unsigned char)r.color,
			                               .labels = colors, .hover = &LIGHTS_REST_HOVER };
			break;
		case ID_REST + LR_EFFECT:
			pg->choice[i] = (menu_choice){ .n = SL_REST_EFFECTS, .cur = (unsigned char)r.effect,
			                               .labels = effects, .notes = enotes, .hover = &LIGHTS_REST_HOVER };
			break;
		case ID_REST + LR_GLOW:
			pg->choice[i] = (menu_choice){ .n = SL_GLOW_LEVELS, .cur = (unsigned char)r.glow,
			                               .labels = glows, .notes = gnotes, .hover = &LIGHTS_REST_HOVER };
			break;
		case ID_REST + LR_ONE: {
			int k, m = lights_one_colors(&one) ? side_one_choices(one, rests) : 0, cur = 0;

			for (k = 0; k < m; k++) {
				ones[k] = side_one_name(one, rests[k]);
				if (rests[k] == side_one_now(one, on)) cur = k;
			}
			if (m > 2)
				pg->choice[i] = (menu_choice){ .n = (unsigned char)m, .cur = (unsigned char)cur,
				                               .labels = ones };
			break;
		}
		}
	}
}

/* The page's rows: the parts, then the look at rest where the lights are
 * RGB. Each row's id in pg->ids. */
static int lights_rows(lights_page *pg, menu_row *rows)
{
	side_light_part parts[LP_COUNT];
	int rest[LIGHTS_REST_ROWS];
	side_lights on;
	side_one one;
	int n, m, i;

	if (plat_rgb_lights()) lights_rest_env();
	on = plat_side_lights();
	n = sys_menu_lights_rows(on, plat_side_light_parts(), rows, parts);
	for (i = 0; i < n; i++) pg->ids[i] = (int)parts[i];
	if (plat_rgb_lights()) {
		m = sys_menu_lights_rest_rows(on, g_zone_name, g_zones, rows + n, rest);
		for (i = 0; i < m; i++) pg->ids[n + i] = rest[i] == LR_NONE ? -1 : ID_REST + rest[i];
		n += m;
	} else if (lights_one_colors(&one)) {
		m = sys_menu_lights_one_rows(on, one, rows + n, rest);
		for (i = 0; i < m; i++) pg->ids[n + i] = rest[i] == LR_NONE ? -1 : ID_REST + rest[i];
		n += m;
	}
	for (i = 0; i < n; i++) pg->sound[i] = pg->ids[i] >= 0 ? MENU_SND_RING : 0;
	lights_choices(pg, n, on);
	return n;
}

/* The look at rest as row `id` would make it with choice `k` (k < 0: as
 * it is). Color and Brightness show it steady while Effect is Off, so
 * there is something to see. */
static side_rest lights_look(int id, int k)
{
	side_rest r = side_rest_of(plat_side_lights());
	const bool off = r.effect == SL_REST_OFF;

	if (id == ID_REST + LR_EFFECT && k >= 0) r.effect = (side_rest_effect)k;
	else if (off && id != ID_REST + LR_EFFECT) r.effect = SL_REST_STEADY;
	if (id == ID_REST + LR_COLOR && k >= 0) r.color = k;
	if (id == ID_REST + LR_GLOW && k >= 0) r.glow = (side_glow)k;
	return r;
}

/* The row under the cursor on the lights: a part's pattern, or the look at
 * rest */
static void lights_preview(lights_page *pg, int n, int k)
{
	char line[48];
	const int at = pg->sel < 0 ? 0 : pg->sel >= n ? n - 1 : pg->sel, id = n > 0 ? pg->ids[at] : -1;
	bool say;

	/* The one light's Color shows itself: the light at rest, no preview */
	if (id >= ID_REST && id != ID_REST + LR_ONE)
		say = side_lights_preview_rest(&pg->pv, lights_look(id, k), plat_now_ms(), line, sizeof line);
	else               say = side_lights_preview_step(&pg->pv, id >= 0 && id < ID_REST ? (side_light_part)id : LP_COUNT,
	                                                  plat_now_ms(), line, sizeof line);
	if (say) plat_side_lights_say(line);
}

/* A list of the look at rest: the choice under its cursor on the lights,
 * said again each second as the gauge wants (ds_hover's `at`, every pass) */
static void lights_rest_at(void *ctx, int k)
{
	lights_page *pg = g_lights_pg;
	menu_row rows[LIGHTS_ROWS];
	int n;

	(void)ctx;
	if (!pg || k < 0) return;
	n = lights_rows(pg, rows);
	lights_preview(pg, n, k);
}

static int lights_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	lights_page *pg = ctx;
	int n;

	(void)max;
	*heading = T(S_PANEL_SIDE_LIGHTS);
	n = lights_rows(pg, rows);
	lights_preview(pg, n, -1);
	return n;
}

/* `v` stepped by `d` over `n`: round, or stopping at the ends */
static int lights_step(int v, int d, int n, bool round)
{
	v += d;
	if (round) return (v % n + n) % n;
	return v < 0 ? 0 : v >= n ? n - 1 : v;
}

static menu_result lights_key(app *a, void *ctx, in_button key, int sel)
{
	lights_page *pg = ctx;
	menu_row rows[LIGHTS_ROWS];
	const int d = key == IN_LEFT ? -1 : 1;
	int n = lights_rows(pg, rows), id;
	side_lights on;
	side_rest r;

	(void)a;
	if (key != IN_LEFT && key != IN_RIGHT && key != IN_ACCEPT) return MENU_STAY;
	if (sel < 0 || sel >= n || (id = pg->ids[sel]) < 0) return MENU_STAY;
	on = plat_side_lights();
	if (id < ID_REST) {
		plat_side_lights_set(side_lights_flip(on, (side_light_part)id));
		return MENU_STAY;
	}
	/* The one light's Color: round what it can show */
	if (id == ID_REST + LR_ONE) {
		side_one one;

		if (!lights_one_colors(&one)) return MENU_STAY;
		plat_side_lights_set(side_one_step(one, on, d));
		return MENU_CHANGED;
	}
	/* The look at rest: Color and Effect go round, a set of names;
	 * Brightness, a scale, stops at its ends; a zone turns over. A on the
	 * three opens their list (the runner's) and never comes here. */
	r = side_rest_of(on);
	switch (id - ID_REST) {
	case LR_COLOR:  r.color = lights_step(r.color, d, 1 + DS_ACCENTS, true); break;
	case LR_EFFECT: r.effect = (side_rest_effect)lights_step((int)r.effect, d, SL_REST_EFFECTS, true); break;
	case LR_GLOW: {
		const int g = lights_step((int)r.glow, d, SL_GLOW_LEVELS, false);

		if (g == (int)r.glow) return MENU_STAY;
		r.glow = (side_glow)g;
		break;
	}
	default:
		r.unlit ^= 1u << (id - ID_REST - LR_ZONE);
		break;
	}
	plat_side_lights_set(side_rest_put(on, r));
	return MENU_CHANGED;
}

/* The Color row's colour, a dot before its value as Theme's Accent row
 * has one: the colour the lights show at rest */
static void lights_row_mark(app *a, const menu_row *row, int right, int cy, float on_fill)
{
	const side_lights on = plat_side_lights();
	side_one one;
	unsigned rgb;

	(void)on_fill;
	if (row->label != T(S_LIGHTS_COLOR)) return;
	if (lights_one_colors(&one)) {
		const side_one_rest at = side_one_now(one, on);

		/* The one light's colour; none on Off, or where it may be
		 * either of two */
		if (at == SL_ONE_DARK || (at == SL_ONE_LOW && one.low_or)) return;
		rgb = side_rest_rgb(at == SL_ONE_HIGH ? one.high : one.low);
	} else
		rgb = side_rest_rgb(side_rest_of(on).color);
	ui_round_rect(a->r, &(SDL_Rect){ right - 34, cy - 17, 34, 34 }, 17, ui_col(theme()->edge, 255));
	ui_round_rect(a->r, &(SDL_Rect){ right - 32, cy - 15, 30, 30 }, 15, ui_col(theme()->surface, 255));
	ui_round_rect(a->r, &(SDL_Rect){ right - 28, cy - 11, 22, 22 }, 11,
	              (SDL_Color){ (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255 });
}

/* A language on from the next frame: its words (src/i18n.h) and its faces
 * (src/ui.h), every panel measured again for them, and kept: the setting,
 * and the boot screen's words (tick_boot_theme) */
void language_apply(app *a, lang l, bool keep)
{
	i18n_set(l);
	ui_fonts_for(l);
	ui_text_memo_clear();
	a->menu_w = 0;
	/* The shelves whose names are words and not a system's: Favorites and
	 * Recents, named when the shelves were built (src/shelfbuild.c) */
	shelf_groups_rename(a);
	if (!keep) return;
	db_set_str(db_dev(), "language", lang_code(l));
	boot_theme_changed();
	/* Core Settings' cached OPTION descs and Diatom's GET_LANGUAGE were for
	 * the old tongue; drop the cache and restart the resident with --language. */
	codefs_cache_clear(P_USERDATA);
	plat_resident_restart();
	fprintf(stderr, "language: %s\n", lang_code(l));
}

/* MENU > Language (DESIGN.md 11.30; my pick in the languages lab,
 * 2026-11-07): the five, each in its own words and its own face, a tick on
 * the one that is on and the cursor on it. A chooses it and goes back to the
 * menu, which is drawn in it from the next frame; B leaves it as it was. */
int language_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	language_page *pg = ctx;
	int i;

	*heading = T(S_MENU_LANGUAGE);
	for (i = 0; i < LANG_COUNT && i < max; i++) {
		/* Each name in its own face: ui_text draws Chinese in the Chinese
		 * face whatever is on (src/ui.h); the tick on the one kept, while
		 * the screen is in the one under the cursor */
		rows[i] = (menu_row){ lang_name((lang)i), i == pg->kept ? MENU_TICK : NULL, true };
		pg->sound[i] = 0;
	}
	return i;
}

static void language_show(void *app_, int k)
{
	if (k >= 0 && k < LANG_COUNT && (lang)k != i18n_lang()) language_apply(app_, (lang)k, false);
}

static void language_undo(void *app_, int kept)
{
	language_show(app_, kept);
}

const ds_hover LANGUAGE_HOVER = { .show = language_show, .undo = language_undo };

/* POWER or the idle timer on the page: the kept language back, then off */
static menu_result language_power(app *a, void *ctx)
{
	ds_hover_end(&((language_page *)ctx)->run);
	power_off(a);
	return MENU_DONE;
}

static void language_at(app *a, void *ctx, int sel)
{
	language_page *pg = ctx;

	(void)a;
	ds_hover_at(&pg->run, sel, plat_now_ms());
}

/* A takes the one under the cursor: the kept one back first, then the
 * chosen one on and saved */
static menu_result language_key(app *a, void *ctx, in_button key, int sel)
{
	language_page *pg = ctx;

	if (key != IN_ACCEPT || sel < 0 || sel >= LANG_COUNT) return MENU_STAY;
	ds_hover_end(&pg->run);
	if (sel != pg->kept) language_apply(a, (lang)sel, true);
	return MENU_DONE;
}

void language_screen(app *a)
{
	static language_page pg;

	memset(&pg, 0, sizeof pg);
	pg.kept = (int)i18n_lang();
	ds_hover_begin(&pg.run, &LANGUAGE_HOVER, a, pg.kept, pg.kept, plat_now_ms());
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a),
	                           .sound = pg.sound, .start_sel = pg.kept, .at = language_at,
                           .on_power = language_power },
	         language_build, language_key, &pg);
	/* B, MENU or POWER: the kept one back */
	ds_hover_end(&pg.run);
}

/* --lights-page ROW: the page over the shelf, as menu_run draws it, the
 * cursor on ROW and the lights left alone (a host shot). Nothing where the
 * handheld has no lights, as MENU has no row there. */
void lights_shot_draw(app *a, int row)
{
	static lights_page pg;
	menu_row rows[LIGHTS_ROWS];
	int n;

	if (!plat_side_light_parts()) return;
	memset(&pg, 0, sizeof pg);
	n = lights_rows(&pg, rows);
	ui_scrim(a->r, 0);
	g_row_mark = lights_row_mark;
	menu_draw(a, T(S_PANEL_SIDE_LIGHTS), rows, n, row >= 0 && row < n ? row : 0, menu_std_width(a), MENU_ZYPEROS);
	g_row_mark = NULL;
}

/* --lights-pick ROW: that row's choices (Color's, Effect's or
 * Brightness's) and its label, for the host shot of its list open over
 * the page; NULL for a row with none */
const menu_choice *lights_shot_choice(int row, const char **label)
{
	static lights_page pg;
	static menu_row rows[LIGHTS_ROWS];
	int n;

	if (!plat_side_light_parts()) return NULL;
	memset(&pg, 0, sizeof pg);
	n = lights_rows(&pg, rows);
	if (row < 0 || row >= n || !pg.choice[row].n) return NULL;
	*label = rows[row].label;
	return &pg.choice[row];
}

/* --rows-report: the page's rows where the handheld has the lights
 * (menu_rows_print, tools/menu-rows-check.py) */
void lights_rows_report(void)
{
	static lights_page pg;
	menu_row rows[LIGHTS_ROWS];
	int n;

	if (!plat_side_light_parts()) return;
	memset(&pg, 0, sizeof pg);
	n = lights_rows(&pg, rows);
	menu_rows_print("lights", rows, n, pg.sound, pg.choice);
}

void lights_screen(app *a)
{
	lights_page pg = { .sel = 0 };
	char line[48];

	g_lights_pg = &pg;
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg.sound,
	                           .choices = pg.choice, .sel_out = &pg.sel, .row_mark = lights_row_mark },
	         lights_build, lights_key, &pg);
	g_lights_pg = NULL;
	/* The lights back to what they show on their own */
	if (side_lights_preview_end(&pg.pv, line, sizeof line)) plat_side_lights_say(line);
}
