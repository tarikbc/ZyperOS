/* SPDX-License-Identifier: GPL-3.0-only */
/* Collections' screens. See src/collect_screen.h. */
#include "collect_screen.h"
#include "keyboard.h"

#include "card2_shelf.h"
#include "card2lib.h"
#include "collect.h"
#include "db.h"
#include "gamedel_screen.h"
#include "menu_panel.h"
#include "panel.h"
#include "search.h"     /* sr_fold */
#include "shelfbuild.h"
#include "ui.h"
#include "uisound.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

/* A line names it in any of its system's folders, on either card, as the
 * shelf finds it (coll_resolve, src/shelfbuild.c), for a game can move
 * between them */
static bool listed(int i, const system_cfg *s, const char *file)
{
	const char *f, *root;

	for (int k = 0; (f = card2_system_folder(s, P_ROMS, k, &root)); k++)
		if (coll_has(i, f, file)) return true;
	return false;
}

static bool found(int i, const system_cfg *s, const game_entry *g)
{
	char title[LIB_NAME * 2], name[LIB_NAME * 2];

	if (!coll_filter(i)[0] || !shelf_is_game(s, g) || coll_without(i, game_system_folder(s, g), g->file)) return false;
	sr_fold(g->title, title, sizeof title);
	sr_fold(g->name, name, sizeof name);
	return coll_matches(i, title, name);
}

bool collect_has(int i, const system_cfg *s, const game_entry *g)
{
	return listed(i, s, g->file) || found(i, s, g);
}

/* Off its list, and left out of what its filter finds */
static bool game_out(int i, const system_cfg *s, const game_entry *g)
{
	const char *f, *root;
	bool ok = true;

	for (int k = 0; (f = card2_system_folder(s, P_ROMS, k, &root)); k++)
		if (coll_has(i, f, g->file)) ok = coll_remove(i, f, g->file) && ok;
	if (found(i, s, g)) ok = coll_leave_out(i, game_system_folder(s, g), g->file) && ok;
	return ok;
}

void collect_value(const system_cfg *s, const game_entry *g, char *out, size_t n)
{
	int in = 0;

	for (int i = 0; i < coll_count(); i++) in += collect_has(i, s, g);
	if (in) snprintf(out, n, T(S_COLLECT_IN), in);
	else if (n) out[0] = '\0';
}

/* Why a name typed for a collection cannot be one, as a message */
static const char *name_why(coll_name_err why)
{
	return why == COLL_NAME_LONG ? T(S_COLLECT_NAME_LONG)
	     : why == COLL_NAME_TAKEN ? T(S_COLLECT_NAME_TAKEN)
	     : T(S_GAMEMENU_RENAME_INVALID);
}

/* The keyboard for a collection's name, `title` over it, on `typed`, again
 * on what was typed while the name cannot be one: true with a name that
 * can, for collection `self` (-1 a new one) */
static bool ask_name(app *a, const char *title, char *typed, size_t n, int self)
{
	coll_name_err why;

	for (;;) {
		/* A new name's first letter a capital (2026-11-19: a name's
		 * keyboard starts with Shift on); a name being
		 * changed opens on its own letters, where this does nothing */
		kb_capital_next();
		if (keyboard_prompt(a, title, typed, (int)n) != KB_ACCEPT || !a->running) return false;
		if ((why = coll_name_check(typed, self)) == COLL_NAME_OK) return true;
		fprintf(stderr, "coll: \"%s\" is no name for a collection (%d)\n", typed, (int)why);
		result_message(a, title, name_why(why));
		if (!a->running) return false;
	}
}

/* ---- Add to Collection ---------------------------------------------------- */

typedef struct {
	const system_cfg *s;
	game_entry g;
	char folder[CFG_STR], file[LIB_PATH];      /* where a new line names it */
	bool changed;
	unsigned char sound[COLL_MAX + 2];
} collect_ctx;

static int cp_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	collect_ctx *c = ctx;
	int n = 0;

	*heading = T(S_COLLECT_ADD);
	for (int i = 0; i < coll_count() && n < max - 2; i++) {
		rows[n] = (menu_row){ coll_name(i), collect_has(i, c->s, &c->g) ? MENU_TICK : NULL, true };
		/* Its own sounds: in, the reward; out, back */
		c->sound[n++] = MENU_SND_OWN;
	}
	if (n) {
		c->sound[n] = 0;
		rows[n++] = MENU_RULE;
	}
	c->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_COLLECT_NEW), NULL, true };
	return n;
}

static menu_result cp_key(app *a, void *ctx, in_button key, int sel)
{
	collect_ctx *c = ctx;
	char typed[COLL_NAME * 2];
	int at;

	if (key != IN_ACCEPT) return MENU_STAY;
	if (sel >= 0 && sel < coll_count()) {
		bool in = collect_has(sel, c->s, &c->g);

		if (!(in ? game_out(sel, c->s, &c->g) : coll_add(sel, c->folder, c->file))) {
			uisound_play(DS_SOUND_DENY);
			fprintf(stderr, "coll: %s could not take %s/%s\n", coll_name(sel), c->folder, c->file);
			result_message(a, T(S_COLLECT_ADD), T(S_COLLECT_FAILED));
			return MENU_STAY;
		}
		uisound_play(in ? DS_SOUND_BACK : DS_SOUND_REWARD);
		fprintf(stderr, "coll: %s/%s %s %s\n", c->folder, c->file, in ? "out of" : "into", coll_name(sel));
		c->changed = true;
		return MENU_STAY;
	}
	/* New Collection: its name, the game its first; the cursor on it */
	typed[0] = '\0';
	if (ask_name(a, T(S_COLLECT_NEW), typed, sizeof typed, -1)) {
		if ((at = coll_create(typed, c->folder, c->file)) < 0) {
			fprintf(stderr, "coll: could not make \"%s\"\n", typed);
			result_message(a, T(S_COLLECT_NEW), T(S_COLLECT_FAILED));
		} else {
			uisound_play(DS_SOUND_REWARD);
			fprintf(stderr, "coll: made %s with %s/%s\n", coll_name(at), c->folder, c->file);
			c->changed = true;
			menu_cursor_to(at);
		}
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return MENU_STAY;
}

bool collect_page(app *a, int owner, const game_entry *g, unsigned accent)
{
	/* Its own: the shelves can be read again under the page, and the place
	 * in systems[] is another system's then */
	const system_cfg own = a->sys.systems[owner];
	collect_ctx c;

	memset(&c, 0, sizeof c);
	c.s = &own;
	c.g = *g;
	snprintf(c.folder, sizeof c.folder, "%s", game_system_folder(c.s, g));
	snprintf(c.file, sizeof c.file, "%s", g->file);
	menu_run(a, &(menu_style){ .accent = accent, .fixed_w = menu_std_width(a), .sound = c.sound },
	         cp_build, cp_key, &c);
	return c.changed;
}

/* ---- the Collections shelf's menu ---------------------------------------- */

int collect_at(app *a, sysview **vout)
{
	int s = shelf_coll_at(a);
	sysview *v;

	if (shelf_is_pin(a, a->sys_cursor)) {
		if (vout) *vout = &a->view[a->sys_cursor];
		return shelf_pin_coll(a, a->sys_cursor);
	}
	if (s < 0 || s != a->sys_cursor) return -1;
	v = &a->view[s];
	if (vout) *vout = v;
	if (v->dir[0]) return coll_find(v->dir);
	if (v->cursor < 0 || v->cursor >= v->list.count || !sv_game(v, v->cursor)->folder) return -1;
	return coll_find(sv_game(v, v->cursor)->file);
}

/* After a collection left the top (deleted, or its last game taken out), the
 * cursor on the one after it in A to Z, or the last */
static void cursor_after(app *a, const char *gone)
{
	int s = shelf_coll_at(a), i;
	sysview *v;

	if (s < 0 || a->sys_cursor != s) return;
	v = &a->view[s];
	if (v->dir[0]) return;
	for (i = 0; i < v->list.count; i++)
		if (strcasecmp(sv_game(v, i)->file, gone) > 0) break;
	v->cursor = i < v->list.count ? i : v->list.count - 1;
	if (v->cursor < 0) v->cursor = 0;
	cf_reset(&v->cf, v->cursor);
	games_reset(&v->row, v->cursor, v->list.count, plat_now_ms());
}

/* The shelves made again after collection c's own place came, went or has
 * another name, the player on it wherever it is now: its own place, or its
 * folder on the Collections shelf; the home when it has neither */
static void refresh_on(app *a, int c)
{
	char tag[8];
	int s;

	coll_home_tag(c, tag, sizeof tag);
	refresh_collections_shelf(a);
	if (shelf_pin_land(a, tag)) {
		a->screen = SCREEN_GAMES;
		return;
	}
	if ((s = shelf_coll_at(a)) >= 0 && shelf_coll_show(a, s, coll_name(c)) && a->view[s].dir[0]) {
		a->sys_cursor = s;
		a->screen = SCREEN_GAMES;
		games_reset(&a->view[s].row, a->view[s].cursor, a->view[s].list.count, plat_now_ms());
	} else {
		a->screen = SCREEN_SYSTEMS;
	}
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* The keyboard for a filter's words, on `typed`, again on what was typed
 * while it finds nothing; "" is taken when `none`. True with one kept. */
static bool ask_filter(app *a, char *typed, size_t n, bool none, int *games)
{
	for (;;) {
		if (keyboard_prompt(a, T(S_COLLECT_FILTER_ASK), typed, (int)n) != KB_ACCEPT || !a->running) return false;
		*games = shelf_filter_count(a, typed);
		if (*games > 0) return true;
		if (none && !coll_filter_words(typed)) { typed[0] = '\0'; return true; }
		result_message(a, T(S_COLLECT_FILTER), T(S_COLLECT_FILTER_NONE));
		if (!a->running) return false;
	}
}

bool collect_filter_screen(app *a)
{
	int c = collect_at(a, NULL), games;
	char typed[COLL_FILTER], name[COLL_NAME];

	if (c < 0) return false;
	snprintf(name, sizeof name, "%s", coll_name(c));
	snprintf(typed, sizeof typed, "%s", coll_filter(c));
	if (!ask_filter(a, typed, sizeof typed, coll_games(c) > 0, &games)) return false;
	if (!strcmp(typed, coll_filter(c))) return false;
	if (!coll_set(c, typed, coll_home(c, NULL, 0))) {
		fprintf(stderr, "coll: could not change %s's filter\n", name);
		result_message(a, T(S_COLLECT_FILTER), T(S_COLLECT_FAILED));
		return false;
	}
	fprintf(stderr, "coll: %s takes \"%s\", %d game%s\n", name, typed, games, games == 1 ? "" : "s");
	refresh_collections_shelf(a);
	return true;
}

bool collect_home_turn(app *a)
{
	int c = collect_at(a, NULL), pins = 0;
	bool home = !coll_home(c, NULL, 0);
	char filter[COLL_FILTER];

	if (c < 0) return false;
	for (int i = 0; i < coll_count(); i++) pins += coll_home(i, NULL, 0);
	if (home && pins >= COLL_PINS) {
		uisound_play(DS_SOUND_DENY);
		result_message(a, T(S_COLLECT_HOME), T(S_COLLECT_HOME_FULL));
		return false;
	}
	snprintf(filter, sizeof filter, "%s", coll_filter(c));
	if (!coll_set(c, filter, home)) {
		result_message(a, T(S_COLLECT_HOME), T(S_COLLECT_FAILED));
		return false;
	}
	fprintf(stderr, "coll: %s %s\n", coll_name(c), home ? "has its own place on the home" : "is on the Collections shelf");
	refresh_on(a, c);
	return true;
}

int collect_new_screen(app *a)
{
	char filter[COLL_FILTER] = "", typed[COLL_NAME * 2], title[128];
	int games, at, pins = 0;
	size_t n;

	if (!ask_filter(a, filter, sizeof filter, false, &games)) return -1;
	/* Its first word, a capital first, is a name to start from */
	n = strcspn(filter, ",");
	snprintf(typed, sizeof typed, "%.*s", (int)(n < COLL_NAME - 1 ? n : COLL_NAME - 1), filter);
	if (typed[0] >= 'a' && typed[0] <= 'z') typed[0] = (char)(typed[0] - 32);
	if (typed[0] == '-') typed[0] = '\0';
	snprintf(title, sizeof title, T(S_COLLECT_NAME_ASK), games);
	if (!ask_name(a, title, typed, sizeof typed, -1)) return -1;
	for (int i = 0; i < coll_count(); i++) pins += coll_home(i, NULL, 0);
	if ((at = coll_create_filter(typed, filter, pins < COLL_PINS)) < 0) {
		fprintf(stderr, "coll: could not make \"%s\"\n", typed);
		result_message(a, T(S_COLLECT_NEW_SMART), T(S_COLLECT_FAILED));
		return -1;
	}
	uisound_play(DS_SOUND_REWARD);
	fprintf(stderr, "coll: made %s of \"%s\", %d game%s\n", coll_name(at), filter, games, games == 1 ? "" : "s");
	return at;
}

bool collect_rename_screen(app *a)
{
	sysview *v = NULL;
	int c = collect_at(a, &v), at;
	char typed[COLL_NAME * 2], was[COLL_NAME];

	if (c < 0) return false;
	snprintf(was, sizeof was, "%s", coll_name(c));
	snprintf(typed, sizeof typed, "%s", was);
	if (!ask_name(a, T(S_GAMEMENU_RENAME), typed, sizeof typed, c)) return false;
	if ((at = coll_rename(c, typed)) < 0) {
		fprintf(stderr, "coll: could not rename %s to \"%s\"\n", was, typed);
		result_message(a, T(S_GAMEMENU_RENAME), T(S_COLLECT_FAILED));
		return false;
	}
	fprintf(stderr, "coll: %s is %s\n", was, coll_name(at));
	/* Kept by its new name: in it, the shelf stays in it; on the top, the
	 * cursor stays on its card */
	if (shelf_is_pin(a, a->sys_cursor)) {
		refresh_on(a, at);
		return true;
	}
	if (v->dir[0]) snprintf(v->dir, sizeof v->dir, "%s", coll_name(at));
	else snprintf(sv_game(v, v->cursor)->file, sizeof sv_game(v, v->cursor)->file, "%s", coll_name(at));
	refresh_collections_shelf(a);
	return true;
}

void collect_remove_game(app *a)
{
	sysview *v = NULL;
	int c = collect_at(a, &v), o;
	char name[COLL_NAME];

	if (c < 0 || (!v->dir[0] && !shelf_is_pin(a, a->sys_cursor)) || v->cursor < 0 || v->cursor >= v->list.count) return;
	o = v->owner[v->cursor];
	snprintf(name, sizeof name, "%s", coll_name(c));
	if (!game_out(c, &a->sys.systems[o], sv_game(v, v->cursor))) {
		uisound_play(DS_SOUND_DENY);
		result_message(a, T(S_COLLECT_REMOVE), T(S_COLLECT_FAILED));
		return;
	}
	fprintf(stderr, "coll: %s/%s out of %s\n", game_folder(&a->sys.systems[o], sv_game(v, v->cursor)),
	        sv_game(v, v->cursor)->file, name);
	refresh_collections_shelf(a);
	/* Its last game: the shelf on its top, on the collection after it */
	cursor_after(a, name);
}

static cq_id delete_cq(int c)
{
	return coll_filter(c)[0] ? CQ_SMART_DELETE : CQ_COLLECT_DELETE;
}

bool collect_delete_ask(app *a, int c)
{
	char q[COLL_NAME + 512], name[COLL_NAME];
	cq_id id;

	if (c < 0 || c >= coll_count()) return false;
	id = delete_cq(c);
	snprintf(name, sizeof name, "%s", coll_name(c));
	cq_text(id, q, sizeof q, name);
	if (!confirm_ask(a, id, q) || !a->running) return false;
	if (!coll_delete(c)) {
		fprintf(stderr, "coll: could not delete %s\n", name);
		result_message(a, T(id == CQ_SMART_DELETE ? S_COLLECT_DELETE_SMART : S_COLLECT_DELETE), T(S_COLLECT_FAILED));
		return false;
	}
	fprintf(stderr, "coll: deleted %s\n", name);
	return true;
}

bool collect_delete_screen(app *a)
{
	sysview *v = NULL;
	int c = collect_at(a, &v);
	char name[COLL_NAME];

	if (c < 0) return false;
	snprintf(name, sizeof name, "%s", coll_name(c));
	if (!collect_delete_ask(a, c)) return false;
	v->dir[0] = '\0';
	refresh_collections_shelf(a);
	cursor_after(a, name);
	return true;
}

/* ---- one frame of each, for a shot ---------------------------------------- */

void collect_page_preview(app *a, int sel)
{
	sysview *v = &a->view[a->sys_cursor];
	collect_ctx c;
	menu_row rows[COLL_MAX + 2];
	const char *heading;
	int owner, n;

	if (v->list.count == 0 || sv_game(v, v->cursor)->folder) return;
	owner = shelf_owner(a, a->sys_cursor, v->cursor);
	memset(&c, 0, sizeof c);
	c.s = &a->sys.systems[owner];
	c.g = *sv_game(v, v->cursor);
	snprintf(c.folder, sizeof c.folder, "%s", game_system_folder(c.s, sv_game(v, v->cursor)));
	snprintf(c.file, sizeof c.file, "%s", sv_game(v, v->cursor)->file);
	n = cp_build(&c, rows, COLL_MAX + 2, &heading);
	if (sel < 0 || sel >= n || !rows[sel].live) sel = 0;
	draw_shelf(a);
	ui_scrim(a->r, 0);
	menu_draw(a, heading, rows, n, sel, menu_std_width(a), a->sys.systems[owner].accent);
}

void collect_delete_preview(app *a)
{
	int c = collect_at(a, NULL);
	char q[COLL_NAME + 512];

	if (c < 0) return;
	cq_text(delete_cq(c), q, sizeof q, coll_name(c));
	draw_shelf(a);
	ui_scrim(a->r, 0);
	confirm_preview(a, delete_cq(c), q);
}
