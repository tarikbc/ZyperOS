/* SPDX-License-Identifier: GPL-3.0-only */
#include "gamedel_screen.h"
#include "hometoast.h"
#include "syncd.h"

#include "app.h"
#include "apps_screen.h"
#include "card2_shelf.h"
#include "card2lib.h"
#include "artsrc.h"
#include "collect.h"
#include "gamedel.h"
#include "panel.h"
#include "pico8.h"
#include "portinfo.h"
#include "shelfbuild.h"
#include "sys_menu.h"
#include "ui.h"
#include "xfer_screen.h"      /* lib_read_again */

#include <stdio.h>
#include <string.h>

/* ---- Delete Game (DESIGN.md 11.31, src/gamedel.h) -------------------------
 *
 * The details page's last row. A asks first, in the panel every question
 * with two answers asks in (confirm_ask, src/confirmq.h): the question,
 * then Cancel and Delete side by side, the cursor on Cancel, B the same as
 * Cancel. The question names the game, says what goes and that it cannot be
 * undone, and wraps to the panel however long the name is.
 *
 * Nothing is read or deleted until the yes: no work per frame, and the
 * listing of the other games and the plan are built once, on that press,
 * under one frame that says so (11.8). */

/* One frame of the question over the shelf, Cancel focused, for a shot */
void delete_ask_preview(app *a)
{
	sysview *v = &a->view[a->sys_cursor];
	char q[LIB_NAME + 512];

	if (v->list.count == 0) return;
	/* On an app: Remove App's question (src/apps_screen.h) */
	if (is_apps(&a->sys.systems[shelf_owner(a, a->sys_cursor, v->cursor)])) {
		apps_remove_preview(a);
		return;
	}
	cq_text(CQ_GAME_DELETE, q, sizeof q, sv_game(v, v->cursor)->title);
	draw_shelf(a);
	ui_scrim(a->r, 0);
	confirm_preview(a, CQ_GAME_DELETE, q);
}

bool game_delete_keeps_saves(void) { return syncd_on(); }

/* A game that stays, and why: it would not go (TOAST_FAILED), or is not to
 * (TOAST_WARNING) */
static void stays(toast_tone tone, const char *why)
{
	hometoast_sentences(TOASTART_TRASH, tone, why, true);
}

static void stays_named(str_id why, const char *name)
{
	hometoast_about(TOASTART_TRASH, TOAST_WARNING, name, T(why), true);
}

void deleted_say(unsigned long long bytes)
{
	char sz[24], said[96];

	sys_menu_bytes(bytes, sz, sizeof sz);
	snprintf(said, sizeof said, T(S_GAMEMENU_DELETED), sz);
	hometoast_sentences(TOASTART_TRASH, TOAST_DONE, said, true);
}

/* The yes: the plan, held against every other game on the shelves, run, the
 * rows forgotten and the shelf put right in place. True when the game went;
 * a toast says so either way with `say`, and the one before it that it is
 * happening (not in a shot, nor for one of many). */
bool game_delete_now(app *a, int owner, const game_entry *g, bool say)
{
	const system_cfg *s = &a->sys.systems[owner];
	char tag[sizeof s->tag], folder[CFG_STR], core[CFG_STR], exts[CFG_STR], roms[LIB_PATH];
	char file[LIB_PATH], name[LIB_NAME], card_saves[CFG_STR * 2], card_states[CFG_STR * 2];
	char card_cheats[CFG_STR * 2];
	gd_card card;
	gd_game gg;
	gd_other *others = NULL;
	gd_plan *plan;
	gd_done done;
	int no = 0, cap = 0, i, k;
	const bool on_card2 = g->card != 0;
	bool twice;

	/* Copies: the shelf's entries move once the game is off it */
	snprintf(tag, sizeof tag, "%s", s->tag);
	/* The folder it is in on its own card (src/card2_shelf.h): a second
	 * card's game's files, details and states go by that folder's name */
	snprintf(folder, sizeof folder, "%s", game_folder(s, g));
	snprintf(roms, sizeof roms, "%s", game_roms_root(s, g));
	snprintf(core, sizeof core, "%s", s->core);
	snprintf(exts, sizeof exts, "%s", s->exts);
	snprintf(file, sizeof file, "%s", g->file);
	snprintf(name, sizeof name, "%s", g->name);
	snprintf(card_saves, sizeof card_saves, "%s/Saves", P_CARD);
	snprintf(card_states, sizeof card_states, "%s/.zyperos", P_SHARED);
	if (say) wait_toast(a, TOASTART_TRASH, T(S_GAMEMENU_DELETING));

	/* Every other game on the card's own shelves and the systems off the
	 * home (app.parked) - not Favorites', whose games are on them too, and
	 * not MP4's albums */
	for (i = 0; i < sys_kept(a); i++)
		if (!a->view[i].owner && !is_mp4(&a->sys.systems[i])) cap += sys_games(&a->view[i])->count;
	if (cap > 0 && !(others = malloc((size_t)cap * sizeof *others))) cap = 0;
	for (i = 0; i < sys_kept(a) && others; i++) {
		const system_cfg *o = &a->sys.systems[i];
		bool hooked = lib_shelf_hooked(o->exts);

		if (a->view[i].owner || is_mp4(o) || !o->folder[0]) continue;
		const game_list *gl = sys_games(&a->view[i]);

		for (k = 0; k < gl->count && no < cap; k++) {
			const game_entry *e = &gl->items[k];

			if (!strcmp(game_folder(o, e), folder) && e->card == g->card && !strcmp(e->file, file))
				continue;
			others[no++] = (gd_other){ game_folder(o, e), e->file, e->name, hooked, e->dir };
		}
	}

	snprintf(card_cheats, sizeof card_cheats, "%s/Cheats", P_CARD);
	/* Sync on: only the game goes; its saves, states and cheats stay, here and on
	 * the other devices (DESIGN.md 11.83) */
	card = (gd_card){ roms, card_saves, card_states, card_cheats, syncd_on(), false };
	gg = (gd_game){ folder, tag, core, exts, file, name, g->dir };
	if (!(plan = malloc(sizeof *plan)) || (cap > 0 && !others)) {
		free(others);
		free(plan);
		if (say) stays(TOAST_FAILED, T(S_GAMEMENU_DELETE_FAILED));
		return false;
	}
	if (!gd_plan_make(&card, &gg, others, no, plan)) {
		fprintf(stderr, "delete: %s %s refused (%s): %s\n", tag, file,
		        plan->why == GD_BIOS ? "a BIOS set" : plan->why == GD_OUTSIDE
		        ? "outside its folders" : "too many paths", plan->bad);
		if (!say) ;
		else if (plan->why == GD_BIOS) stays_named(S_GAMEMENU_DELETE_BIOS, name);
		else if (plan->why == GD_RUNTIME) stays(TOAST_WARNING, T(S_GAMEMENU_DELETE_RUNTIME));
		else if (plan->why == GD_PORT_UNKNOWN) stays_named(S_GAMEMENU_DELETE_PORT_UNKNOWN, name);
		else stays(TOAST_FAILED, T(plan->why == GD_OUTSIDE ? S_GAMEMENU_DELETE_OUTSIDE : S_GAMEMENU_DELETE_FAILED));
		free(others);
		free(plan);
		return false;
	}
	free(others);

	/* Its video may be the one playing on the shelf behind the panel */
	snap_off();
	gd_plan_run(plan, &done);
	/* What went, and what would not: the paths with nothing there are
	 * the rest of the plan, and say nothing */
	for (i = 0; i < plan->n; i++)
		if (done.went[i] != GD_NOT_THERE)
			fprintf(stderr, "delete: %s %s %s\n", done.went[i] == GD_WENT ? "deleted" : "KEPT, would not go:",
			        plan->kind[i] == GD_FILE || plan->kind[i] == GD_BESIDE ||
			        plan->kind[i] == GD_STATE ? "file" : "folder", plan->path[i]);
	fprintf(stderr, "delete: %s %s: %d files and %d folders, %llu bytes, %d still there, "
	        "%d shared and kept\n", tag, file, done.files, done.folders, done.bytes,
	        done.failed, plan->kept);
	free(plan);
	if (!done.game_gone) {
		if (say) stays(TOAST_FAILED, T(S_GAMEMENU_DELETE_FAILED));
		return false;
	}
	fprintf(stderr, "delete: %d library rows\n",
	        gd_forget_with(folder, tag, file, syncd_on() && (syncd_groups() & (1u << SG_LISTS)), syncd_on()));
	/* and its lines in the collections (src/collect.h): a list naming a
	 * game that is gone would be a line nothing can play */
	fprintf(stderr, "delete: %d collection%s\n", coll_forget(folder, file), "s followed");
	/* and where its cover and Before's came from (src/artsrc.h) */
	artsrc_forget(folder, name);
	/* The same game in another folder of its shelf (src/library.h), left
	 * out while this one was on it, takes its place: the card is read again
	 * behind the shelf, as when a game is copied on. Not in a shot, which
	 * has no loop to put it there. */
	twice = say && !on_card2 && card2_game_twice(s, P_ROMS, roms, folder, file);
	shelf_drop_game(a, tag, file);
	if (twice) lib_read_again(a, false);
	if (say && done.failed) stays(TOAST_WARNING, T(S_GAMEMENU_DELETE_PARTLY));
	else if (say) deleted_say(done.bytes);
	return true;
}

/* A on Delete Game: a BIOS set says why it stays; anything else asks first.
 * True when the game went (game_delete_now). */
bool game_delete(app *a, int owner, const game_entry *g)
{
	char q[LIB_NAME + 512];
	bool yes;

	const system_cfg *s = owner >= 0 && owner < sys_kept(a) ? &a->sys.systems[owner] : NULL;
	bool port = s && !strcmp(s->core, "port");

	/* Splore's entry is your PICO-8's browser, no file on the card */
	if (s && !strcmp(s->tag, P8_TAG) && splore_file(g->file)) {
		stays(TOAST_WARNING, T(S_PICO8_SPLORE_STAYS));
		return false;
	}
	if (gd_is_bios(g->file)) {
		stays_named(S_GAMEMENU_DELETE_BIOS, g->name);
		return false;
	}
	/* A port says why it stays before anything is asked: PortMaster, which
	 * every port runs on, and a port nothing names its folders for
	 * (src/portinfo.h). Its folders are on its own card: the second
	 * card's Ports folder for a port there (src/card2_shelf.h) */
	if (port) {
		char dir[LIB_PATH * 2], (*f)[PI_NAME] = malloc(PI_ITEMS * sizeof *f);
		pi_port *ports = malloc(PI_MAX * sizeof *ports);
		int np, nf = 0;
		bool kept = false;

		snprintf(dir, sizeof dir, "%s/%s", game_roms_root(s, g), game_folder(s, g));
		if (pi_runtime(g->file)) {
			stays(TOAST_WARNING, T(S_GAMEMENU_DELETE_RUNTIME));
			kept = true;
		} else if (f && ports) {
			np = pi_scan(dir, ports, PI_MAX);
			nf = pi_folders(dir, ports, np, g->file, f, PI_ITEMS);
			if (!nf) stays_named(S_GAMEMENU_DELETE_PORT_UNKNOWN, g->title);
			kept = !nf;
		}
		free(f);
		free(ports);
		if (kept) return false;
	}
	/* A port's question says its folders go, its saves in them (DESIGN.md
	 * 11.31): a port keeps nothing in Saves/. The name stays in the
	 * question, however long: it wraps (my pick, 2026-11-22) */
	{
		/* Sync on: the question says the saves and states stay, but for a
		 * port, whose states go too */
		cq_id cq;
		char states[LIB_PATH * 2];

		snprintf(states, sizeof states, "%s/.zyperos", P_SHARED);
		if (!port) cq = syncd_on() ? CQ_GAME_DELETE_SYNC : CQ_GAME_DELETE;
		else if (gd_port_states(states, game_folder(s, g), g->file)) cq = CQ_PORT_DELETE_STATES;
		else cq = CQ_PORT_DELETE;

		cq_text(cq, q, sizeof q, g->title);
		yes = confirm_ask(a, cq, q);
	}
	if (!yes || !a->running) return false;
	return game_delete_now(a, owner, g, true);
}
