/* SPDX-License-Identifier: GPL-3.0-only */
#include "gamern_screen.h"

#include "app.h"
#include "card2.h"
#include "card2_shelf.h"
#include "card2lib.h"
#include "card2io.h"
#include "collect.h"
#include "db.h"
#include "gamedel.h"
#include "gamern.h"
#include "gamern_ask.h"
#include "hare.h"
#include "hometoast.h"
#include "keyboard.h"
#include "panel.h"
#include "shelfbuild.h"
#include "snapshelf.h"        /* snapshelf_media_changed */
#include "syncd.h"
#include "syncgroups.h"
#include "ui.h"
#include "wdog.h"
#include "xfer.h"
#include "xfer_screen.h"      /* lib_read_again */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static void rename_say(toast_tone tone, str_id text)
{
	hometoast_sentences(TOASTART_CARD, tone, T(text), true);
}

/* ---- Rename (DESIGN.md 11.41, src/gamern.h) --------------------------------
 *
 * The details page's row above Delete Game. A opens the keyboard on the
 * game's name, its file's stem, as the card has it; START takes the new
 * one. A name no card takes, or one another game or file has, says why
 * and opens the keyboard again on what was typed. Then the plan, held
 * against every other game on the shelves as Delete Game's is, is run, the
 * library's rows follow, and the shelf puts the game in its place under its
 * new name, its title emptied so the new name is what shows. True when it
 * was renamed; a toast says what went wrong.
 *
 * A game whose file keeps its name (gr_shown_only: an arcade set, a port)
 * has the same keyboard on the name it shows, under its own title, its
 * quiet line led by a note that the file keeps its name, and the name it
 * would have back dimmed in the field once that is empty: START sets the
 * name every screen shows (gr_shown_set), an empty field the one it had
 * back, and the shelves show it at once (refresh_game_titles). No file is
 * touched. */
static bool rename_shown(app *a, int owner, const game_entry *g)
{
	const system_cfg *s = &a->sys.systems[owner];
	char folder[CFG_STR], file[LIB_PATH], name[LIB_NAME], typed[LIB_NAME], plain[LIB_NAME];
	gr_why why;

	/* Its name in the library is kept by the folder it is in on its own
	 * card (src/card2_shelf.h) */
	snprintf(folder, sizeof folder, "%s", game_folder(s, g));
	snprintf(file, sizeof file, "%s", g->file);
	snprintf(name, sizeof name, "%s", g->name);
	snprintf(typed, sizeof typed, "%s", g->title[0] ? g->title : g->name);
	gr_shown_plain(folder, file, name, plain, sizeof plain);
	kb_note_next(T(S_GAMEMENU_RENAME_SHOWN_NOTE));
	kb_placeholder_next(plain);
	if (keyboard_prompt(a, T(S_GAMEMENU_RENAME_SHOWN), typed, (int)sizeof typed) != KB_ACCEPT ||
	    !a->running)
		return false;
	why = gr_shown_set(folder, file, name, typed);
	fprintf(stderr, "rename: %s %s shown as \"%s\" (%d)\n", s->tag, file, typed, (int)why);
	if (why == GR_SAME) return false;
	if (why != GR_OK) {
		rename_say(TOAST_FAILED, S_GAMEMENU_RENAME_FAILED);
		return false;
	}
	/* Every shelf with the game on it, Favorites, Recents and the
	 * collections too, each in its order again with its cursor kept; and a
	 * card with no picture, whose ground comes from the name, drawn again */
	refresh_game_titles(a);
	snapshelf_media_changed();
	return true;
}

/* The shelves after a rename: the game in its place under its new name on
 * every shelf with it, and on Favorites the cursor where its copy went */
static void shelf_follow(app *a, const char *tag, const char *file, const char *new_file,
                         const char *new_name, bool again)
{
	sysview *v;

	shelf_rename_game(a, tag, file, new_file, new_name);
	if (again) lib_read_again(a, false);
	v = &a->view[a->sys_cursor];
	if (!v->owner) return;
	for (int k = 0; k < v->list.count; k++)
		if (!strcmp(sv_game(v, k)->file, new_file) &&
		    !strcmp(a->sys.systems[v->owner[k]].tag, tag)) {
			v->cursor = k;
			cf_reset(&v->cf, k);
			break;
		}
}

/* The second card's copies of the system card's games, which no shelf shows:
 * a save one of them shares is copied, not moved, as for any other game */
typedef struct { gd_other *others; int no, cap; } copies_ctx;

static void a_copy(const card2_both *b, void *ctx)
{
	copies_ctx *c = ctx;

	if (c->no < c->cap) c->others[c->no++] = (gd_other){ b->folder, b->file, b->name, b->hooked, b->dir };
}

/* The free games' list follows a rename: the game is still one (src/starter.h) */
static void starter_follow(const char *folder, const char *file, const char *new_file)
{
	char list[LIB_PATH];

	snprintf(list, sizeof list, "%s/starter.txt", P_SHARED);
	if (starter_rename(list, folder, file, new_file)) starter_read(list, P_ROMS);
}

bool game_rename(app *a, int owner, const game_entry *g, char *now, size_t nown)
{
	const system_cfg *s = &a->sys.systems[owner];
	char tag[sizeof s->tag], folder[CFG_STR], core[CFG_STR], exts[CFG_STR], roms[LIB_PATH];
	char file[LIB_PATH], name[LIB_NAME], typed[LIB_NAME], clean[LIB_NAME];
	char card_saves[CFG_STR * 2], card_states[CFG_STR * 2], card_cheats[CFG_STR * 2];
	gd_card card;
	gd_game gg;
	gd_other *others = NULL;
	gr_plan *plan;
	gr_done done;
	int no = 0, cap = 0, rows, colls, i, k;
	const bool on_card2 = g->card != 0;
	bool twice;

	/* What was left open is held first: what is held waits (src/gamern.c) */
	if (!syncd_hold_open()) {
		rename_say(TOAST_WARNING, S_GAMEMENU_RENAME_WAITS);
		return false;
	}
	/* Its file after: the same, but for a rename of the file itself */
	if (now) snprintf(now, nown, "%s", g->file);
	if (gr_shown_only(s->core, g->file, g->dir)) return rename_shown(a, owner, g);
	/* Copies: the shelf's entries move once the game takes its name */
	snprintf(tag, sizeof tag, "%s", s->tag);
	/* The folder it is in on its own card (src/card2_shelf.h): a second
	 * card's game's files, details and states go by that folder's name */
	snprintf(folder, sizeof folder, "%s", game_folder(s, g));
	snprintf(roms, sizeof roms, "%s", game_roms_root(s, g));
	snprintf(core, sizeof core, "%s", s->core);
	snprintf(exts, sizeof exts, "%s", s->exts);
	snprintf(file, sizeof file, "%s", g->file);
	snprintf(name, sizeof name, "%s", g->name);
	snprintf(typed, sizeof typed, "%s", g->name);
	snprintf(card_saves, sizeof card_saves, "%s/Saves", P_CARD);
	snprintf(card_states, sizeof card_states, "%s/.zyperos", P_SHARED);

	/* Every other game of every system, at every depth of its folders
	 * (sys_games), the systems off the home too (app.parked): what one
	 * folder of a shelf shows is not all that shares a name */
	for (i = 0; i < sys_kept(a); i++)
		if (!a->view[i].owner && !is_mp4(&a->sys.systems[i])) cap += sys_games(&a->view[i])->count;
	if (card2_lib_held()) cap += card2_listing_both_count(card2_lib_held());
	if (cap > 0) others = malloc((size_t)cap * sizeof *others);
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
	if (others) {
		copies_ctx c = { others, no, cap };

		card2_both_each(a_copy, &c);
		no = c.no;
	}
	if (!(plan = malloc(sizeof *plan)) || (cap > 0 && !others)) {
		free(others);
		free(plan);
		rename_say(TOAST_FAILED, S_GAMEMENU_RENAME_FAILED);
		return false;
	}
	snprintf(card_cheats, sizeof card_cheats, "%s/Cheats", P_CARD);
	/* What Sync shares of them stays under the old name too, for the other
	 * devices' game of that name */
	card = (gd_card){ roms, card_saves, card_states, card_cheats,
	                  gr_synced(syncd_on(), syncd_groups()), true };
	gg = (gd_game){ folder, tag, core, exts, file, name, g->dir };
	for (;;) {
		if (keyboard_prompt(a, T(S_GAMEMENU_RENAME), typed, (int)sizeof typed) != KB_ACCEPT ||
		    !a->running) {
			free(others);
			free(plan);
			return false;
		}
		if (gr_plan_make(&card, &gg, others, no, typed, plan)) {
			/* A game at that name in another folder of its shelf
			 * (src/library.h), on either card, is the same game to the
			 * shelf, which would then list one of the two */
			if (!strcasecmp(plan->new_file, file) ||
			    !card2_game_taken(s, P_ROMS, roms, folder, plan->new_file)) break;
			plan->why = GR_TAKEN;
			snprintf(plan->bad, sizeof plan->bad, "%s", plan->new_file);
		}
		fprintf(stderr, "rename: %s %s to \"%s\" refused (%d): %s\n", tag, file, typed,
		        (int)plan->why, plan->bad);
		if (plan->why == GR_SAME) { free(others); free(plan); return false; }
		if (plan->why != GR_BAD_NAME && plan->why != GR_TAKEN) {
			if (plan->why == GR_WAITS) rename_say(TOAST_WARNING, S_GAMEMENU_RENAME_WAITS);
			else rename_say(TOAST_FAILED, S_GAMEMENU_RENAME_FAILED);
			free(others);
			free(plan);
			return false;
		}
		/* Said, and the keyboard again on what was typed, tidied */
		rename_say(TOAST_WARNING, plan->why == GR_TAKEN ? S_GAMEMENU_RENAME_TAKEN : S_GAMEMENU_RENAME_INVALID);
		if (gr_name_ok(typed, clean, sizeof clean)) snprintf(typed, sizeof typed, "%s", clean);
	}
	free(others);

	/* Its video may be the one playing on the shelf behind the panel */
	snap_off();
	gr_do(plan, tag, &done, &rows, &colls);
	for (i = 0; i < plan->n; i++)
		fprintf(stderr, "rename: %s %s -> %s\n",
		        plan->carry[i] == GR_CARRY_THERE ? "left" : plan->carry[i] == GR_CARRY_OVER ? "copy over" : plan->copy[i] ? "copy" : "move",
		        plan->from[i], plan->to[i]);
	fprintf(stderr, "rename: %s %s is %s: %d moved, %d copied, %d stayed, gamelist.xml %s\n", tag, file,
	        plan->new_file, done.moved + done.game_moved, done.copied, done.failed,
	        done.es_list ? "followed" : "untouched");
	if (!done.game_moved) {
		free(plan);
		rename_say(TOAST_FAILED, done.full ? S_GAMEMENU_SYSTEM_FULL : S_GAMEMENU_RENAME_FAILED);
		return false;
	}
	fprintf(stderr, "rename: %d library rows, %d collections followed\n", rows, colls);
	if (!on_card2) starter_follow(folder, file, plan->new_file);
	if (now) snprintf(now, nown, "%s", plan->new_file);
	/* The one another folder of the shelf has at the old name comes onto it,
	 * as after a delete (src/gamedel_screen.c) */
	twice = !on_card2 && strcasecmp(plan->new_file, file) &&
	        card2_game_twice(s, P_ROMS, roms, folder, file);
	shelf_follow(a, tag, file, plan->new_file, plan->new_name, twice);
	if (done.failed || done.unsynced || colls < 0)
		rename_say(TOAST_WARNING, S_GAMEMENU_RENAME_PARTLY);
	free(plan);
	return true;
}

/* ---- a rename the File Transfer page asked for (src/gamern_ask.h) -------- */

/* The second card's games root in `root` (NULL with no card in) and its
 * folders, by a read of the card made now (`read`): the listing the shelves
 * hold may be older than the folder a game is in. False when a card is in and
 * its folders are not all known: then nothing moves */
static bool second_card(const systems_cfg *all, card2_listing *read, const char **root)
{
	const char *games = xfer_card2_games();
	struct stat st;

	*root = NULL;
	if (!games[0]) return true;
	if (!card2_listing_read(all, P_ROMS, games, read))
		return card2io_stat(games, &st) != 0 && errno == ENOENT;   /* no games folder */
	if (read->unread_n) return false;
	*root = games;
	return true;
}

/* Room for an entry each: every folder of every shelf, and on the second card */
#define GR_ENTRIES (LIB_SHELF_FOLDERS + CFG_MAX_SYSTEMS)

/* An entry for each folder of each system's shelf (src/library.h, "The folders
 * of one shelf"), with `second`'s folders beside them (NULL: no second card).
 * How many */
static int shelf_entries(const systems_cfg *all, const card2_listing *second, gr_system *sys)
{
	int n = 0;

	for (int i = 0; i < all->count; i++) {
		const system_cfg *s = &all->systems[i];
		const int first = n;
		const char *f;
		int two = 0;

		if (is_mp4(s) || !s->folder[0]) continue;
		for (int k = 0; n < GR_ENTRIES && (f = lib_shelf_folder(s->home, s->folder, k, NULL)); k++)
			sys[n++] = (gr_system){ s, NULL, f };
		for (int k = 0; second && k < second->count; k++) {
			if (strcmp(second->shelves[k].tag, s->tag)) continue;
			if (first + two == n) {
				if (n >= GR_ENTRIES) break;
				sys[n++] = (gr_system){ s, NULL, "" };
			}
			sys[first + two++].folder2 = second->shelves[k].folder;
		}
	}
	return n;
}

/* Every system there is, as systems.cfg has them with the folders the shelves
 * read. Not the shelves held: a system turned off, one with no game at the
 * last read and one this handheld cannot run have files a rename must count */
static systems_cfg *every_system(void)
{
	systems_cfg *all = malloc(sizeof *all);
	char path[CFG_STR * 2];

	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	if (!all || !cfg_load_systems(path, all)) {
		free(all);
		return NULL;
	}
	shelf_folders_apply(all);
	return all;
}

/* What the page is told for an answer that renamed nothing */
static void refusal(const gr_asked *got, char *said, size_t n)
{
	const char *dot, *start, *end;
	char folder[LIB_NAME];

	switch (got->how) {
	case GR_ASK_OPEN:
		snprintf(said, n, "%s", T(S_HARE_RENAME_OPEN));
		break;
	case GR_ASK_ENDING:
		dot = strrchr(got->file, '.');
		snprintf(said, n, T(S_HARE_RENAME_ENDING), dot ? dot : "");
		break;
	case GR_ASK_IN_FOLDER:
		/* the folder that is the game: the last one above its launch file */
		end = strrchr(got->file, '/');
		for (start = end; start > got->file && start[-1] != '/'; start--)
			;
		snprintf(folder, sizeof folder, "%.*s", (int)(end - start), start);
		snprintf(said, n, T(S_HARE_RENAME_FOLDER), folder);
		break;
	case GR_ASK_NAMED:
		start = strrchr(got->file, '/');
		snprintf(said, n, T(S_HARE_RENAME_INSTEAD), start ? start + 1 : got->file);
		break;
	default:
		snprintf(said, n, "%s",
		         T(got->why == GR_TAKEN ? S_GAMEMENU_RENAME_TAKEN
		           : got->why == GR_BAD_NAME || got->why == GR_SAME ? S_GAMEMENU_RENAME_INVALID
		           : got->why == GR_KEEPS_NAME ? S_HARE_RENAME_KEEPS
		           : got->why == GR_WAITS ? S_GAMEMENU_RENAME_WAITS
		           : got->full ? S_GAMEMENU_SYSTEM_FULL : S_GAMEMENU_RENAME_FAILED));
		break;
	}
}

/* The serial of the second card that is in, as cardslot's state file says it
 * now (read into *st), else NULL */
static const char *card2_in(card2_state *st)
{
	return card2_read(card2_state_path(), st) && st->state == CARD2_MOUNTED && st->serial[0] ? st->serial
	                                                                                          : NULL;
}

/* From the databases, as at a start Sync has not read them yet */
static unsigned shared_now(void)
{
	return gr_synced(db_get_int(db_dev(), "sync.on", 0) == 1, syncgroups_mask(db_dev()));
}

const char *game_moving(const char *from, const char *to)
{
	const char *games = xfer_card2_games();
	char playing[CFG_STR * 2];
	gr_system sys[GR_ENTRIES];
	systems_cfg *all;
	gr_move_how how;
	gr_places at = { 0 };
	card2_state in;
	struct stat st;
	int n = 0;

	wdog_hold("games moved from the page");   /* the database and the card (wdog.h) */
	all = every_system();
	/* The second card's folder names as the last read had them: nothing here
	 * reads a whole card for a move. A system it had no folder of is looked
	 * for in one of the system's own name */
	if (all) n = shelf_entries(all, games[0] ? card2_lib_held() : NULL, sys);
	for (int i = 0; games[0] && i < n; i++)
		if (!sys[i].folder2 && (!i || sys[i - 1].s != sys[i].s)) sys[i].folder2 = sys[i].s->folder;
	snprintf(playing, sizeof playing, "%s/.playing", P_ROOT);
	at.roms = P_ROMS;
	at.roms2 = games[0] ? games : NULL;
	at.playing = playing;
	at.card2 = card2_in(&in);
	at.keep_saves = shared_now();
	how = all ? gr_move_note(&at, sys, n, from, to) : GR_MOVE_NOT_NOTED;
	free(all);
	wdog_release();
	if (how == GR_MOVE_OPEN)
		return card2io_stat(from, &st) == 0 && S_ISDIR(st.st_mode) ? T(S_HARE_FOLDER_OPEN)
		                                                           : T(S_HARE_RENAME_OPEN);
	if (how == GR_MOVE_TAKEN) return T(S_GAMEMENU_RENAME_TAKEN);
	if (how == GR_MOVE_NOT_NOTED) return T(S_HARE_NOT_PLACED);
	return NULL;
}

void game_moved(void)
{
	games_moved_finish(NULL);
}

int games_moved_finish(const char *start_card)
{
	card2_state in;
	int n;

	if (!gr_moves_waiting()) return 0;
	wdog_hold("games moved from the page");
	n = gr_moves_finish(start_card, card2_in(&in), shared_now());
	wdog_release();
	return n;
}

void game_rename_asked(app *a)
{
	char from[XFER_PATH_MAX], to[XFER_NAME_MAX], said[XFER_NAME_MAX + 128] = "";
	char saves[CFG_STR * 2], states[CFG_STR * 2], cheats[CFG_STR * 2], playing[CFG_STR * 2];
	gr_system sys[GR_ENTRIES];
	card2_listing read = { 0 };
	gr_places at;
	gr_asked got;
	systems_cfg *all;
	const char *root2 = NULL;
	int n = 0;

	if (!hare_rename_take(from, sizeof from, to, sizeof to)) return;
	/* What was left open is held first: what is held waits (src/gamern.c) */
	if (!syncd_hold_open()) {
		hare_rename_done(HARE_RENAME_NO, T(S_GAMEMENU_RENAME_WAITS));
		return;
	}
	wdog_hold("a rename from the page");     /* whole cards read (wdog.h) */
	all = every_system();
	if (!all || !second_card(all, &read, &root2)) {
		card2_listing_free(&read);
		free(all);
		wdog_release();
		hare_rename_done(HARE_RENAME_NO, T(S_GAMEMENU_RENAME_FAILED));
		return;
	}
	n = shelf_entries(all, root2 ? &read : NULL, sys);
	snprintf(saves, sizeof saves, "%s/Saves", P_CARD);
	snprintf(states, sizeof states, "%s/.zyperos", P_SHARED);
	snprintf(cheats, sizeof cheats, "%s/Cheats", P_CARD);
	snprintf(playing, sizeof playing, "%s/.playing", P_ROOT);
	at = (gr_places){ P_ROMS, root2, saves, states, cheats, playing, NULL,
	                  gr_synced(syncd_on(), syncd_groups()) };
	/* Its video may be the one playing on the shelf behind */
	snap_off();
	gr_ask(&at, sys, n, from, to, &got);
	card2_listing_free(&read);
	if (got.how == GR_ASK_NOT_A_GAME) {
		hare_rename_done(HARE_RENAME_PLAIN, "");
	} else if (got.how != GR_ASK_DONE) {
		refusal(&got, said, sizeof said);
		fprintf(stderr, "rename: %s from the page refused (%d, %d)\n", from, (int)got.how, (int)got.why);
		hare_rename_done(HARE_RENAME_NO, said);
	} else {
		const gr_system *in = &sys[got.system];
		const size_t w = strlen(P_ROMS);

		if (!strncmp(from, P_ROMS, w) && from[w] == '/')   /* not the second card's */
			starter_follow(in->folder ? in->folder : in->s->folder, got.file, got.new_file);
		if (got.hidden) {
			card2_shelf_reread();       /* Storage's list of the copies */
			lib_read_again(a, false);   /* by its new name a game of the shelf */
		} else shelf_follow(a, sys[got.system].s->tag, got.file, got.new_file, got.new_name, got.twice);
		hare_rename_done(HARE_RENAME_DONE, got.partly ? T(S_GAMEMENU_RENAME_PARTLY) : "");
	}
	free(all);
	wdog_release();
}
