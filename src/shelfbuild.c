/* SPDX-License-Identifier: GPL-3.0-only */
#include "shelfbuild.h"

#include "appmoves.h"
#include "apps_screen.h"
#include "bgm.h"
#include "card2.h"
#include "card2_shelf.h"
#include "card2lib.h"
#include "collect.h"
#include "db.h"
#include "esmedia.h"
#include "favorites.h"
#include "folderpick.h"
#include "gamedel.h"
#include "gamern.h"
#include "homesys.h"
#include "macfiles.h"
#include "mp4c.h"
#include "mp4keys.h"   /* MP4_TAG */
#include "mp4moved.h"
#include "pathrows.h"
#include "vidstate.h"
#include "mp4resume.h"
#include "music_screen.h"
#include "musicdl.h"
#include "pico8.h"
#include "pminstall.h"
#include "portzip_run.h"
#include "savedlib.h"
#include "search.h"     /* sr_fold */
#include "shelf_draw.h"   /* no_games */
#include "shelfdir.h"
#include "album_read.h"
#include "album_immich.h"
#include "album_screen.h"
#include "shotname.h"
#include "shots_screen.h"
#include "sort.h"
#include "stats.h"
#include "texload.h"
#include "theme.h"
#include "ui.h"
#include "wdog.h"

#include <dirent.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Drop systems with nothing in them.
 *
 * A card is a promise that opening it leads somewhere, and nine cards where
 * three have games is eight swipes to find the one you wanted. systems.cfg
 * stays the full list of what ZyperOS knows how to run; this is only what is
 * worth showing today.
 *
 * Compacted in place rather than filtered at draw time because sys_cursor
 * indexes sys.systems[] directly in a dozen places - the tint, the card art,
 * the launch, the resume - and an index layer over all of them would be a lot
 * of surface for a cosmetic rule. Both arrays move together or the shelf
 * shows one system's card over another's games.
 *
 * Textures are not freed here: this runs before prime_home, so there
 * are none yet. */
/* The systems with games as the last scan found them, shown or not, in the
 * home's order: MENU > Display > Home Systems's rows (shelf_have_list) */
static shelf_have g_have[CFG_MAX_SYSTEMS];
static int g_nhave;

int shelf_have_list(const shelf_have **out)
{
	if (out) *out = g_have;
	return g_nhave;
}

/* A shelf's listing let go, as it leaves the home */
static void view_free(sysview *v)
{
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	free(v->album);
	lib_free(&v->list);
	shelf_dirs_free(v);
	memset(v, 0, sizeof *v);
}

/* And a system with games turned off there (src/homesys.h) leaves the home
 * the same way, but its listing is kept, after the home's shelves (app.parked,
 * sys_kept): its games stay on Favorites and Recents, start from there and
 * resume at boot on them, as Davistoa asked to hide every system and live in
 * Favorites (my OK, 2026-11-19). Random Game and Search are the home's and
 * leave them out. A home left with no game at all has them back on it
 * (show_off_systems).
 *
 * A system whose cores need GPU frames on a handheld without them
 * (config/systems.cfg's needs lines, plat_gpu_frames: the Brick today) leaves
 * the home with its listing let go, and it is no row of Home Systems either,
 * as it could not be turned on. Its games leave Favorites, Recents and the
 * resume at boot with it, so none reaches a core that cannot run it. */
static void hide_empty_systems(app *a)
{
	system_cfg *off_sys = NULL;
	sysview *off_view = NULL;
	int i, n = 0, off = 0, kept = 0, gpu = 0;

	g_nhave = 0;
	a->parked = 0;
	for (i = 0; i < a->sys.count; i++) {
		sysview *v = &a->view[i];

		if (v->list.count <= 0) continue;
		if (a->sys.systems[i].needs_gpu_frames && !plat_gpu_frames()) {
			view_free(v);
			gpu++;
			continue;
		}
		if (g_nhave < CFG_MAX_SYSTEMS) {
			snprintf(g_have[g_nhave].tag, sizeof g_have[0].tag, "%s", a->sys.systems[i].tag);
			snprintf(g_have[g_nhave].name, sizeof g_have[0].name, "%s", a->sys.systems[i].name);
			g_nhave++;
		}
		if (!homesys_shown(a->sys.systems[i].tag)) {
			/* Set aside, and put after the home's shelves below: the home's
			 * are compacted over this slot */
			if (!off_sys) {
				off_sys = malloc((size_t)a->sys.count * sizeof *off_sys);
				off_view = malloc((size_t)a->sys.count * sizeof *off_view);
			}
			if (off_sys && off_view) {
				off_sys[kept] = a->sys.systems[i];
				off_view[kept++] = *v;
				memset(v, 0, sizeof *v);
			} else {
				view_free(v);   /* no memory: off the home and the groups, as before */
			}
			off++;
			continue;
		}
		if (n != i) {
			a->sys.systems[n] = a->sys.systems[i];
			a->view[n] = a->view[i];
			memset(&a->view[i], 0, sizeof a->view[i]);
		}
		n++;
	}
	if (n + off + gpu != a->sys.count)
		fprintf(stderr, "scan: %d of %d systems have games\n", n + off + gpu, a->sys.count);
	if (off)
		fprintf(stderr, "scan: %d of them off the home (MENU > Home Systems), "
		        "%d kept for Favorites and Recents\n", off, kept);
	if (gpu)
		fprintf(stderr, "scan: %d of them need GPU frames, which this handheld has not\n", gpu);
	a->sys.count = n;
	for (i = 0; i < kept; i++) {
		a->sys.systems[n + i] = off_sys[i];
		a->view[n + i] = off_view[i];
	}
	a->parked = kept;
	free(off_sys);
	free(off_view);
	if (a->sys_cursor >= n) a->sys_cursor = n ? n - 1 : 0;
}

/* Every system with games turned off the home, and no group with a game of
 * theirs: the empty home would say the card has no games, so the systems
 * turned off are on the home, this build only, and home.hidden stays as it
 * is (my OK, 2026-12-03). MENU > Home Systems keeps one system on, so only a
 * setting from elsewhere leaves a home so: ZyperOS Installer's Systems step
 * with every system the card has games for turned off, or the one system on
 * whose games left the card. After the groups, which may show their games,
 * and before MP4 and Album, which can each keep the home open on their own. */
static void show_off_systems(app *a)
{
	if (a->parked <= 0 || !no_games(a)) return;
	fprintf(stderr, "home: every system with games is off the home and no group shows one: "
	        "the %d of them on the home, home.hidden kept\n", a->parked);
	a->sys.count += a->parked;
	a->parked = 0;
}

/* ---- folders on a shelf (src/shelfdir.h) ---- */

void shelf_dirs_init(sysview *v)
{
	game_list *all;
	int nf;

	v->dir[0] = '\0';
	v->nfold = 0;
	if (v->all || !sd_any(&v->list) || !(all = malloc(sizeof *all))) return;
	*all = v->list;
	memset(&v->list, 0, sizeof v->list);
	if ((nf = sd_build(all, "", &v->list)) < 0) {
		/* No memory for the top's folders: every game, as it always was */
		lib_free(&v->list);
		v->list = *all;
		free(all);
		return;
	}
	v->all = all;
	v->nfold = nf;
}

void shelf_dirs_free(sysview *v)
{
	if (v->all) {
		lib_free(v->all);
		free(v->all);
		v->all = NULL;
	}
	v->nfold = 0;
	v->dir[0] = '\0';
}

bool shelf_show_dir(sysview *v, const char *dir)
{
	game_list shown = { 0 };
	char want[LIB_PATH];
	int nf, i;

	if (!v->all) return false;
	snprintf(want, sizeof want, "%s", dir ? dir : "");
	/* Up to the nearest folder that still holds a game: one emptied under
	 * it (a delete, a transfer) is no folder any more */
	for (;;) {
		if ((nf = sd_build(v->all, want, &shown)) < 0) return false;
		if (shown.count > 0 || !want[0]) break;
		sd_parent(want, want, sizeof want);
	}
	for (i = 0; v->tex && i < v->list.count; i++)
		if (v->tex[i]) SDL_DestroyTexture(v->tex[i]);
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	v->tex = NULL; v->tw = NULL; v->th = NULL; v->cb = NULL;
	lib_free(&v->list);
	v->list = shown;
	v->nfold = nf;
	snprintf(v->dir, sizeof v->dir, "%s", want);
	if (v->list.count > 0) {
		v->tex = calloc((size_t)v->list.count, sizeof *v->tex);
		v->tw = calloc((size_t)v->list.count, sizeof *v->tw);
		v->th = calloc((size_t)v->list.count, sizeof *v->th);
		v->cb = calloc((size_t)v->list.count, sizeof *v->cb);
		if (!v->tex || !v->tw || !v->th || !v->cb) {
			free(v->tex); free(v->tw); free(v->th); free(v->cb);
			v->tex = NULL; v->tw = NULL; v->th = NULL; v->cb = NULL;
			lib_free(&v->list);
			v->nfold = 0;
			return false;
		}
	}
	if (v->cursor >= v->list.count) v->cursor = v->list.count > 0 ? v->list.count - 1 : 0;
	return true;
}

/* ---- the groups: Favorites and Recents ----------------------------------
 *
 * Shelves of games from every other shelf, at the front of the home:
 * Favorites first, then Recents. Each holds copies of its games and an owner
 * map, the index of each game's own system, which moves when a shelf is put
 * in or taken out in front of it: shelf_insert and shelf_remove move every
 * group's owners with the shelves. */

/* The group with `tag`, by its tag, or -1 */
static int group_at(const app *a, const char *tag)
{
	for (int i = 0; i < a->sys.count; i++)
		if (a->view[i].owner && !strcmp(a->sys.systems[i].tag, tag)) return i;
	return -1;
}

/* A shelf put in at `at`, empty: those from there on up one, the systems off
 * the home after them too (sys_kept), and every group's owners that named
 * them with them */
static void shelf_insert(app *a, int at)
{
	int i, k;

	for (i = sys_kept(a); i > at; i--) {
		a->sys.systems[i] = a->sys.systems[i - 1];
		a->view[i] = a->view[i - 1];
	}
	a->sys.count++;
	memset(&a->sys.systems[at], 0, sizeof a->sys.systems[0]);
	memset(&a->view[at], 0, sizeof a->view[0]);
	for (i = 0; i < a->sys.count; i++)
		for (k = 0; i != at && a->view[i].owner && k < a->view[i].list.count; k++)
			if (a->view[i].owner[k] >= at) a->view[i].owner[k]++;
}

/* The shelf at `at` taken out, its memory already let go: the rest down one,
 * the systems off the home with them, every group's owners with them */
static void shelf_remove(app *a, int at)
{
	int i, k, end = sys_kept(a);

	for (i = at; i + 1 < end; i++) {
		a->sys.systems[i] = a->sys.systems[i + 1];
		a->view[i] = a->view[i + 1];
	}
	a->sys.count--;
	memset(&a->sys.systems[end - 1], 0, sizeof a->sys.systems[0]);
	memset(&a->view[end - 1], 0, sizeof a->view[0]);
	for (i = 0; i < a->sys.count; i++)
		for (k = 0; a->view[i].owner && k < a->view[i].list.count; k++)
			if (a->view[i].owner[k] > at) a->view[i].owner[k]--;
}

/* A group's shelf filled in at `at` (shelf_insert made room): its name, tag,
 * card and lime, its games and their owners, and the arrays every shelf
 * has. False with no memory, the shelf taken out again and nothing kept. */
static bool group_fill(app *a, int at, const char *name, const char *tag, const char *card,
                       game_entry *items, int *owner, int n)
{
	sysview *v = &a->view[at];

	snprintf(a->sys.systems[at].name, CFG_STR, "%s", name);
	snprintf(a->sys.systems[at].tag, sizeof a->sys.systems[at].tag, "%s", tag);
	snprintf(a->sys.systems[at].card, CFG_STR, "%s", card);
	/* ZyperOS's, not a console's: lime, as MP4 is (see ZYPEROS_ACCENT) */
	a->sys.systems[at].accent = ZYPEROS_ACCENT;
	v->list.items = items;
	v->list.count = n;
	v->list.scanned = true;
	v->owner = owner;
	/* Its View, which it keeps as a console's shelf does (MENU > View) */
	v->listed = view_listed(tag);
	v->grid = !v->listed && view_grid(tag);
	v->video = !v->listed && !v->grid && view_video(tag);
	v->tex = calloc((size_t)n, sizeof *v->tex);
	v->tw  = calloc((size_t)n, sizeof *v->tw);
	v->th  = calloc((size_t)n, sizeof *v->th);
	/* cb with the rest. The scan allocates these four together and this path
	 * allocated three, so Favorites had a NULL where every other shelf had an
	 * array - and game_get_tex writes to it on the first card it draws. */
	v->cb  = calloc((size_t)n, sizeof *v->cb);
	if (v->tex && v->tw && v->th && v->cb) return true;
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	v->owner = NULL;
	v->list.count = 0;
	shelf_remove(a, at);
	free(items); free(owner);
	return false;
}

/* A group's shelf taken off: its game list and owner map are this file's
 * own allocations rather than lib_scan's, and the game_entry values in it are
 * copies - the originals belong to the shelves they came from and must not
 * be touched. */
static void group_drop(app *a, const char *tag)
{
	int at = group_at(a, tag), i;
	sysview *v;

	if (at < 0) return;
	v = &a->view[at];
	for (i = 0; i < v->list.count; i++)
		if (v->tex && v->tex[i]) SDL_DestroyTexture(v->tex[i]);
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	free(v->list.items);
	free(v->ref);                       /* places, no copies (gather_places) */
	free(v->owner);
	v->ref = NULL;
	v->owner = NULL;
	v->list.count = 0;
	shelf_remove(a, at);
}

/* Where a group's cursor and order were, by game rather than index, to be put
 * back once it is built again (group_note, group_put_back) */
typedef struct {
	bool had;
	int  sort, cursor;
	char tag[16], file[LIB_PATH];
} group_keep;

static void group_note(const app *a, const char *gtag, group_keep *k)
{
	int at = group_at(a, gtag);
	const sysview *v;

	memset(k, 0, sizeof *k);
	if (at < 0) return;
	v = &a->view[at];
	k->had = true;
	k->sort = v->sort;
	k->cursor = v->cursor;
	if (v->cursor >= 0 && v->cursor < v->list.count) {
		snprintf(k->tag, sizeof k->tag, "%s", a->sys.systems[v->owner[v->cursor]].tag);
		snprintf(k->file, sizeof k->file, "%s", sv_game(v, v->cursor)->file);
	}
}

/* Its order put back and the shelf sorted in it, and its cursor on the game
 * it was on, or where it was when that game is gone */
static void group_put_back(app *a, const char *gtag, const group_keep *k)
{
	int at = group_at(a, gtag), c = -1;
	sysview *v;

	if (at < 0) return;
	v = &a->view[at];
	if (k->had) v->sort = k->sort;
	sort_shelf(a, at);
	for (int i = 0; k->file[0] && i < v->list.count; i++)
		if (!strcmp(sv_game(v, i)->file, k->file) &&
		    !strcmp(a->sys.systems[v->owner[i]].tag, k->tag))
			c = i;
	if (c < 0 && k->had) c = k->cursor < v->list.count ? k->cursor : v->list.count - 1;
	v->cursor = c > 0 ? c : 0;
	cf_reset(&v->cf, v->cursor);
}

/* Build the Favorites shelf: one shelf whose games come from every other.
 *
 * Resolved against the systems that actually scanned, on the home or turned
 * off it (app.parked), so a favorite whose ROM is off the card simply does not
 * appear - which is the same rule as hiding an empty system, and better than a
 * card that opens onto a game that is not there. Sorted by name like every
 * other shelf rather than by the order someone pressed Y, so it reads as a
 * shelf and not as a history.
 *
 * Inserted at the front, which shifts every system index up by one, so the
 * owners recorded during resolution are corrected afterwards. Runs before
 * prime_home, so there are no textures to move with them.
 *
 * It is NOT a system: no core, no folder, no extensions. Nothing may read
 * those from a->sys.systems[] for a game on this shelf - shelf_owner() is how
 * every one of them is found instead. */
static void build_favorites_shelf(app *a)
{
	game_entry *items;
	int *owner;
	int n = 0, i, k, si, real;

	if (fav_count() <= 0 || sys_kept(a) <= 0 || !homesys_shown(HOMESYS_FAV)) return;
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) {
		fprintf(stderr, "scan: no room for a Favorites shelf\n");
		return;
	}

	items = calloc(FAV_MAX, sizeof *items);
	owner = calloc(FAV_MAX, sizeof *owner);
	if (!items || !owner) { free(items); free(owner); return; }

	real = sys_kept(a);                 /* the systems off the home too */
	for (i = 0; i < fav_count(); i++) {
		const char *tag, *file;
		bool found = false;
		if (!fav_at(i, &tag, &file)) continue;
		for (si = 0; si < real; si++) {
			if (strcmp(a->sys.systems[si].tag, tag)) continue;
			const game_list *gl = sys_games(&a->view[si]);

			for (k = 0; k < gl->count; k++) {
				if (strcmp(gl->items[k].file, file)) continue;
				items[n] = gl->items[k];
				owner[n] = si;
				n++;
				found = true;
				break;
			}
			break;
		}
		/* Said out loud. A favorite that does not resolve is either a ROM
		 * that has left the card or a key that never matched, and silently
		 * showing one fewer game than the file lists is the kind of thing
		 * that gets noticed months later. */
		if (!found) fprintf(stderr, "fav: unresolved %s\t%s\n", tag, file);
		if (n >= FAV_MAX) break;
	}
	if (n == 0) { free(items); free(owner); return; }

	/* Insertion sort on the shown title, carrying the owner with it. n is at
	 * most FAV_MAX and realistically a dozen. */
	for (i = 1; i < n; i++) {
		game_entry t = items[i];
		int to = owner[i], j = i - 1;
		while (j >= 0 && lib_name_cmp(&items[j], &t) > 0) {
			items[j + 1] = items[j];
			owner[j + 1] = owner[j];
			j--;
		}
		items[j + 1] = t;
		owner[j + 1] = to;
	}

	/* First on the home: every shelf moves up one, Recents with its owners */
	shelf_insert(a, 0);
	for (i = 0; i < n; i++) owner[i]++;
	if (!group_fill(a, 0, T(S_LIBRARY_FAVORITES), HOMESYS_FAV, "FAVORITES.png", items, owner, n))
		return;
	fprintf(stderr, "scan: %-16s %d game%s\n", "Favorites", n, n == 1 ? "" : "s");
}

/* Take the Favorites shelf back off (group_drop) */
static void drop_favorites_shelf(app *a)
{
	group_drop(a, HOMESYS_FAV);
}

/* A game played, on its system's shelf: its entry and whose it is, and 1;
 * 0 when it is off the card */
static int recents_take(app *a, const stats_recent_row *row, int real, game_entry *item, int *owner)
{
	for (int si = 0; si < real; si++) {
		const game_list *gl;

		if (a->view[si].owner || strcmp(a->sys.systems[si].tag, row->tag)) continue;
		gl = sys_games(&a->view[si]);
		for (int k = 0; k < gl->count; k++)
			if (!strcmp(gl->items[k].file, row->file)) {
				*item = gl->items[k];
				item->last_played = row->last;
				*owner = si;
				return 1;
			}
		break;
	}
	return 0;
}

/* Build the Recents shelf: the HOMESYS_RECENTS games played last, newest
 * first, from every system with games, on the home or turned off it (MENU >
 * Display > Home Systems; my picks, 2026-11-15 and 2026-11-19). After
 * Favorites, first when there is none. From the sessions the play time keeps
 * (stats_recent), resolved against the systems' listings as favorites are: a
 * game off the card is not on it, and the next one is. No game played yet,
 * no shelf: a card should lead somewhere, as an empty Favorites does not
 * show.
 *
 * Its order is Last Played as it ships (src/sort.h), which keeps it newest
 * first as games are played; MENU > Sort By sorts it otherwise, as it does
 * Favorites, and is kept by its tag. Built again when a game ends
 * (refresh_recents_shelf), so the game just played is first. */
static void build_recents_shelf(app *a)
{
	enum { LOOK = HOMESYS_RECENTS * 6 };      /* rows to resolve the ten from */
	stats_recent_row *rows;
	game_entry *items;
	int *owner;
	int n = 0, i, nr, ask, real, at;

	if (sys_kept(a) <= 0 || !homesys_shown(HOMESYS_RECENT)) return;
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) {
		fprintf(stderr, "scan: no room for a Recents shelf\n");
		return;
	}
	rows = calloc(LOOK, sizeof *rows);
	items = calloc(HOMESYS_RECENTS, sizeof *items);
	owner = calloc(HOMESYS_RECENTS, sizeof *owner);
	if (!rows || !items || !owner) { free(rows); free(items); free(owner); return; }

	real = sys_kept(a);                 /* the systems off the home too */
	/* Twice as many as it shows first, and the rest only when too many of
	 * those are off the card: finding more games played reads further back */
	for (i = 0, ask = HOMESYS_RECENTS * 2; ; ask = LOOK) {
		nr = stats_recent(rows, ask);
		for (; i < nr && n < HOMESYS_RECENTS; i++)
			n += recents_take(a, &rows[i], real, &items[n], &owner[n]);
		if (n == HOMESYS_RECENTS || nr < ask || ask == LOOK) break;
	}
	free(rows);
	if (n == 0) { free(items); free(owner); return; }

	at = group_at(a, HOMESYS_FAV) + 1;           /* after Favorites, or first */
	shelf_insert(a, at);
	for (i = 0; i < n; i++)
		if (owner[i] >= at) owner[i]++;
	if (!group_fill(a, at, T(S_LIBRARY_RECENTS), HOMESYS_RECENT, "RECENTS.png", items, owner, n))
		return;
	a->view[at].sort = sort_index("recent");
	fprintf(stderr, "scan: %-16s %d game%s\n", "Recents", n, n == 1 ? "" : "s");
}

static void drop_recents_shelf(app *a)
{
	group_drop(a, HOMESYS_RECENT);
}

/* ---- Collections (src/collect.h, DESIGN.md 11.56) -----------------------
 *
 * A group like Favorites and Recents, after them, once a collection has a
 * game on the shelves. Its shelf is one folder deep. At its top, a folder
 * card for each collection with a game on the shelves, A to Z: the first
 * v->nfold entries, each one's `file`, `name` and `title` the collection's
 * name and `folder` how many of its games are here, owned by the group
 * itself, so its card wears the group's lime (and Folder Color) as a
 * system's folder wears its system's. In one (v->dir its name), its games,
 * each owned by its own system as on Favorites, in the shelf's Sort By; a
 * game's `added` is its line, for Added. A game off the card is not in it,
 * and its line stays in the list. A game of a system turned off the home
 * stays, as it does on Favorites and Recents (app.parked). */

/* The game a collection's line names, on a system's shelf, on the home or
 * turned off it (sys_kept): its shelf and its place in every game of it
 * (sys_games). Never a group's, never MP4's. */
static bool coll_resolve(const app *a, const char *folder, const char *file, int *si, int *k)
{
	for (int i = 0; i < sys_kept(a); i++) {
		const system_cfg *sc = &a->sys.systems[i];
		const char *f = NULL, *root;
		const game_list *gl;

		/* Any of the system's folders, on either card (src/card2lib.h): a
		 * line names the game in the one it was in when it was put on the
		 * list, and its launch path is one game's in them all */
		if (a->view[i].owner || is_mp4(sc)) continue;
		for (int n = 0; (f = card2_system_folder(sc, P_ROMS, n, &root)) && strcasecmp(f, folder); n++) ;
		if (!f) continue;
		gl = sys_games_c(&a->view[i]);
		for (int g = 0; g < gl->count; g++)
			if (!gl->items[g].folder && !strcmp(gl->items[g].file, file)) {
				*si = i;
				*k = g;
				return true;
			}
	}
	return false;
}

/* What each collection's filter finds (coll_filter): bit c of a game's word,
 * by its shelf's first place and its own in it. Every game's name folded one
 * time for all of them: a card can have thirty thousand. NULL with no filter
 * on the card, or no memory. */
typedef struct {
	uint64_t *in;
	int at[CFG_MAX_SYSTEMS];
} coll_found;
_Static_assert(COLL_MAX <= 64, "a bit a collection");

/* No app, and no entry that is no game (Splore, PortMaster itself), as on
 * All Games */
static bool allgames_takes(const app *a, int si, const game_entry *g);

static coll_found coll_find_all(const app *a)
{
	coll_found f = { 0 };
	int total = 0, nf = 0, with[COLL_MAX];

	for (int c = 0; c < coll_count(); c++)
		if (coll_filter_words(coll_filter(c))) with[nf++] = c;
	for (int si = 0; si < sys_kept(a); si++) {
		f.at[si] = total;
		if (!a->view[si].owner && !is_mp4(&a->sys.systems[si])) total += sys_games_c(&a->view[si])->count;
	}
	if (!nf || !total || !(f.in = calloc((size_t)total, sizeof *f.in))) return f;
	for (int si = 0; si < sys_kept(a); si++) {
		const system_cfg *sc = &a->sys.systems[si];
		const game_list *gl;

		if (a->view[si].owner || is_mp4(sc)) continue;
		gl = sys_games_c(&a->view[si]);
		for (int k = 0; k < gl->count; k++) {
			const game_entry *g = &gl->items[k];
			char title[sizeof g->title * 2], name[sizeof g->name * 2];

			if (!allgames_takes(a, si, g)) continue;
			sr_fold(g->title, title, sizeof title);
			sr_fold(g->name, name, sizeof name);
			for (int w = 0; w < nf; w++)
				if (coll_matches(with[w], title, name) &&
				    !coll_without(with[w], game_system_folder(sc, g), g->file))
					f.in[f.at[si] + k] |= (uint64_t)1 << with[w];
		}
	}
	return f;
}

/* A shelf went in at `at` after `f` was made, and stayed: called once it is
 * filled, as one that is not is taken out again (group_fill) */
static void coll_found_shift(coll_found *f, int at)
{
	memmove(&f->at[at + 1], &f->at[at], (size_t)(CFG_MAX_SYSTEMS - 1 - at) * sizeof f->at[0]);
}

static bool coll_found_in(const coll_found *f, int c, int si, int k)
{
	return f->in && (f->in[f->at[si] + k] >> c & 1);
}

/* Collection c's games on the shelves, into new lists: its list's own in
 * their order, then what its filter finds, by the home's order of the
 * systems; each once. Places, as All Games' are: a pointer to each game
 * where its own system keeps it, never a copy, since a filter can find every
 * game of a full card. How many, and 0 with nothing made. */
static int coll_gather(app *a, int c, const coll_found *f, game_entry ***ref_out, int **owner_out)
{
	char folder[COLL_LINE], file[COLL_LINE];
	game_entry **ref;
	int *owner, want = 0, n = 0, listed, si, k, j;

	*ref_out = NULL;
	*owner_out = NULL;
	for (si = 0; f->in && si < sys_kept(a); si++)
		if (!a->view[si].owner && !is_mp4(&a->sys.systems[si]))
			for (k = 0; k < sys_games_c(&a->view[si])->count; k++) want += coll_found_in(f, c, si, k);
	want += coll_games(c);
	if (!want) return 0;
	ref = malloc((size_t)want * sizeof *ref);
	owner = malloc((size_t)want * sizeof *owner);
	if (!ref || !owner) { free(ref); free(owner); return 0; }
	for (int l = 0; l < coll_lines(c); l++) {
		game_entry *g;

		if (!coll_game(c, l, folder, sizeof folder, file, sizeof file) ||
		    !coll_resolve(a, folder, file, &si, &k))
			continue;
		g = &sys_games(&a->view[si])->items[k];
		for (j = 0; j < n && ref[j] != g; j++) ;
		if (j < n) continue;                       /* a list naming it twice */
		ref[n] = g;
		owner[n++] = si;
	}
	listed = n;
	for (si = 0; f->in && si < sys_kept(a); si++) {
		game_list *gl = sys_games(&a->view[si]);

		if (a->view[si].owner || is_mp4(&a->sys.systems[si])) continue;
		for (k = 0; k < gl->count; k++) {
			if (!coll_found_in(f, c, si, k)) continue;
			for (j = 0; j < listed && ref[j] != &gl->items[k]; j++) ;
			if (j < listed) continue;
			ref[n] = &gl->items[k];
			owner[n++] = si;
		}
	}
	if (!n) { free(ref); free(owner); return 0; }
	*ref_out = ref;
	*owner_out = owner;
	return n;
}

int shelf_filter_count(const app *a, const char *filter)
{
	int n = 0;

	if (!coll_filter_words(filter)) return 0;
	coll_draft(filter);
	for (int si = 0; si < sys_kept(a); si++) {
		const game_list *gl;

		if (a->view[si].owner || is_mp4(&a->sys.systems[si])) continue;
		gl = sys_games_c(&a->view[si]);
		for (int k = 0; k < gl->count; k++) {
			char title[LIB_NAME * 2], name[LIB_NAME * 2];

			if (!allgames_takes(a, si, &gl->items[k])) continue;
			sr_fold(gl->items[k].title, title, sizeof title);
			sr_fold(gl->items[k].name, name, sizeof name);
			n += coll_matches(COLL_DRAFT, title, name);
		}
	}
	return n;
}

int shelf_coll_at(const app *a)
{
	return group_at(a, HOMESYS_COLL);
}

int sys_at_tag(const app *a, const char *tag)
{
	for (int i = 0; i < sys_kept(a); i++)
		if (!a->view[i].owner && !strcmp(a->sys.systems[i].tag, tag)) return i;
	return -1;
}

int shelf_recents_at(const app *a)
{
	return group_at(a, HOMESYS_RECENT);
}

/* How many games the collections hold on the shelves, each once however
 * many lists name it: the home's count under Collections */
static int g_coll_games;

int shelf_coll_games(void)
{
	return g_coll_games;
}

static int coll_count_games(const app *a, const coll_found *f)
{
	char folder[COLL_LINE], file[COLL_LINE];
	int at[CFG_MAX_SYSTEMS + 1], total = 0, n = 0, si, k;
	unsigned char *seen;

	for (si = 0; si < sys_kept(a) && si < CFG_MAX_SYSTEMS; si++) {   /* off the home too */
		at[si] = total;
		total += sys_games_c(&a->view[si])->count;
	}
	if (!(seen = calloc((size_t)(total ? total : 1), 1))) return 0;
	for (int c = 0; c < coll_count(); c++) {
		if (coll_home(c, NULL, 0)) continue;      /* counted on its own place */
		for (int l = 0; l < coll_lines(c); l++)
			if (coll_game(c, l, folder, sizeof folder, file, sizeof file) &&
			    coll_resolve(a, folder, file, &si, &k)) seen[at[si] + k] = 1;
		for (si = 0; f->in && si < sys_kept(a); si++)
			if (!a->view[si].owner && !is_mp4(&a->sys.systems[si]))
				for (k = 0; k < sys_games_c(&a->view[si])->count; k++)
					if (coll_found_in(f, c, si, k)) seen[at[si] + k] = 1;
	}
	for (k = 0; k < total; k++) n += seen[k];
	free(seen);
	return n;
}

/* The top's entries, a folder card a collection with a game here, into a
 * new list; how many, or -1 with no memory */
static int coll_top(app *a, int self, const coll_found *f, game_entry **items_out, int **owner_out)
{
	game_entry *items = calloc(COLL_MAX, sizeof *items);
	int *owner = calloc(COLL_MAX, sizeof *owner), n = 0;

	if (!items || !owner) { free(items); free(owner); return -1; }
	for (int c = 0; c < coll_count(); c++) {
		game_entry **in;
		int *whose, games = coll_home(c, NULL, 0) ? 0 : coll_gather(a, c, f, &in, &whose);

		if (!games) continue;
		free(in);
		free(whose);
		snprintf(items[n].name, sizeof items[n].name, "%s", coll_name(c));
		snprintf(items[n].title, sizeof items[n].title, "%s", coll_name(c));
		snprintf(items[n].file, sizeof items[n].file, "%s", coll_name(c));
		items[n].folder = games;
		items[n].added = LIB_ADDED_UNKNOWN;
		owner[n++] = self;
	}
	*items_out = items;
	*owner_out = owner;
	return n;
}

/* Build the Collections shelf, at its top: after Favorites and Recents,
 * first when there are neither; none with no collection that has a game on
 * the shelves, as an empty Favorites shows none */
static void build_coll_folders(app *a, coll_found *f)
{
	game_entry *items;
	int *owner, n, at, fav, rec;

	if (coll_count() <= 0 || sys_kept(a) <= 0 || !homesys_shown(HOMESYS_COLL)) return;
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) {
		fprintf(stderr, "scan: no room for a Collections shelf\n");
		return;
	}
	fav = group_at(a, HOMESYS_FAV);
	rec = group_at(a, HOMESYS_RECENT);
	at = (fav > rec ? fav : rec) + 1;
	if ((n = coll_top(a, at, f, &items, &owner)) <= 0) {
		if (n == 0) { free(items); free(owner); }
		fprintf(stderr, "scan: %-16s none with a game on the shelves (%d list%s)\n", "Collections",
		        coll_count(), coll_count() == 1 ? "" : "s");
		return;
	}
	g_coll_games = coll_count_games(a, f);
	shelf_insert(a, at);
	if (!group_fill(a, at, T(S_LIBRARY_COLLECTIONS), HOMESYS_COLL, "COLLECTIONS.png", items, owner, n))
		return;
	coll_found_shift(f, at);
	a->view[at].nfold = n;
	a->view[at].sort = SORT_LIST;
	fprintf(stderr, "scan: %-16s %d collection%s, %d game%s\n", "Collections", n, n == 1 ? "" : "s",
	        g_coll_games, g_coll_games == 1 ? "" : "s");
}

/* The place on the home of each collection that has its own (coll_home), in
 * A to Z after Favorites, Recents and Collections, before All Games and the
 * first system: a flat shelf of its games, as Favorites is, with its own name
 * and picture (home_custom_art). In its list's order as it ships, which Sort By
 * changes. Its games are places (sysview.ref), as All Games' are, and follow
 * their systems' games with them (allgames_follow). */
bool shelf_is_pin(const app *a, int s)
{
	return s >= 0 && s < a->sys.count && a->view[s].owner && a->sys.systems[s].tag[0] == COLL_PIN_TAG;
}

int shelf_pin_coll(const app *a, int s)
{
	char tag[8];

	for (int c = 0; shelf_is_pin(a, s) && c < coll_count(); c++) {
		coll_home_tag(c, tag, sizeof tag);
		if (!strcmp(tag, a->sys.systems[s].tag)) return c;
	}
	return -1;
}

bool shelf_pin_land(app *a, const char *tag)
{
	int at = group_at(a, tag);

	if (at < 0) return false;
	a->sys_cursor = at;
	a->tint = a->sys.systems[at].accent;
	home_reset(&a->home, at, a->sys.count, plat_now_ms());
	return true;
}

static void build_pins(app *a, coll_found *f)
{
	static const char *const before[] = { HOMESYS_FAV, HOMESYS_RECENT, HOMESYS_COLL };
	int at = 0, pins = 0;

	home_custom_clear();
	for (unsigned g = 0; g < sizeof before / sizeof *before; g++) {
		int i = group_at(a, before[g]);

		if (i >= at) at = i + 1;
	}
	for (int c = 0; c < coll_count() && pins < COLL_PINS; c++) {
		char name[CFG_STR], tag[sizeof a->sys.systems[0].tag], pic[800];
		game_entry **ref;
		int *owner, n;

		if (!coll_home(c, name, sizeof name)) continue;
		coll_home_tag(c, tag, sizeof tag);
		if (sys_kept(a) >= CFG_MAX_SYSTEMS || group_at(a, tag) >= 0) {
			fprintf(stderr, "scan: no room on the home for %s\n", name);
			continue;
		}
		if (!(n = coll_gather(a, c, f, &ref, &owner))) continue;
		shelf_insert(a, at);
		for (int i = 0; i < n; i++)
			if (owner[i] >= at) owner[i]++;
		if (!group_fill(a, at, name, tag, "COLLECTIONS.png", NULL, owner, n)) {
			free(ref);
			continue;
		}
		coll_found_shift(f, at);
		a->view[at].ref = ref;
		a->view[at].as_listed = true;
		a->view[at].sort = SORT_LIST;
		if (coll_picture(c, pic, sizeof pic) && access(pic, R_OK) == 0) home_custom_art(tag, pic);
		fprintf(stderr, "scan: %-16s %d game%s, a place of its own, %zu bytes in places\n", name, n,
		        n == 1 ? "" : "s", (size_t)n * (sizeof *ref + sizeof *owner));
		at++;
		pins++;
	}
}

/* Where each place's cursor was, by its game, read before a system's games
 * move (allgames_mark): its pointers name other games once they have */
static struct {
	bool set;
	int n;
	char tag[COLL_PINS][8];
	group_keep at[COLL_PINS];
} g_pins_was;

static void pins_mark(const app *a)
{
	/* The first mark stands until the follow, as All Games' does */
	if (g_pins_was.set) return;
	g_pins_was.n = 0;
	for (int i = 0; i < a->sys.count && g_pins_was.n < COLL_PINS; i++) {
		int k = g_pins_was.n;

		if (!shelf_is_pin(a, i)) continue;
		snprintf(g_pins_was.tag[k], sizeof g_pins_was.tag[0], "%s", a->sys.systems[i].tag);
		group_note(a, g_pins_was.tag[k], &g_pins_was.at[k]);
		g_pins_was.n++;
	}
	g_pins_was.set = g_pins_was.n > 0;
}

static void drop_pins(app *a)
{
	for (int i = a->sys.count - 1; i >= 0; i--)
		if (shelf_is_pin(a, i)) {
			char tag[sizeof a->sys.systems[0].tag];

			snprintf(tag, sizeof tag, "%s", a->sys.systems[i].tag);
			group_drop(a, tag);
		}
	g_pins_was.set = false;
}

/* The shelf at `at`, a place, taken off when its last game left it: the
 * player on it is on the home, and one after it is where they were */
static void pin_gone(app *a, int at)
{
	char tag[sizeof a->sys.systems[0].tag];

	snprintf(tag, sizeof tag, "%s", a->sys.systems[at].tag);
	group_drop(a, tag);
	if (a->sys_cursor == at) a->screen = SCREEN_SYSTEMS;
	if (a->sys_cursor > at || a->sys_cursor >= a->sys.count) a->sys_cursor--;
	if (a->sys_cursor < 0) a->sys_cursor = 0;
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

static bool places_put(sysview *v, game_entry **ref, int *owner, int n);

/* Every place's games taken again from its systems, in the order it had and
 * its cursor on its game: allgames_follow's part for them */
static void pins_follow(app *a)
{
	coll_found f;
	int n, c;

	pins_mark(a);
	if (!g_pins_was.set) return;
	g_pins_was.set = false;
	texload_bump();
	f = coll_find_all(a);
	for (int k = 0; k < g_pins_was.n; k++) {
		int at = group_at(a, g_pins_was.tag[k]);
		game_entry **ref;
		int *owner;

		if (at < 0) continue;
		c = shelf_pin_coll(a, at);
		if (c < 0 || !(n = coll_gather(a, c, &f, &ref, &owner)) ||
		    !places_put(&a->view[at], ref, owner, n)) {
			pin_gone(a, at);
			/* f's places are by shelf, and one went */
			memmove(&f.at[at], &f.at[at + 1], (size_t)(CFG_MAX_SYSTEMS - 1 - at) * sizeof f.at[0]);
			continue;
		}
		a->view[at].as_listed = true;
		group_put_back(a, g_pins_was.tag[k], &g_pins_was.at[k]);
		games_reset(&a->view[at].row, a->view[at].cursor, n, plat_now_ms());
		a->view[at].lm.set = false;
		a->view[at].gm.set = false;
	}
	free(f.in);
}

void shelf_pin_as_listed(app *a, int s)
{
	sysview *v = &a->view[s];
	coll_found f;
	game_entry **ref;
	int *owner, n;

	if (!shelf_is_pin(a, s) || v->as_listed) return;
	f = coll_find_all(a);
	n = coll_gather(a, shelf_pin_coll(a, s), &f, &ref, &owner);
	free(f.in);
	/* No memory: the order it has stays */
	if (n != v->list.count) { free(ref); free(owner); return; }
	free(v->ref);
	free(v->owner);
	v->ref = ref;
	v->owner = owner;
	v->as_listed = true;
}

static void build_collections_shelf(app *a)
{
	coll_found f = coll_find_all(a);

	build_coll_folders(a, &f);
	build_pins(a, &f);
	free(f.in);
}

static void drop_collections_shelf(app *a)
{
	int at;

	drop_pins(a);
	at = group_at(a, HOMESYS_COLL);
	if (at >= 0) {
		a->view[at].nfold = 0;
		a->view[at].dir[0] = '\0';
	}
	group_drop(a, HOMESYS_COLL);
}

bool shelf_coll_show(app *a, int s, const char *dir)
{
	sysview *v = &a->view[s];
	game_entry *items = NULL;
	int *owner = NULL, n = -1, c = dir && dir[0] ? coll_find(dir) : -1, i;
	bool inside;

	if (s != group_at(a, HOMESYS_COLL)) return false;
	if (c >= 0) {
		coll_found f = coll_find_all(a);

		game_entry **ref;

		n = coll_gather(a, c, &f, &ref, &owner);
		free(f.in);
		/* Copies, as this shelf's folders are: the one collection open */
		if (n > 0 && !(items = malloc((size_t)n * sizeof *items))) {
			free(ref); free(owner);
			return false;
		}
		for (i = 0; i < n; i++) {
			items[i] = *ref[i];
			items[i].added = i;
		}
		free(ref);
	}
	/* Its top: asked for, or the collection went (deleted, emptied) */
	inside = n > 0;
	if (!inside) {
		coll_found f = coll_find_all(a);

		n = coll_top(a, s, &f, &items, &owner);
		free(f.in);
		if (n < 0) return false;
	}
	for (i = 0; v->tex && i < v->list.count; i++)
		if (v->tex[i]) SDL_DestroyTexture(v->tex[i]);
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	free(v->list.items); free(v->owner);
	v->tex = calloc((size_t)(n ? n : 1), sizeof *v->tex);
	v->tw = calloc((size_t)(n ? n : 1), sizeof *v->tw);
	v->th = calloc((size_t)(n ? n : 1), sizeof *v->th);
	v->cb = calloc((size_t)(n ? n : 1), sizeof *v->cb);
	v->list.items = items;
	v->list.count = n;
	v->owner = owner;
	if (!v->tex || !v->tw || !v->th || !v->cb) {
		free(v->tex); free(v->tw); free(v->th); free(v->cb);
		v->tex = NULL; v->tw = NULL; v->th = NULL; v->cb = NULL;
		v->list.count = 0;
		return false;
	}
	if (inside) {
		snprintf(v->dir, sizeof v->dir, "%s", coll_name(c));
		v->nfold = 0;
	} else {
		v->dir[0] = '\0';
		v->nfold = n;
	}
	if (v->cursor >= v->list.count) v->cursor = v->list.count > 0 ? v->list.count - 1 : 0;
	return true;
}

/* Where the Collections shelf was, to be put back once it is built again:
 * its order, the collection it was in, and the entry it was on by name
 * (and system), or its place */
typedef struct {
	bool had;
	int sort, cursor;
	char dir[COLL_NAME], tag[16], file[LIB_PATH];
	/* and each place's of its own (build_pins) */
	int npin;
	char pin[COLL_PINS][8];
	group_keep pins[COLL_PINS];
} coll_keep;

static void coll_note(const app *a, coll_keep *k)
{
	int at = group_at(a, HOMESYS_COLL);
	const sysview *v;

	memset(k, 0, sizeof *k);
	pins_mark(a);
	for (int i = 0; g_pins_was.set && i < g_pins_was.n; i++, k->npin++) {
		memcpy(k->pin[i], g_pins_was.tag[i], sizeof k->pin[i]);
		k->pins[i] = g_pins_was.at[i];
	}
	if (at < 0) return;
	v = &a->view[at];
	k->had = true;
	k->sort = v->sort;
	k->cursor = v->cursor;
	snprintf(k->dir, sizeof k->dir, "%s", v->dir);
	if (v->cursor >= 0 && v->cursor < v->list.count) {
		snprintf(k->tag, sizeof k->tag, "%s", a->sys.systems[v->owner[v->cursor]].tag);
		snprintf(k->file, sizeof k->file, "%s", sv_game(v, v->cursor)->file);
	}
}

static void coll_put_back(app *a, const coll_keep *k)
{
	int at = group_at(a, HOMESYS_COLL), c = -1;
	sysview *v;

	for (int i = 0; i < k->npin; i++) group_put_back(a, k->pin[i], &k->pins[i]);
	if (at < 0) return;
	v = &a->view[at];
	if (k->had) v->sort = k->sort;
	if (k->dir[0]) shelf_coll_show(a, at, k->dir);
	sort_shelf(a, at);
	for (int i = 0; k->file[0] && i < v->list.count; i++)
		if (!strcmp(sv_game(v, i)->file, k->file) &&
		    (sv_game(v, i)->folder || !strcmp(a->sys.systems[v->owner[i]].tag, k->tag)))
			c = i;
	if (c < 0 && k->had) c = k->cursor < v->list.count ? k->cursor : v->list.count - 1;
	v->cursor = c > 0 ? c : 0;
	cf_reset(&v->cf, v->cursor);
}

void refresh_collections_shelf(app *a)
{
	char tag[sizeof a->sys.systems[0].tag];
	coll_keep k;
	int i;

	if (a->sys.count <= 0) return;
	texload_bump();
	snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	coll_note(a, &k);
	drop_collections_shelf(a);
	build_collections_shelf(a);
	coll_put_back(a, &k);
	for (i = 0; i < a->sys.count; i++)
		if (!strcmp(a->sys.systems[i].tag, tag)) break;
	if (i < a->sys.count) {
		a->sys_cursor = i;
	} else {
		/* Stood on Collections, and it went: its last game left it */
		a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* ---- Album's group (src/album.h, DESIGN.md 11.68) --------------------------
 *
 * A group like Collections, after it (first when there are none of the
 * three), once the card has a picture Album lists, or one in its Recently
 * Deleted, which is reached through it: the Screenshot hotkey's
 * (Screenshots/<System>/, src/shotname.h), OpenBOR's own, and the player's
 * in Pictures/. It is a card on the home and no shelf: A on it opens
 * Album's page (src/album_screen.h), which reads the card itself. So the
 * group holds one entry, for the home to have a shelf to stand on, and its
 * count is the pictures' (shelf_album_count), said under its name.
 *
 * No start and no game's end waits for that count (src/album_read.h): the
 * number is the last start's, with what was taken since added to it, and the
 * card is counted again later, beside the home (shelf_album_pass). That count
 * never moves the home under the player: a group it finds empty stays until
 * the next start, and one it finds a picture for comes once another screen is
 * up. When the page closes it says what it knows (shelf_album_counted). The systems turned
 * off the home too (app.parked), as Favorites. */

/* Whether Album had anything to show at the last scan, on the home or not: Home
 * Systems' row for it (src/homesys_screen.c); and how many */
static bool g_shots_have;
static int g_album_n, g_album_del;

bool shelf_shots_have(void)
{
	return g_shots_have;
}

int shelf_album_count(void)
{
	return g_album_n;
}

/* What Album's page says the card has, for the next build alone; -1 none */
static int g_album_known = -1, g_album_known_del;
/* A count found the card's first picture while the home was up: the group
 * comes as soon as it is not */
static bool g_album_come;

void shelf_album_counted(int n, int deleted)
{
	g_album_known = n;
	g_album_known_del = deleted;
}

int shelf_shots_at(const app *a)
{
	return group_at(a, HOMESYS_SHOT);
}

/* MP4's index, or -1 when the home has none */
static int mp4_at(const app *a)
{
	for (int i = 0; i < a->sys.count; i++)
		if (is_mp4(&a->sys.systems[i])) return i;
	return -1;
}

/* Album's place: right after MP4, the player's pictures beside their music
 * and videos; at the end with no MP4, before Add your games */
static int shots_place(const app *a)
{
	const int mp4 = mp4_at(a), last = a->sys.count - 1;

	if (mp4 >= 0) return mp4 + 1;
	return last >= 0 && is_add(&a->sys.systems[last]) ? last : last + 1;
}

/* Build Album's group: right after MP4, with one entry, when the card has a
 * picture and the group is on the home */
static void build_shots_shelf(app *a)
{
	game_entry *items;
	int *owner, n, nd, at;

	g_shots_have = g_album_come = false;
	g_album_n = g_album_del = 0;
	if (sys_kept(a) <= 0) return;
	if (g_album_known >= 0) {
		n = g_album_known;
		nd = g_album_known_del;
		g_album_known = -1;
		album_count_keep(n, nd);
	} else {
		n = album_count(a, &nd);
	}
	g_album_n = n;
	g_album_del = nd;
	/* A server's photos are Album's too, on a card with no picture */
	g_shots_have = n || nd > 0 || album_tabs() > ALBUM_TAB_IMMICH;
	/* Off the home: whether there is one, for its row there */
	if (!homesys_shown(HOMESYS_SHOT) || !g_shots_have) return;
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) {
		fprintf(stderr, "scan: no room for Album on the home\n");
		return;
	}
	items = calloc(1, sizeof *items);
	owner = calloc(1, sizeof *owner);
	if (!items || !owner) { free(items); free(owner); return; }
	snprintf(items[0].name, sizeof items[0].name, "%s", T(S_ALBUM_NAME));
	snprintf(items[0].title, sizeof items[0].title, "%s", T(S_ALBUM_NAME));
	at = shots_place(a);
	shelf_insert(a, at);
	owner[0] = at;
	if (!group_fill(a, at, T(S_ALBUM_NAME), HOMESYS_SHOT, "SCREENSHOTS.png", items, owner, 1))
		return;
	if (n < 0) fprintf(stderr, "scan: %-16s to be counted\n", "Album");
	else fprintf(stderr, "scan: %-16s %d picture%s\n", "Album", n, n == 1 ? "" : "s");
}

static void drop_shots_shelf(app *a)
{
	group_drop(a, HOMESYS_SHOT);
}

void refresh_shots_shelf(app *a)
{
	char tag[sizeof a->sys.systems[0].tag];
	int i, was = a->sys_cursor;

	if (a->sys.count <= 0) return;
	texload_bump();
	snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	drop_shots_shelf(a);
	build_shots_shelf(a);
	for (i = 0; i < a->sys.count; i++)
		if (!strcmp(a->sys.systems[i].tag, tag)) break;
	if (i < a->sys.count) {
		a->sys_cursor = i;
	} else {
		/* Stood on Album, and it went (its last picture deleted): the
		 * home, on what took its place */
		a->sys_cursor = was < a->sys.count ? was : a->sys.count - 1;
		if (a->sys_cursor < 0) a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* The number another, for the group as it is */
static void album_said(app *a, int n, int deleted)
{
	album_count_keep(n, deleted);
	if (shelf_shots_at(a) >= 0 && g_album_n != n) redraw_now();
	g_album_n = n;
	g_album_del = deleted;
}

/* The group comes, with that number */
static void album_comes(app *a, int n, int deleted)
{
	shelf_album_counted(n, deleted);
	refresh_shots_shelf(a);
}

void shelf_album_pass(app *a)
{
	const int taken = shots_take_new();
	int n, nd;

	if (taken >= 0) {
		/* What it took is there at once, whatever the card is found to have
		 * later; a number not known yet stays so */
		if (taken > 0 && !g_shots_have) album_comes(a, taken, 0);
		else if (taken > 0 && g_album_n >= 0) album_said(a, g_album_n + taken, g_album_del);
		album_count_ask();
	}
	if (album_count_new(a, &n, &nd)) {
		fprintf(stderr, "album: counted, %d and %d deleted\n", n, nd);
		album_said(a, n, nd);
		g_album_come = !g_shots_have && (n || nd > 0);
	}
	if (g_album_come && a->screen != SCREEN_SYSTEMS) album_comes(a, g_album_n, g_album_del);
}

/* Rebuild the Favorites shelf in place, for use the moment a favorite
 * changes. Restarting the launcher to see a star take effect is not an
 * answer.
 *
 * Drop and rebuild rather than patch: the shelf is a sorted projection of a
 * set over every other shelf, and the four cases - it appears, it grows, it
 * shrinks, it goes away - are one line each this way and four separate
 * index-juggling routines the other.
 *
 * Everything is re-found by TAG afterwards, never by index. Inserting or
 * removing the shelf moves every system up or down by one, so the index the
 * caller was standing on means something different by the time this returns.
 * The tag does not move. */
void refresh_favorites_shelf(app *a)
{
	/* Favorites is rebuilt in place, so its indices now name other games. */
	texload_bump();
	char tag[sizeof a->sys.systems[0].tag];
	int cur, i, order = 0;
	bool sorted = false;

	if (a->sys.count <= 0) return;
	snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	cur = a->view[a->sys_cursor].cursor;
	if ((i = group_at(a, HOMESYS_FAV)) >= 0) order = a->view[i].sort;

	drop_favorites_shelf(a);
	build_favorites_shelf(a);
	/* Built in name order with its setting cleared, so the order chosen for
	 * it is put back: without this, favoriting a game turned the shelf back
	 * to Name, and the menu said Name, until the next boot read the setting
	 * again. */
	if ((i = group_at(a, HOMESYS_FAV)) >= 0) {
		a->view[i].sort = order;
		sort_shelf(a, i);
	}

	for (i = 0; i < a->sys.count; i++)
		if (strcmp(a->sys.systems[i].tag, tag) == 0) break;

	if (i < a->sys.count) {
		a->sys_cursor = i;
		/* The Favorites list can shrink under the cursor - un-favoriting the
		 * game you are looking at is the ordinary way to use this. */
		if (cur >= a->view[i].list.count)
			cur = a->view[i].list.count ? a->view[i].list.count - 1 : 0;
		a->view[i].cursor = cur;
		cf_reset(&a->view[i].cf, cur);
	} else {
		/* The shelf being stood on no longer exists, which happens exactly
		 * once: un-favoriting the last favorite while inside Favorites. There
		 * is no list to stay in, so go back out to the shelves. */
		a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	/* And every console shelf with Favorites First on (DESIGN.md 11.70): a
	 * game marked goes up among its favorites, one taken away back among
	 * the others, at its place in the shelf's order, the cursor with it */
	allgames_hold(true);
	for (i = 0; i < a->sys.count; i++)
		if (a->view[i].fav_first && fav_first_offered(a, i)) {
			sort_shelf_keep(a, i);
			sorted = sorted || !a->view[i].owner;
		}
	allgames_hold(false);
	if (sorted) allgames_follow(a);
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* Recents built again, after a game ended (src/launch_screen.c), was
 * renamed or deleted: the game played last first. The shelf stood on is kept
 * by its tag, as refresh_favorites_shelf keeps it, since Recents coming or
 * going moves every index after it; on Recents itself the cursor stays on the
 * game it was on, which is now where the play put it, and its order as it
 * was. */
void refresh_recents_shelf(app *a)
{
	char tag[sizeof a->sys.systems[0].tag];
	group_keep k;
	int i;

	if (a->sys.count <= 0) return;
	texload_bump();
	snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	group_note(a, HOMESYS_RECENT, &k);
	drop_recents_shelf(a);
	build_recents_shelf(a);
	group_put_back(a, HOMESYS_RECENT, &k);
	for (i = 0; i < a->sys.count; i++)
		if (!strcmp(a->sys.systems[i].tag, tag)) break;
	if (i < a->sys.count) {
		a->sys_cursor = i;
	} else {
		/* Stood on Recents, and it went: no game resolves any more */
		a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* ---- All Games (DESIGN.md 11.88) -----------------------------------------
 *
 * Every game on the card in one shelf, a group like Favorites, after the
 * others, Off as it ships (MENU > Display > Home Systems, src/homesys.h).
 * Every system's games, the systems turned off the home too, as Favorites
 * keeps theirs; a second card's with their own shelves'. Never an entry
 * that is no game: a folder, Splore, PortMaster itself. Its games are
 * places (sysview.ref): a pointer to each where its own system keeps it,
 * and that system in `owner`, so a game is never copied (my pick in the
 * All Games lab, 2026-12-16). */

static bool is_ports(const system_cfg *s);

bool shelf_is_game(const system_cfg *s, const game_entry *g)
{
	/* Nor an app, nor the store's entry on the Apps shelf: All Games lists
	 * games (src/apps_screen.h) */
	return !g->folder && !(is_ports(s) && !strcasecmp(g->file, PM_SCRIPT)) && !is_apps(s) &&
	       !(!strcmp(s->tag, P8_TAG) && splore_file(g->file));
}

/* Whether game `g` of system `si` is one of All Games' */
static bool allgames_takes(const app *a, int si, const game_entry *g)
{
	return shelf_is_game(&a->sys.systems[si], g);
}

/* Every game's place and system, in the systems' order; false with none,
 * or no memory */
static bool allgames_gather(app *a, game_entry ***ref_out, int **owner_out, int *n_out)
{
	game_entry **ref;
	int *owner, n = 0, si, k;

	for (si = 0; si < sys_kept(a); si++) {
		const sysview *v = &a->view[si];

		if (v->owner || v->album || is_mp4(&a->sys.systems[si])) continue;
		n += sys_games_c(v)->count;
	}
	if (n <= 0) return false;
	ref = malloc((size_t)n * sizeof *ref);
	owner = malloc((size_t)n * sizeof *owner);
	if (!ref || !owner) { free(ref); free(owner); return false; }
	n = 0;
	for (si = 0; si < sys_kept(a); si++) {
		sysview *v = &a->view[si];
		game_list *gl;

		if (v->owner || v->album || is_mp4(&a->sys.systems[si])) continue;
		gl = sys_games(v);
		for (k = 0; k < gl->count; k++)
			if (allgames_takes(a, si, &gl->items[k])) {
				ref[n] = &gl->items[k];
				owner[n++] = si;
			}
	}
	if (n == 0) { free(ref); free(owner); return false; }
	*ref_out = ref;
	*owner_out = owner;
	*n_out = n;
	return true;
}

int shelf_all_at(const app *a)
{
	return group_at(a, HOMESYS_ALL);
}

/* After the other groups and the collections' places, or first when there is
 * none */
static int allgames_place(const app *a)
{
	static const char *const before[] = { HOMESYS_FAV, HOMESYS_RECENT, HOMESYS_COLL };
	int at = 0;

	for (unsigned i = 0; i < sizeof before / sizeof *before; i++) {
		int g = group_at(a, before[i]);

		if (g + 1 > at) at = g + 1;
	}
	for (int i = at; i < a->sys.count; i++)
		if (shelf_is_pin(a, i)) at = i + 1;
	return at;
}

static void build_allgames_shelf(app *a)
{
	game_entry **ref;
	int *owner, n, at, i;
	sysview *v;

	if (!homesys_shown(HOMESYS_ALL) || sys_kept(a) <= 0) return;
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) {
		fprintf(stderr, "scan: no room for an All Games shelf\n");
		return;
	}
	if (!allgames_gather(a, &ref, &owner, &n)) return;
	at = allgames_place(a);
	shelf_insert(a, at);
	for (i = 0; i < n; i++)
		if (owner[i] >= at) owner[i]++;
	v = &a->view[at];
	snprintf(a->sys.systems[at].name, CFG_STR, "%s", T(S_LIBRARY_ALL_GAMES));
	snprintf(a->sys.systems[at].tag, sizeof a->sys.systems[at].tag, "%s", HOMESYS_ALL);
	snprintf(a->sys.systems[at].card, CFG_STR, "%s", "ALLGAMES.png");
	a->sys.systems[at].accent = ZYPEROS_ACCENT;
	v->ref = ref;
	v->owner = owner;
	v->list.items = NULL;
	v->list.count = n;
	v->list.scanned = true;
	/* Its View, kept by its tag; the List as it ships (my pick in the lab:
	 * the longest list on the card reads as a list, DESIGN.md 11.39) */
	v->listed = view_listed(HOMESYS_ALL);
	v->grid = !v->listed && view_grid(HOMESYS_ALL);
	v->video = !v->listed && !v->grid && view_video(HOMESYS_ALL);
	{
		char on[8];

		v->fav_first = db_get_str(db_dev(), "favfirst." HOMESYS_ALL, on, sizeof on, NULL) &&
		               !strcmp(on, "on");
	}
	v->tex = calloc((size_t)n, sizeof *v->tex);
	v->tw  = calloc((size_t)n, sizeof *v->tw);
	v->th  = calloc((size_t)n, sizeof *v->th);
	v->cb  = calloc((size_t)n, sizeof *v->cb);
	if (!v->tex || !v->tw || !v->th || !v->cb) {
		free(v->tex); free(v->tw); free(v->th); free(v->cb);
		free(ref); free(owner);
		v->ref = NULL; v->owner = NULL; v->list.count = 0;
		shelf_remove(a, at);
		return;
	}
	fprintf(stderr, "scan: %-16s %d game%s, %zu bytes in places\n", "All Games", n, n == 1 ? "" : "s",
	        (size_t)n * (sizeof *ref + sizeof *owner + sizeof *v->tex + sizeof *v->tw + sizeof *v->th +
	                     sizeof *v->cb));
}

static void drop_allgames_shelf(app *a)
{
	int at = group_at(a, HOMESYS_ALL);
	sysview *v;

	if (at < 0) return;
	v = &a->view[at];
	for (int i = 0; i < v->list.count; i++)
		if (v->tex && v->tex[i]) SDL_DestroyTexture(v->tex[i]);
	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	free(v->ref);
	free(v->owner);
	v->ref = NULL;
	v->owner = NULL;
	v->list.count = 0;
	shelf_remove(a, at);
}

/* While every shelf is sorted (sort_all): one follow at its end. Held twice
 * by a rename, whose refresh of Favorites holds it too */
static int g_allgames_hold;

/* The game All Games' cursor was on before a system's games moved: its
 * place is a pointer into them, so once they have moved it names whichever
 * game took that spot, and the game must be read first */
static struct {
	bool set;
	int owner;
	char file[LIB_PATH];
} g_allgames_was;

static void all_mark(const app *a)
{
	int at = group_at(a, HOMESYS_ALL);
	const sysview *v;

	/* The first mark stands until the follow, over every move between */
	if (at < 0 || g_allgames_was.set) return;
	v = &a->view[at];
	if (v->cursor < 0 || v->cursor >= v->list.count) return;
	g_allgames_was.set = true;
	g_allgames_was.owner = v->owner[v->cursor];
	snprintf(g_allgames_was.file, sizeof g_allgames_was.file, "%s", v->ref[v->cursor]->file);
}

void allgames_mark(const app *a)
{
	all_mark(a);
	pins_mark(a);
}

void allgames_hold(bool hold)
{
	g_allgames_hold += hold ? 1 : -1;
}

/* `v`'s places changed for these, its textures let go; false with no memory,
 * the new ones freed and the shelf as it was */
static bool places_put(sysview *v, game_entry **ref, int *owner, int n)
{
	for (int i = 0; i < v->list.count; i++)
		if (v->tex && v->tex[i]) { SDL_DestroyTexture(v->tex[i]); v->tex[i] = NULL; }
	if (n != v->list.count) {
		SDL_Texture **tex = calloc((size_t)n, sizeof *tex);
		int *tw = calloc((size_t)n, sizeof *tw), *th = calloc((size_t)n, sizeof *th);
		float *cb = calloc((size_t)n, sizeof *cb);

		if (!tex || !tw || !th || !cb) {
			free(tex); free(tw); free(th); free(cb); free(ref); free(owner);
			return false;
		}
		free(v->tex); free(v->tw); free(v->th); free(v->cb);
		v->tex = tex; v->tw = tw; v->th = th; v->cb = cb;
	} else {
		memset(v->tw, 0, (size_t)n * sizeof *v->tw);
		memset(v->th, 0, (size_t)n * sizeof *v->th);
		memset(v->cb, 0, (size_t)n * sizeof *v->cb);
	}
	free(v->ref);
	free(v->owner);
	v->ref = ref;
	v->owner = owner;
	v->list.count = n;
	return true;
}

/* All Games' places taken again from its systems, in place: called when a
 * system's games moved or were let go (sort_shelf on a system's shelf,
 * sort_all's end, a rename, the titles read again), so no place names
 * another game. Its order, Favorites First, cursor (by the game) and View
 * kept; its textures let go, as its indices now name other games. The
 * collections' places on the home the same, before it. */
void allgames_follow(app *a)
{
	int at, n, i, cur = -1, owner_was = -1;
	game_entry **ref;
	int *owner;
	char file[LIB_PATH] = "";
	sysview *v;

	if (g_allgames_hold) return;
	pins_follow(a);
	at = group_at(a, HOMESYS_ALL);
	/* Nothing moved since it was read: the place still names its game */
	all_mark(a);
	if (g_allgames_was.set) {
		snprintf(file, sizeof file, "%s", g_allgames_was.file);
		owner_was = g_allgames_was.owner;
		g_allgames_was.set = false;
	}
	if (at < 0) return;
	v = &a->view[at];
	texload_bump();
	if (!allgames_gather(a, &ref, &owner, &n)) {
		/* No game is left to it: the shelf goes, as Favorites' does */
		drop_allgames_shelf(a);
		return;
	}
	if (!places_put(v, ref, owner, n)) {
		drop_allgames_shelf(a);
		return;
	}
	sort_shelf(a, at);
	for (i = 0; file[0] && i < n; i++)
		if (v->owner[i] == owner_was && !strcmp(v->ref[i]->file, file)) { cur = i; break; }
	if (cur < 0) cur = v->cursor < n ? v->cursor : n - 1;
	v->cursor = cur > 0 ? cur : 0;
	cf_reset(&v->cf, v->cursor);
	games_reset(&v->row, v->cursor, n, plat_now_ms());
	v->lm.set = false;
	v->gm.set = false;
}

/* Its cursor put on place `k`, as its Search Games lands it */
void allgames_land(app *a, int at, int k)
{
	sysview *v;

	if (at < 0 || at >= a->sys.count || !a->view[at].ref) return;
	v = &a->view[at];
	if (k < 0 || k >= v->list.count) return;
	v->cursor = k;
	cf_reset(&v->cf, k);
	games_reset(&v->row, k, v->list.count, plat_now_ms());
	v->lm.set = false;
	v->gm.set = false;
}

/* The names of the groups, Favorites, Recents and Collections, in the
 * language that is on: they are words, where every other shelf's name is a
 * system's */
void shelf_groups_rename(app *a)
{
	int i;

	if ((i = group_at(a, HOMESYS_FAV)) >= 0)
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_LIBRARY_FAVORITES));
	if ((i = group_at(a, HOMESYS_RECENT)) >= 0)
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_LIBRARY_RECENTS));
	if ((i = group_at(a, HOMESYS_COLL)) >= 0)
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_LIBRARY_COLLECTIONS));
	if ((i = group_at(a, HOMESYS_SHOT)) >= 0)
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_ALBUM_NAME));
	if ((i = group_at(a, HOMESYS_ALL)) >= 0)
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_LIBRARY_ALL_GAMES));
	/* and Apps, a word too, with its store's entry */
	if ((i = shelf_apps_at(a)) >= 0) {
		snprintf(a->sys.systems[i].name, sizeof a->sys.systems[i].name, "%s", T(S_APPS_TITLE));
		for (int k = 0; k < a->view[i].list.count; k++)
			if (apps_is_store(&a->view[i].list.items[k]))
				snprintf(a->view[i].list.items[k].title, sizeof a->view[i].list.items[k].title, "%s",
				         T(S_APPS_GET));
	}
}

/* MP4's shelf: a card per album, and which album each card is. Built in the
 * folder's own order, by artist; the order chosen for it is put on it by
 * sort_all once the setting has been read, the way every shelf's is. */
static void mp4_fill_view(sysview *v)
{
	int n = g_mp4.nalbums;

	if (n <= 0) return;
	v->list.items = calloc((size_t)n, sizeof *v->list.items);
	v->tex = calloc((size_t)n, sizeof *v->tex);
	v->tw = calloc((size_t)n, sizeof *v->tw);
	v->th = calloc((size_t)n, sizeof *v->th);
	v->cb = calloc((size_t)n, sizeof *v->cb);
	v->album = calloc((size_t)n, sizeof *v->album);
	if (!v->list.items || !v->tex || !v->tw || !v->th || !v->cb || !v->album) {
		free(v->list.items); free(v->tex); free(v->tw); free(v->th); free(v->cb);
		free(v->album);
		memset(v, 0, sizeof *v);
		return;
	}
	v->list.count = n;
	v->list.scanned = true;
	mp4_order_view(v);
}

/* MP4's shelf in its order, v->sort: which album each card is, and each
 * card's entry from its album - the artist in `name`, the album in `title`,
 * which the card is called, and its folder in `file`, which is how a change
 * of order finds the album that was selected. Filled afresh rather than
 * sorted in place: an entry is only ever a copy of the library's names. The
 * letter jump goes by whatever the shelf is in order of. */
void mp4_order_view(sysview *v)
{
	int k;

	/* The arrays hold every album; the shelf is the kind it shows. */
	if (!v->album) return;
	v->list.count = ml_shelf_order_kind(&g_mp4, (ml_order)v->sort, mp4_kind_shown(),
	                                    v->album);
	for (k = 0; k < v->list.count; k++) {
		game_entry *e = sv_game(v, k);
		int al = v->album[k];

		snprintf(e->name, sizeof e->name, "%s", g_mp4.artists[mp4_artist_of(al)].name);
		snprintf(e->title, sizeof e->title, "%s", g_mp4.albums[al].name);
		mp4_album_dir(al, e->file, sizeof e->file);
	}
	v->jump_by_name = v->sort == ML_BY_ARTIST;
}

/* A free name for `name` in `dir`: itself, or with " (2)", " (3)" ... before
 * its extension. False when none fits. */
static bool free_name(const char *dir, const char *name, char *out, size_t n)
{
	const char *dot = strrchr(name, '.');
	int stem = dot ? (int)(dot - name) : (int)strlen(name);
	int k;

	if (snprintf(out, n, "%s/%s", dir, name) >= (int)n) return false;
	for (k = 2; access(out, F_OK) == 0; k++) {
		if (k > 99) return false;
		if (snprintf(out, n, "%s/%.*s (%d)%s", dir, stem, name, k, dot ? dot : "")
		    >= (int)n) return false;
	}
	return true;
}

/* Songs loose at the top of Music/, in no folder, moved into Music/Singles,
 * where MP4 reads them as an album (ml_album's `singles`): loose, they were
 * on no shelf. Eric's call, 2026-10-05. A name already taken there gets " (2)"
 * and on, so nothing is overwritten. And Singles gets its cover, shipped with
 * ZyperOS (design/tools/gensingles.py), at Music/.media/Singles.png, where every
 * album's is kept, unless it already has one. A rename on the same card, so
 * it costs a folder read when there is nothing to move. */
#define SINGLES_GO 64

static void moves_ready(void);

/* One song's pairs into `go` at `k`: the song to a name that is free in
 * Singles, and the .lrc of its name with it. `buf` holds the four paths.
 * How many pairs (0: no free name). */
static int single_pairs(const char *music, const char *singles, const char *name, pm_pair *go,
                        char buf[4][LIB_PATH * 2 + 16])
{
	char *dot;
	int n = 1;

	snprintf(buf[0], sizeof buf[0], "%s/%s", music, name);
	if (!free_name(singles, name, buf[1], sizeof buf[1])) return 0;
	go[0] = (pm_pair){ buf[0], buf[1] };
	snprintf(buf[2], sizeof buf[2], "%s", buf[0]);
	snprintf(buf[3], sizeof buf[3], "%s", buf[1]);
	if ((dot = strrchr(buf[2], '.')) && strlen(dot) >= 4) {
		snprintf(dot, 5, ".lrc");
		if ((dot = strrchr(buf[3], '.')) && strlen(dot) >= 4 && access(buf[2], F_OK) == 0) {
			snprintf(dot, 5, ".lrc");
			if (access(buf[3], F_OK) != 0) go[n++] = (pm_pair){ buf[2], buf[3] };
		}
	}
	return n;
}

/* `n` loose songs into Singles: one go for them all, and where the card
 * refuses that, each by itself, so one song that will not move does not
 * keep the others at the top. How many moved. */
static int singles_go(const char *music, const char *singles, char (*loose)[256], int n)
{
	char (*buf)[4][LIB_PATH * 2 + 16] = calloc((size_t)n, sizeof *buf);
	pm_pair *go = calloc((size_t)n * 2, sizeof *go);
	int i, k = 0, songs = 0, moved = 0;

	mkdir(singles, 0755);
	moves_ready();
	if (buf && go) {
		for (i = 0; i < n; i++) {
			const int got = single_pairs(music, singles, loose[i], go + k, buf[i]);
			int j;

			/* Two loose songs that would take one name in Singles (the
			 * card does not tell capitals apart): the second by itself,
			 * after the first is there */
			for (j = 0; got && j < k; j++)
				if (!strcasecmp(go[j].to, go[k].to)) break;
			if (!got || j < k) continue;
			k += got;
			songs++;
		}
		if (k && pm_move(go, k) > 0) moved = songs;
	}
	free(go);
	free(buf);
	if (moved == n) return moved;
	/* The ones still at the top, each by itself */
	for (i = 0; i < n; i++) {
		char one[4][LIB_PATH * 2 + 16];
		pm_pair pair[2];
		int got;

		snprintf(one[0], sizeof one[0], "%s/%s", music, loose[i]);
		if (access(one[0], F_OK) != 0) continue;         /* it moved with the go */
		got = single_pairs(music, singles, loose[i], pair, one);
		if (got && pm_move(pair, got) > 0) moved++;
		else fprintf(stderr, "mp4: could not move %s into %s\n", loose[i], ML_SINGLES);
	}
	return moved;
}

static void mp4_tidy_singles(void)
{
	char music[LIB_PATH], singles[LIB_PATH + 16];
	char from[LIB_PATH * 2];
	char (*loose)[256] = NULL;
	int nloose = 0, cap = 0, moved = 0, i;
	struct dirent *e;
	struct stat st;
	DIR *d;

	snprintf(music, sizeof music, "%s/Music", P_CARD);
	snprintf(singles, sizeof singles, "%s/%s", music, ML_SINGLES);
	if (!(d = opendir(music))) return;
	/* Listed first, moved after: renaming out of a folder being read is
	 * allowed to show or skip entries. */
	while ((e = readdir(d))) {
		if (card_hidden_name(e->d_name) || !ml_is_audio(e->d_name)) continue;
		if (snprintf(from, sizeof from, "%s/%s", music, e->d_name) >= (int)sizeof from ||
		    stat(from, &st) != 0 || !S_ISREG(st.st_mode) ||
		    strlen(e->d_name) >= sizeof loose[0])
			continue;
		if (nloose == cap) {
			char (*more)[256] = realloc(loose, (size_t)(cap ? cap * 2 : 16) * sizeof *loose);

			if (!more) break;
			loose = more;
			cap = cap ? cap * 2 : 16;
		}
		snprintf(loose[nloose++], sizeof loose[0], "%s", e->d_name);
	}
	closedir(d);
	/* Each with what names it (src/pathmove.h): a favorite, a playlist's
	 * line and the plays of a song dragged to the top of Music go to
	 * Singles with it, and the file of its words beside it too. A go of
	 * SINGLES_GO songs at a time, so a card with a thousand loose songs
	 * reads its lists a few times and not a thousand. */
	for (i = 0; i < nloose; i += SINGLES_GO)
		moved += singles_go(music, singles, loose + i, nloose - i < SINGLES_GO ? nloose - i : SINGLES_GO);
	free(loose);
	if (moved)
		fprintf(stderr, "mp4: moved %d loose song%s into Music/%s\n",
		        moved, moved == 1 ? "" : "s", ML_SINGLES);
	singles_cover();
}

/* Singles' cover, the one shipped with ZyperOS, at Music/.media/Singles.png,
 * once there is a Singles and unless it has a cover already. At every scan,
 * and when the transfer screen opens, since a cover taken off the card there
 * was otherwise back only at the next restart (2026-10-05). */
void singles_cover(void)
{
	char music[LIB_PATH], singles[LIB_PATH + 16], cover[LIB_PATH * 2], src[LIB_PATH * 2];
	struct stat st;

	snprintf(music, sizeof music, "%s/Music", P_CARD);
	snprintf(singles, sizeof singles, "%s/%s", music, ML_SINGLES);
	if (stat(singles, &st) != 0 || !S_ISDIR(st.st_mode)) return;
	snprintf(cover, sizeof cover, "%s/.media/%s.jpg", music, ML_SINGLES);
	if (file_nonempty(cover)) return;
	snprintf(cover, sizeof cover, "%s/.media/%s.png", music, ML_SINGLES);
	if (file_nonempty(cover)) return;
	snprintf(src, sizeof src, "%s/.media", music);
	mkdir(src, 0755);
	snprintf(src, sizeof src, "%s/singles.png", P_ROOT);
	copy_file(src, cover);
}

/* ---- MP4: albums filed under their artists -----------------------------
 *
 * An album folder straight in Music/ is its own artist on the shelf, so
 * Trompe Le Monde sorted under T rather than with the Pixies. Its tags say who
 * it is by, and MP4's player reads them (src/mp4d/tags.h): with a clear
 * answer it moves to Music/<artist>/<album>, its cover and Album Art's memory
 * of it with it, and the shelf is read again once. Eric's call, 2026-10-05.
 *
 * Left where it is when the tags give no clear answer (a podcast, a mix), when
 * the answer is its own name, when Music/<artist>/<album> is already there,
 * and for now when MP4's queue has a song of it, whose path the move would
 * break: its answer is kept, the others go on, and it moves once the queue has
 * let go of it. Never Singles, never a book. The
 * player is not up at the first scan of a boot, so this happens a moment
 * after, one album at a time, from the main loop. */
typedef struct {
	char dir[LIB_PATH];
	unsigned asked;
	bool done;
	bool held;               /* answered, in the queue: `by`, and the queue it was in */
	char by[256];
	unsigned left;
} flat_album;
static flat_album *g_flat;
static int         g_nflat;
bool        g_mp4_moved;            /* something moved: read it again */

/* The albums straight in Music/, after a scan. */
static void flat_albums_find(void)
{
	int i;

	free(g_flat);
	g_nflat = 0;
	g_flat = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *g_flat);
	if (!g_flat) return;
	for (i = 0; i < g_mp4.nalbums; i++) {
		const ml_album *al = &g_mp4.albums[i];
		const char *p, *slash;

		if (al->book || al->singles || al->n <= 0) continue;
		p = g_mp4.tracks[al->first].path;            /* Music/<album>/<track> */
		if (strncmp(p, "Music/", 6) || !(slash = strchr(p + 6, '/')) ||
		    strchr(slash + 1, '/'))
			continue;
		snprintf(g_flat[g_nflat++].dir, sizeof g_flat[0].dir, "%.*s", (int)(slash - p), p);
	}
}

/* An artist's name as a folder: what the card cannot store in one becomes -,
 * and no leading or trailing space or trailing dot. */
static void folder_name(const char *in, char *out, size_t n)
{
	size_t o = 0, len;

	while (*in == ' ') in++;
	for (; *in && o + 1 < n; in++)
		out[o++] = strchr("/\\:*?\"<>|", *in) || (unsigned char)*in < 0x20 ? '-' : *in;
	out[o] = '\0';
	for (len = o; len && (out[len - 1] == ' ' || out[len - 1] == '.'); len--) out[len - 1] = '\0';
}

/* ---- the launcher's listeners of a moved path (src/pathmove.h) ------------------------ */

/* What Album Art remembers of an album, so it is not fetched again */
static bool art_moved(const pm_pair *p, int n) { return pathrows_moved(db_lib(), P_CARD, "mp4art.", p, n); }

/* All this handheld keeps of a book and of a video by its path */
static bool places_moved(const pm_pair *p, int n)
{
	bool ok = true;
	int i;

	for (i = 0; PATHROWS_PLACES[i]; i++)
		if (!pathrows_moved(db_dev(), P_CARD, PATHROWS_PLACES[i], p, n)) ok = false;
	vidstate_reread();
	return ok;
}

/* A book or a film that is deleted leaves no place and no mark: another one
 * that comes to its path later would open at that second, or be watched */
static bool places_removed(const char *const *gone, int n)
{
	bool ok = true;
	int i;

	/* And the place of the film or book last seen, which its keeper would
	 * write again as the next one starts */
	mp4_places_forget();
	for (i = 0; PATHROWS_PLACES[i]; i++)
		if (!pathrows_removed(db_dev(), P_CARD, PATHROWS_PLACES[i], gone, n)) ok = false;
	vidstate_reread();
	return ok;
}

/* Where MP4 was, for the next start (src/mp4resume.h) */
static bool resume_moved(const pm_pair *p, int n)
{
	char v[MP4RESUME_PATH + 64], now[PM_PATH];
	mp4resume r;

	if (!db_get_str(db_dev(), MP4RESUME_KEY, v, sizeof v, "") || !v[0] || !mp4resume_parse(v, &r)) return true;
	if (mp4moved_rel(P_CARD, p, n, r.track, now, sizeof now) != 1) return true;
	/* A new path the row cannot say (longer than the row's path) is not a
	 * write that may work later: the row stays, and MP4 comes back to
	 * nothing, where "no" would be asked again for ever */
	if (snprintf(r.track, sizeof r.track, "%s", now) >= (int)sizeof r.track || !mp4resume_format(&r, v, sizeof v)) {
		fprintf(stderr, "mp4: where MP4 was cannot name %s: the row stays\n", now);
		return true;
	}
	return db_set_str(db_dev(), MP4RESUME_KEY, v);
}

typedef struct { const pm_pair *p; int n; } go_said;

static bool track_now(const char *path, char *out, size_t n, void *ctx)
{
	const go_said *g = ctx;

	return mp4moved_rel(P_CARD, g->p, g->n, path, out, n) == 1;
}

/* The queue names its songs by their paths: each follows its file, but the
 * one that plays (mp4c_tracks_moved). The system's own move of an album
 * never comes here with a song of the queue: file_album waits for the queue
 * to let go of it. */
static bool queue_moved(const pm_pair *p, int n)
{
	go_said g = { p, n };

	mp4c_tracks_moved(track_now, &g);
	return true;
}

/* The copies MP4's pages keep of the card's files */
static bool pages_moved(const pm_pair *p, int n)
{
	(void)p; (void)n;
	music_paths_moved();
	return true;
}

static const pm_listener MOVE_ROWS[] = {
	{ .name = "MP4's queue", .moved = queue_moved },
	{ .name = "what Album Art remembers", .moved = art_moved },
	{ .name = "the books' and the videos' places", .moved = places_moved, .removed = places_removed },
	{ .name = "where MP4 was", .moved = resume_moved },
	{ .name = "MP4's pages", .moved = pages_moved },
};

/* A long go of an app's moves is written down and still being said, a part a
 * pass (app_moves_step): until it is over the system moves nothing itself,
 * since pm_move refuses while a go is written down */
static bool g_app_moves;
static int g_app_moves_parts;            /* said so far, a pass of the home each */
static unsigned g_app_moves_longest;     /* the longest of them, in ms */

/* What a player would feel, said in the log as "too long": the reading and
 * the proof are before the home is drawn, a part is inside one of its passes */
#define APP_MOVES_READ_MOST 1000
#define APP_MOVES_PART_MOST 50

/* What an app said it moved (zy_moved), said to the listeners: src/appmoves.h.
 * From moves_ready, so once at the launcher's start, which an app's end is.
 * The launcher started over a running app, for its menu or for the folder
 * picker, never comes here: it reads the card with no `tidy`, or not at all.
 * With no list this is a look for its file.
 *
 * All of the proof is here, before anything of the system's own moves a
 * song: a song that went on to Singles first is not where its app said. A
 * go of one part is said here too, so the shelves are built once, with
 * every mark in its place. The parts of a longer one are said while the
 * home is up, and the note finishes them at the next start if this run ends
 * before that. */
static void app_moves_begin(const char *card)
{
	static struct appmoves m;
	const unsigned began = plat_now_ms();
	enum appmoves_next next;
	card2_state c2;
	int n = 0;

	card2_read(card2_state_path(), &c2);
	next = appmoves_begin(&m, card, c2.state == CARD2_MOUNTED ? card2_mount_path() : NULL);
	if (next == APPMOVES_PROVE) {
		n = appmoves_count(&m);
		next = appmoves_prove(&m);
	}
	if (n > APPMOVES_WAIT_ABOVE) g_app_moves = next == APPMOVES_SAY;
	else while (next == APPMOVES_SAY) next = appmoves_say();
	/* How many wait besides: none, a long go's parts, or a go for a listener
	 * that cannot write now */
	if (n) {
		const unsigned took = plat_now_ms() - began;

		fprintf(stderr, "moves: an app's %d moves read in %u ms%s, %d goes still to say\n", n, took,
		        took > APP_MOVES_READ_MOST ? " (too long)" : "", pm_owed());
	}
}

/* The next part of a long go. Over: the shelves are read again, with every
 * mark in its place and what had to wait for the go done (Singles). */
static void app_moves_step(void)
{
	const unsigned began = plat_now_ms();
	const enum appmoves_next next = appmoves_say();
	const unsigned took = plat_now_ms() - began;

	g_app_moves_parts++;
	if (took > g_app_moves_longest) g_app_moves_longest = took;
	if (next == APPMOVES_SAY) return;
	g_app_moves = false;
	g_mp4_moved = true;
	fprintf(stderr, "moves: the app's moves are said behind the home in %d parts, the longest %u ms%s\n", g_app_moves_parts,
	        g_app_moves_longest, g_app_moves_longest > APP_MOVES_PART_MOST ? " (too long)" : "");
}

/* Once a run, before the first read of the card's music: the listeners
 * named, a go that a power cut stopped finished or taken back, and then
 * what an app moved */
static void moves_ready(void)
{
	static char note[LIB_PATH * 2], card[LIB_PATH];
	static bool ready;
	int i;

	if (ready) return;
	ready = true;
	snprintf(card, sizeof card, "%s", P_CARD);
	snprintf(note, sizeof note, "%s/.zyperos/paths-moved", P_SHARED);
	mp4moved_card(card);
	pm_note_at(note);
	/* The cards a path can be on: this one and the second slot's */
	pm_root(card);
	pm_root(card2_mount_path());
	for (i = 0; i < MP4MOVED_N; i++) pm_listen(&MP4MOVED[i]);
	for (i = 0; i < (int)(sizeof MOVE_ROWS / sizeof MOVE_ROWS[0]); i++) pm_listen(&MOVE_ROWS[i]);
	if (!pm_recover()) fprintf(stderr, "mp4: a move is still written down in %s\n", note);
	app_moves_begin(card);
}

/* Move Music/<album> under its artist, with its cover and everything that
 * names its songs (src/pathmove.h): all of it, or nothing. 1 moved, 0 left
 * where it is, -1 not now (MP4 is playing from it). */
static int file_album(const char *rel, const char *artist)
{
	const char *album = strrchr(rel, '/') + 1;
	char who[256], from[LIB_PATH * 2], to[LIB_PATH * 2 + 256];
	char cfrom[2][LIB_PATH * 2 + 300], cto[2][LIB_PATH * 2 + 600];
	static const char *const EXT[] = { "jpg", "png" };
	pm_pair go[3];
	size_t rl = strlen(rel);
	const char *t;
	int k;

	folder_name(artist, who, sizeof who);
	if (!who[0] || !strcmp(who, album) || !strcmp(who, ML_SINGLES)) return 0;
	snprintf(from, sizeof from, "%s/%s", P_CARD, rel);
	snprintf(to, sizeof to, "%s/Music/%s/%s", P_CARD, who, album);
	if (access(to, F_OK) == 0) {
		fprintf(stderr, "mp4: Music/%s stays: Music/%s/%s is there already\n",
		        album, who, album);
		return 0;
	}
	for (k = 0; (t = mp4c_track(k)); k++)
		if (!strncmp(t, rel, rl) && t[rl] == '/') return -1;
	go[0] = (pm_pair){ from, to };
	/* Its cover, from Music/.media to the artist's. */
	for (k = 0; k < 2; k++) {
		snprintf(cfrom[k], sizeof cfrom[k], "%s/Music/.media/%s.%s", P_CARD, album, EXT[k]);
		snprintf(cto[k], sizeof cto[k], "%s/Music/%s/.media/%s.%s", P_CARD, who, album, EXT[k]);
		go[1 + k] = (pm_pair){ cfrom[k], cto[k] };
	}
	moves_ready();
	if (pm_move(go, 3) < 1) {
		fprintf(stderr, "mp4: could not move Music/%s under Music/%s\n", album, who);
		return 0;
	}
	fprintf(stderr, "mp4: filed Music/%s under Music/%s\n", album, who);
	return 1;
}

/* Whether any album is still waiting for its answer: the shelf is read again
 * once they all have one, not once per album moved. One the queue holds has
 * its answer: waited for, those moved would stay on the shelf at paths that
 * are gone for as long as it plays. */
bool flat_albums_waiting(void)
{
	int i;

	for (i = 0; i < g_nflat; i++)
		if (!g_flat[i].done && (!g_flat[i].held || g_flat[i].left != mp4c_queue_left())) return true;
	return false;
}

/* Album `i` by `name`, "" for no clear answer: moved, left, or held */
static void flat_answer(int i, const char *name)
{
	const int r = name[0] ? file_album(g_flat[i].dir, name) : 0;

	g_flat[i].held = r < 0;
	g_flat[i].done = r >= 0;
	if (r > 0) g_mp4_moved = true;
	if (r >= 0) return;
	if (name != g_flat[i].by) snprintf(g_flat[i].by, sizeof g_flat[i].by, "%s", name);
	g_flat[i].left = mp4c_queue_left();
}

/* One step: take what the player has answered, look at one album the queue
 * held and may have let go of, and ask about the next with no answer yet.
 * From the main loop and the transfer screen's. Not while the downloads get
 * covers and lyrics: they go by the paths and the places in the library that
 * they began with. An app's long go comes first, a part a step: no album is
 * filed while it is written down. */
void mp4_file_albums(void)
{
	char dir[LIB_PATH * 2], name[256];
	unsigned now = plat_now_ms();
	int i;

	if (musicdl_running()) return;
	if (g_app_moves) { app_moves_step(); return; }
	while (mp4c_artist_take(dir, sizeof dir, name, sizeof name))
		for (i = 0; i < g_nflat; i++) {
			if (g_flat[i].done || g_flat[i].held || strcmp(g_flat[i].dir, dir)) continue;
			flat_answer(i, name);
			break;
		}
	for (i = 0; i < g_nflat; i++)
		if (g_flat[i].held && g_flat[i].left != mp4c_queue_left()) {
			flat_answer(i, g_flat[i].by);
			break;
		}
	/* One at a time: the next once this one is answered, or after five
	 * seconds for an answer lost with the player. */
	for (i = 0; i < g_nflat; i++) {
		if (g_flat[i].done || g_flat[i].held) continue;
		if (g_flat[i].asked && now - g_flat[i].asked < 5000) return;
		if (mp4c_artist_ask(g_flat[i].dir)) g_flat[i].asked = now ? now : 1;
		return;
	}
}

/* The videos the shelf is made of, and their file for the next start. Videos/
 * is read at any depth, a folder for each season, so no start does it before
 * its first frame: it shows the videos of the last read, and lib_check reads
 * the folders again after it. */
static ml_videos g_videos;
static SDL_atomic_t g_lib_gen;  /* one more at every scan: a check older is moot */

unsigned shelves_gen(void) { return g_mp4_gen + (unsigned)SDL_AtomicGet(&g_lib_gen); }
static SDL_mutex *g_save_lock;  /* the start's kept files, written by a scan and by a check */

static void videos_path(char *out, size_t n)
{
	snprintf(out, n, "%s/saved-videos", P_USERDATA);
}

static void videos_save(const ml_videos *v)
{
	char path[LIB_PATH];

	videos_path(path, sizeof path);
	if (!ml_videos_save(path, v)) fprintf(stderr, "videos: could not write %s\n", path);
}

/* `known`: the last read's do. With none in it Videos/ is read all the same:
 * a folder with no video costs nothing to read, and one that was filled since
 * must not show as empty. `keep`: a read is kept for the next start. */
static void videos_for_shelf(bool known, bool keep)
{
	char path[LIB_PATH];
	unsigned t0 = plat_now_ms();

	if (known && !g_videos.n) {
		ml_videos_free(&g_videos);
		videos_path(path, sizeof path);
		ml_videos_load(path, &g_videos);
	}
	if (known && g_videos.n) {
		fprintf(stderr, "videos: %d from the last read, Videos/ not read\n", g_videos.n);
		return;
	}
	ml_videos_free(&g_videos);
	ml_videos_read(g_mp4_root, &g_videos);
	fprintf(stderr, "videos: Videos/ read for the shelf in %u ms, %d videos\n", plat_now_ms() - t0, g_videos.n);
	if (!keep) return;
	if (g_save_lock) SDL_LockMutex(g_save_lock);
	videos_save(&g_videos);
	if (g_save_lock) SDL_UnlockMutex(g_save_lock);
}

/* MP4's card, after the consoles, Ports and Apps, when there is music to play.
 *
 * After Favorites and after the empty systems are hidden, so it is neither
 * compacted away for having no games nor shifted by Favorites being inserted
 * in front: it is appended, and every later insertion moves it along with
 * everything else. Its view holds the albums - see mp4_fill_view - so A on
 * the card opens a shelf of their covers, the way a console's opens its
 * games.
 *
 * Hidden when the folder is empty or missing, the same rule an empty system
 * and an empty Favorites shelf follow: a card should lead somewhere. */
/* ---------- Apps (src/apps_screen.h, DESIGN.md 11.102) ---------------------
 *
 * A shelf of the card's apps, where the image starts apps: after the
 * consoles and Ports, before MP4 and Album, which are built after it.
 * It is no group: its entries are its own (no owner map), each an app by
 * its id, and Recents holds copies of them as it holds a port's. A card
 * with no app has no Apps on the home, but for the store's entry where
 * there is a store. Built before Favorites and Recents, so an app played
 * resolves on Recents. */

int shelf_apps_at(const app *a)
{
	for (int i = 0; i < a->sys.count; i++)
		if (!a->view[i].owner && is_apps(&a->sys.systems[i])) return i;
	return -1;
}

static void build_apps_shelf(app *a)
{
	game_entry *items = NULL;
	system_cfg *s;
	sysview *v;
	int n, at;

	if ((!apps_has() && !apps_closed()) || sys_kept(a) >= CFG_MAX_SYSTEMS) return;
	if ((n = apps_shelf_entries(&items)) <= 0) return;
	/* Before MP4, or before what stands at the end with no MP4 */
	if ((at = mp4_at(a)) < 0 && (at = group_at(a, HOMESYS_SHOT)) < 0) at = shots_place(a);
	shelf_insert(a, at);
	s = &a->sys.systems[at];
	v = &a->view[at];
	snprintf(s->name, CFG_STR, "%s", T(S_APPS_TITLE));
	snprintf(s->tag, sizeof s->tag, "%s", APPS_TAG);
	snprintf(s->card, CFG_STR, "%s", APPS_TAG ".png");
	/* ZyperOS's own, as MP4 is */
	s->accent = ZYPEROS_ACCENT;
	v->list.items = items;
	v->list.count = n;
	v->list.scanned = true;
	v->listed = view_listed(APPS_TAG);
	v->grid = !v->listed && view_grid(APPS_TAG);
	v->tex = calloc((size_t)n, sizeof *v->tex);
	v->tw  = calloc((size_t)n, sizeof *v->tw);
	v->th  = calloc((size_t)n, sizeof *v->th);
	v->cb  = calloc((size_t)n, sizeof *v->cb);
	if (!v->tex || !v->tw || !v->th || !v->cb) {
		view_free(v);
		shelf_remove(a, at);
		return;
	}
	fprintf(stderr, "scan: %-16s %d app%s%s\n", "Apps", n - apps_shelf_offers(a, at),
	        n - apps_shelf_offers(a, at) == 1 ? "" : "s", apps_shelf_offers(a, at) ? ", the store's entry" : "");
}

/* An app among the favorites: on Favorites as it stands, or in the set (an
 * app marked while Favorites was off the home). Favorites' apps are the
 * Apps shelf's entries, as Recents' are, so it is built again with it. */
static bool favorites_hold_app(const app *a, int apps_at)
{
	const int f = group_at(a, HOMESYS_FAV);
	const char *tag, *file;

	for (int k = 0; f >= 0 && apps_at >= 0 && k < a->view[f].list.count; k++)
		if (a->view[f].owner[k] == apps_at) return true;
	for (int i = 0; i < fav_count(); i++)
		if (fav_at(i, &tag, &file) && !strcmp(tag, APPS_TAG)) return true;
	return false;
}

void refresh_apps_shelf(app *a)
{
	char tag[sizeof a->sys.systems[0].tag], file[LIB_PATH] = "";
	int at = shelf_apps_at(a), was = a->sys_cursor, cursor = 0, sort = 0, i;
	bool had = at >= 0, listed = false, grid = false;
	const bool favs = favorites_hold_app(a, at);
	sysview *v;

	if (a->sys.count <= 0 && !apps_has()) return;
	texload_bump();
	tag[0] = '\0';
	if (a->sys.count > 0) snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	if (had) {
		v = &a->view[at];
		cursor = v->cursor;
		sort = v->sort;
		listed = v->listed;
		grid = v->grid;
		if (v->cursor >= 0 && v->cursor < v->list.count)
			snprintf(file, sizeof file, "%s", v->list.items[v->cursor].file);
		for (i = 0; i < v->list.count; i++)
			if (v->tex && v->tex[i]) SDL_DestroyTexture(v->tex[i]);
		view_free(v);
		shelf_remove(a, at);
	}
	build_apps_shelf(a);
	if ((at = shelf_apps_at(a)) >= 0) {
		int c = -1;

		v = &a->view[at];
		if (had) {
			v->sort = sort;
			v->listed = listed;
			v->grid = grid;
		}
		sort_shelf(a, at);
		for (i = 0; file[0] && i < v->list.count; i++)
			if (!strcmp(v->list.items[i].file, file)) c = i;
		/* The app it was on gone (Remove App): the one that took its place */
		if (c < 0 && had) c = cursor < v->list.count ? cursor : v->list.count - 1;
		v->cursor = c > 0 ? c : 0;
		cf_reset(&v->cf, v->cursor);
		games_reset(&v->row, v->cursor, v->list.count, plat_now_ms());
	}
	for (i = 0; i < a->sys.count; i++)
		if (tag[0] && !strcmp(a->sys.systems[i].tag, tag)) break;
	if (i < a->sys.count) {
		a->sys_cursor = i;
	} else {
		/* Stood on Apps, and it went with its last app: the home, on what
		 * took its place */
		a->sys_cursor = was < a->sys.count ? was : a->sys.count - 1;
		if (a->sys_cursor < 0) a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
	/* Favorites' and Recents' apps are this shelf's entries, by its place
	 * on the home */
	if (favs) refresh_favorites_shelf(a);
	refresh_recents_shelf(a);
}

/* The choice belongs to the folder on this card. Read all choices in
 * one pass, including when the library comes from a cached video list. */
#define VIDEO_TYPE "mp4.folder."
static bool video_folder_key(const char *rel, char *key, size_t n)
{
	if (!rel || strncmp(rel, "Videos/", 7) || !rel[7] || strlen(rel) >= LIB_PATH) return false;
	for (const char *part = rel + 7; part; ) {
		const char *end = strchr(part, '/');
		size_t len = end ? (size_t)(end - part) : strlen(part);

		if (!len || (len == 1 && part[0] == '.') || (len == 2 && !strncmp(part, "..", 2))) return false;
		part = end ? end + 1 : NULL;
	}
	return snprintf(key, n, VIDEO_TYPE "%s", rel) < (int)n;
}

ml_folder_type mp4_folder_type(const char *rel)
{
	char key[LIB_PATH + sizeof VIDEO_TYPE];
	int type;

	if (!video_folder_key(rel, key, sizeof key)) return ML_FOLDER_AUTO;
	type = db_get_int(db_lib(), key, ML_FOLDER_AUTO);
	return type >= ML_FOLDER_AUTO && type <= ML_FOLDER_FILMS ? (ml_folder_type)type : ML_FOLDER_AUTO;
}

bool mp4_folder_set(const char *rel, ml_folder_type type)
{
	char key[LIB_PATH + sizeof VIDEO_TYPE];

	if (!video_folder_key(rel, key, sizeof key) || type > ML_FOLDER_FILMS) return false;
	return type == ML_FOLDER_AUTO ? db_del(db_lib(), key) : db_set_int(db_lib(), key, type);
}

typedef struct {
	ml_folder_rule *head;
	bool incomplete;
} video_rules;

static bool video_folder_read(const char *key, const char *value, void *ctx)
{
	video_rules *rules = ctx;
	ml_folder_rule *r;
	const char *rel = key + sizeof VIDEO_TYPE - 1;

	if (!value[0] || value[1] || value[0] < '1' || value[0] > '3' || strlen(rel) >= LIB_PATH)
		return true;
	r = malloc(sizeof *r);
	if (!r) {
		rules->incomplete = true;
		fprintf(stderr, "videos: no memory for folder types, skipping videos\n");
		return false;
	}
	r->type = (ml_folder_type)(value[0] - '0');
	snprintf(r->rel, sizeof r->rel, "%s", rel);
	r->next = rules->head;
	rules->head = r;
	return true;
}

static bool scan_mp4_library(void)
{
	video_rules rules = { 0 };
	const ml_videos none = { 0 };
	bool ok;

	if (!db_library_prefix_current(VIDEO_TYPE, video_folder_read, &rules)) {
		fprintf(stderr, "videos: folder types unavailable or incomplete, skipping videos\n");
		rules.incomplete = true;
	}
	/* Partial rules could make a clip a film and overwrite its place. */
	ok = ml_scan_card_typed(g_mp4_root, rules.incomplete ? &none : &g_videos, &g_mp4, rules.head);
	while (rules.head) {
		ml_folder_rule *old = rules.head;

		rules.head = old->next;
		free(old);
	}
	return ok;
}

static bool read_mp4_library(bool tidy, bool known)
{
	int i;

	/* A process that reads the card and writes nothing (mp4_shelf_alone)
	 * finishes no move either: that is the launcher's */
	if (tidy) moves_ready();

	/* Everything indexed by album goes with the albums: a rescan can put a
	 * different album at every index. */
	g_mp4_gen++;
	g_nflat = 0;
	ml_free(&g_mp4);
	free(g_cov);
	g_cov = NULL;
	free(g_book_done);
	g_book_done = NULL;
	np_forget();
	snprintf(g_mp4_root, sizeof g_mp4_root, "%s", P_CARD);
	/* Loose songs into Singles at a start or a rescan, never from a process
	 * beside a program (mp4_shelf_alone), which only reads the card */
	if (tidy && !g_app_moves) mp4_tidy_singles();
	videos_for_shelf(known, tidy);
	if (!scan_mp4_library() || g_mp4.ntracks == 0) {
		fprintf(stderr, "scan: %-16s no music, books or videos in %s\n", "MP4", g_mp4_root);
		return false;
	}
	g_book_done = calloc((size_t)g_mp4.nalbums, sizeof *g_book_done);
	if (!g_book_done) { ml_free(&g_mp4); return false; }
	for (i = 0; i < g_mp4.nalbums; i++) {
		char key[LIB_PATH + 8], val[16];

		if (!g_mp4.albums[i].book) continue;
		book_key(i, key, sizeof key);
		db_get_str(db_dev(), key, val, sizeof val, "");
		g_book_done[i] = !strcmp(val, "finished");
	}
	return true;
}

/* The follower has no views. Repeated handovers must not append shelves. */
void mp4_follow_library(void)
{
	read_mp4_library(false, false);
}

static void build_mp4_shelf(app *a, bool tidy, bool known)
{
	system_cfg *s;
	int i;

	if (!read_mp4_library(tidy, known)) return;
	g_cov = calloc((size_t)g_mp4.nalbums, sizeof *g_cov);
	flat_albums_find();
	{
		char show[16];

		/* All is where the shelf starts since 2026-11-09. A handheld from
		 * before kept "music" or "videos" - often not chosen at all but
		 * left by the shelf following what played - so it starts on All
		 * once, and a kind chosen after that is kept. */
		if (!db_has(db_dev(), "mp4.show_all_once")) {
			db_set_str(db_dev(), "mp4.show", "all");
			db_set_str(db_dev(), "mp4.show_all_once", "1");
		}
		db_get_str(db_dev(), "mp4.show", show, sizeof show, "all");
		g_mp4_kind = !strcmp(show, "books") ? ML_BOOKS : !strcmp(show, "videos") ? ML_VIDEOS
		            : !strcmp(show, "music") ? ML_MUSIC : ML_ALL;
	}
	if (sys_kept(a) >= CFG_MAX_SYSTEMS) return;
	/* After every console, Ports and Apps: the systems off the home move up one */
	i = a->sys.count;
	shelf_insert(a, i);
	s = &a->sys.systems[i];
	/* MP4, the media player, once the audio player Muse (until 2026-11-05).
	 * Its tag is MP4 from 1.1.1; until then it kept the old name, MUSE, and
	 * the settings keyed by the tag and a card's .last moved over at the
	 * first start (src/mp4keys.h, mp4keys_tag_migrate). */
	snprintf(s->name, CFG_STR, "%s", "MP4");
	snprintf(s->tag, sizeof s->tag, "%s", MP4_TAG);
	snprintf(s->card, CFG_STR, "%s", MP4_TAG ".png");
	s->accent = ZYPEROS_ACCENT;
	mp4_fill_view(&a->view[i]);
	fprintf(stderr, "scan: %-16s %d artists, %d albums, %d books, %d videos, %d tracks\n", "MP4",
	        g_mp4.nartists, ml_count(&g_mp4, false), ml_count(&g_mp4, true),
	        ml_count_kind(&g_mp4, ML_VIDEOS), g_mp4.ntracks);
}

/* ---------- the free games of a new card (src/starter.h) ------------------ */

bool is_add(const system_cfg *s) { return !strcmp(s->tag, STARTER_ADD_TAG) && !s->folder[0]; }

const starter_game *shelf_starter(const app *a, int sys, const game_entry *g)
{
	/* A second card's is the player's own, whatever its name, and so is one
	 * of the same name in another folder of its shelf (game_folder) */
	return g->card || g->folder ? NULL : starter_find(game_folder(&a->sys.systems[sys], g), g->file);
}

int shelf_starters(const app *a, int sys)
{
	const game_list *gl = sys_games_c(&a->view[sys]);
	int n = 0;

	if (starter_count() == 0 || a->view[sys].owner || !a->sys.systems[sys].folder[0]) return 0;
	for (int i = 0; i < gl->count; i++) n += shelf_starter(a, sys, &gl->items[i]) != NULL;
	return n;
}

int shelf_own_games(const app *a, int sys)
{
	const system_cfg *s = &a->sys.systems[sys];

	if (a->view[sys].owner || is_mp4(s) || !s->folder[0]) return 0;
	return sys_games_c(&a->view[sys])->count - pm_shelf_offers(a, sys) - shelf_starters(a, sys);
}

bool own_games(const app *a)
{
	for (int i = 0; i < sys_kept(a); i++)
		if (shelf_own_games(a, i) > 0) return true;
	return false;
}

/* Add your games, the home's last card after MP4 and Album: there while the free games
 * are the only ones, gone with the first game of the player's own and back
 * when the last of those is deleted. The list is read again each time, as a
 * game deleted is no longer one of them. */
static void build_add_shelf(app *a)
{
	char list[LIB_PATH];
	system_cfg *s;
	int i;

	for (i = 0; i < a->sys.count; i++)
		if (is_add(&a->sys.systems[i])) { shelf_remove(a, i); break; }
	snprintf(list, sizeof list, "%s/starter.txt", P_SHARED);
	if (starter_read(list, P_ROMS) == 0 || own_games(a) || sys_kept(a) >= CFG_MAX_SYSTEMS) return;
	i = a->sys.count;
	shelf_insert(a, i);
	s = &a->sys.systems[i];
	snprintf(s->name, CFG_STR, "%s", T(S_STARTER_ADD));
	snprintf(s->tag, sizeof s->tag, "%s", STARTER_ADD_TAG);
	s->accent = ZYPEROS_ACCENT;
	a->view[i].list.scanned = true;
	fprintf(stderr, "scan: %-16s %d free games and none of the player's own\n", STARTER_ADD_TAG, starter_count());
}

/* MP4's card alone, for a process that shows no other shelf: the in-game
 * menu over a program of its own that keeps MP4 playing (SELECT there).
 * The card read and not written: no loose song moved */
void mp4_shelf_alone(app *a)
{
	build_mp4_shelf(a, false, false);
}

/* ---------- the saved library (src/savedlib.h) ---------------------------
 *
 * A start's shelves from the saved library when it has them, and the card
 * read again once the shelf is up (lib_check, from main.c): on my card,
 * 8,844 games on exFAT, the scan was the longest thing before the first
 * frame, 600-700 ms after a cold boot (2026-11-07). What each shelf showed is
 * kept here, one per system in systems.cfg, so the check can tell whether
 * the card is still that. */

#ifndef ZYPEROS_VERSION
#define ZYPEROS_VERSION "dev"
#endif

/* A rebuild for the second card alone (shelves_card2_rebuild) */
static bool g_card2_only;

static struct {
	char     folder[LIB_NAME], exts[LIB_NAME];
	/* The folder systems.cfg names and its EmulationStation names, for the
	 * check to choose the folder again (shelf_folder_choose) */
	char     home[LIB_NAME], es[160];
	char     core[CFG_STR];   /* its core, for es_import (gr_shown_only) */
	uint64_t shown;           /* lib_listing_digest of the listing the shelf showed */
	uint64_t saved;           /* and of the saved file's, when it had one */
	bool     in_file;
	bool     pm;              /* the Ports shelf, listed with PortMaster's entry */
	bool     splore;          /* the PICO-8 shelf, listed with Splore's entry */
} g_shown[CFG_MAX_SYSTEMS];
static int g_nshown;
/* The same of each shelf's sibling folders (src/library.h, "The folders of
 * one shelf"), none for a card with one folder a system. What each one's scan
 * left out is kept here too, for the saved file: the shelf's own list has its
 * own folder's alone. */
typedef struct {
	int       row;            /* its shelf's in g_shown */
	int       sib;            /* game_entry.sib */
	char      folder[LIB_NAME];
	uint64_t  shown, saved;   /* lib_folder_digest */
	int       games;
	bool      in_file;
	game_list left;           /* its `skipped` and `skipped_eg` alone */
} shown_sib;
static shown_sib *g_sibs;
static int g_nsibs;
static int g_saved_extra;     /* the file's shelves for folders no system has */
/* The start's games the file had no added time for (src/savedlib.h): the
 * check after it reads theirs off the card and writes the file again */
static int g_saved_unknown;

static void saved_path(char *out, size_t n)
{
	snprintf(out, n, "%s/saved-library", P_USERDATA);
}

/* ---------- PortMaster's entry on the Ports shelf (src/pminstall.h) -------
 *
 * The Ports shelf lists Roms/Ports/PortMaster.sh whether it is on the card or
 * not, wherever the card's ZyperOS has the installer (the Pixel 2's, whose
 * launch.sh runs ports): the same entry a scan makes of the real one, so the
 * saved library, the card read again after a start, a favorite and the play
 * time are all the same before and after it is installed. Only the A on it
 * differs: the page that installs it, while it is not on the card. */

bool g_pm_offer;

bool pm_can_install(void)
{
	char p[LIB_PATH];
	const char *off = getenv("ZYPEROS_PORTS_UNAVAILABLE");
	if (off && !strcmp(off, "1")) return false;

	snprintf(p, sizeof p, "%s/%s", P_ROOT, PM_INSTALLER);
	return access(p, R_OK) == 0;
}

static bool is_ports(const system_cfg *s)
{
	return !strcmp(s->core, "port");
}

bool pm_on_card(const char *folder)
{
	char p[LIB_PATH];

	snprintf(p, sizeof p, "%s/%s/%s/%s", P_ROMS, folder, PM_FOLDER, PM_PROGRAM);
	if (access(p, R_OK) != 0) return false;
	snprintf(p, sizeof p, "%s/%s/%s", P_ROMS, folder, PM_SCRIPT);
	return access(p, R_OK) == 0;
}

bool pm_runs_ports(const char *folder)
{
	static const char *const HAS[] = { PM_PROGRAM, PM_KEYS };
	char p[LIB_PATH];

	for (size_t i = 0; i < sizeof HAS / sizeof *HAS; i++) {
		snprintf(p, sizeof p, "%s/%s/%s/%s", P_ROMS, folder, PM_FOLDER, HAS[i]);
		if (access(p, R_OK) == 0) return true;
	}
	return false;
}

bool pm_offer_refresh(const app *a)
{
	g_pm_offer = false;
	if (!pm_can_install()) return false;
	/* Ports off the home too: its entry may be on Favorites or Recents */
	for (int i = 0; i < sys_kept(a); i++)
		if (is_ports(&a->sys.systems[i])) {
			g_pm_offer = !pm_on_card(a->sys.systems[i].folder);
			break;
		}
	return g_pm_offer;
}

bool pm_card2_offered(const app *a)
{
	const card2_state *st = card2_now();

	if (!card2_offered() || st->state != CARD2_MOUNTED ||
	    card2_use(db_dev(), st->serial) != CARD2_USE_ON)
		return false;
	for (int i = 0; i < sys_kept(a); i++)
		if (is_ports(&a->sys.systems[i])) return pm_on_card(a->sys.systems[i].folder);
	return false;
}

bool pm_is_offer(const app *a, int sys, const game_entry *g)
{
	return g_pm_offer && g && sys >= 0 && sys < sys_kept(a) &&
	       is_ports(&a->sys.systems[sys]) && !strcasecmp(g->file, PM_SCRIPT);
}

bool pm_is_entry(const app *a, int sys, const game_entry *g)
{
	return g && sys >= 0 && sys < sys_kept(a) && is_ports(&a->sys.systems[sys]) &&
	       !strcasecmp(g->file, PM_SCRIPT);
}

bool pm_cover_path(const app *a, int sys, const game_entry *g, int theme_ix,
                   char *out, size_t n)
{
	if (!pm_is_entry(a, sys, g)) return false;
	snprintf(out, n, "%s/%s", P_ROOT,
	         theme_ix == DS_DARK ? PM_COVER_DARK : PM_COVER_LIGHT);
	return access(out, R_OK) == 0;
}

bool pm_icon_path(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", P_ROOT, PM_ICON);
	return access(out, R_OK) == 0;
}

int pm_shelf_offers(const app *a, int sys)
{
	const sysview *v = &a->view[sys];

	const game_list *gl = sys_games_c(v);

	/* A group's, by each entry's own system: Recents has Splore once it was
	 * opened, and its Games count it no more than the PICO-8 shelf does */
	if (v->owner) {
		int n = 0;

		for (int i = 0; !v->all && i < v->list.count; i++)
			if (splore_is_entry(a, v->owner[i], sv_game(v, i)) ||
			    pm_is_offer(a, v->owner[i], sv_game(v, i)))
				n++;
		return n;
	}
	/* Splore's entry is the PICO-8 shelf's own, never a game */
	if (!strcmp(a->sys.systems[sys].tag, P8_TAG)) return splore_listing_has(gl) ? 1 : 0;
	/* nor the store's on Apps (src/apps_screen.h) */
	if (is_apps(&a->sys.systems[sys])) return apps_shelf_offers(a, sys);
	if (!g_pm_offer || !is_ports(&a->sys.systems[sys])) return 0;
	for (int i = 0; i < gl->count; i++)
		if (!strcasecmp(gl->items[i].file, PM_SCRIPT)) return 1;
	return 0;
}

bool pm_only_offer(const app *a, int sys)
{
	return a->view[sys].list.count == 1 && pm_shelf_offers(a, sys) == 1;
}

/* ---------- Splore's entry on the PICO-8 shelf (src/pico8.h) --------------
 *
 * Wherever the card's ZyperOS has the script that runs your PICO-8 (the
 * Pixel 2's, whose launch.sh runs a shelf's script), the PICO-8 shelf lists
 * Splore first, PICO-8 on the card or not (my pick, 2026-11-19): A
 * opens Splore once your PICO-8 is there, and until then a page that says
 * how to add it. */

static bool splore_here(void)
{
	char p[LIB_PATH];

	snprintf(p, sizeof p, "%s/%s", P_ROOT, P8_SCRIPT);
	return access(p, R_OK) == 0;
}

bool p8_on_card(const system_cfg *s)
{
	return core_ready(s, P8_CORE);
}

bool splore_is_entry(const app *a, int sys, const game_entry *g)
{
	return g && sys >= 0 && sys < a->sys.count && !strcmp(a->sys.systems[sys].tag, P8_TAG) &&
	       splore_file(g->file);
}

bool splore_is_offer(const app *a, int sys, const game_entry *g)
{
	return splore_is_entry(a, sys, g) && !p8_on_card(&a->sys.systems[sys]);
}

bool splore_cover_path(const app *a, int sys, const game_entry *g, int theme_ix,
                       char *out, size_t n)
{
	if (!splore_is_entry(a, sys, g)) return false;
	snprintf(out, n, "%s/%s", P_ROOT, theme_ix == DS_DARK ? P8_COVER_DARK : P8_COVER_LIGHT);
	return access(out, R_OK) == 0;
}

bool own_cover_path(const app *a, int sys, const game_entry *g, int theme_ix,
                    char *out, size_t n)
{
	return pm_cover_path(a, sys, g, theme_ix, out, n) ||
	       splore_cover_path(a, sys, g, theme_ix, out, n);
}

/* ---------- EmulationStation's folders (config/systems.cfg, es lines) ----
 *
 * A system's shelf has one folder as its own: the system's while that has a
 * game, and otherwise the one of its EmulationStation names on the card with
 * the most games, the first listed on a tie. The others with a game are its
 * siblings, whose games join the same shelf (src/folderpick.h). Chosen
 * whenever the card is read - a rescan, and the check after a start that came
 * from the saved library - and kept by home folder (lib_folder_set,
 * lib_sib_set) for every load of systems.cfg after it (shelf_folders_apply).
 * A start from the saved library takes the folders the file has, so it reads
 * nothing more off the card. */

void shelf_folders_apply(systems_cfg *s)
{
	for (int i = 0; s && i < s->count; i++)
		lib_folder_get(s->systems[i].home, s->systems[i].folder, sizeof s->systems[i].folder);
}

/* The choice itself, Roms/'s folders read once for a scan that reads the
 * card and only when a system there has EmulationStation names, is
 * src/folderpick.h's: a second card's games are placed by the same rule.
 * `seen`: each folder read says how far it has got, as lib_scan_listing_seen
 * does, or NULL. */
static void shelf_folder_choose(const char *tag, const char *home, const char *es,
                                const char *exts, const roms_dirs *d,
                                char *folder, size_t fn, game_list *out, sib_lists *sibs,
                                lib_seen_fn seen, void *ctx)
{
	lib_folder_choose_seen(P_ROMS, "scan", "Roms", tag, home, es, exts, d, folder, fn, out, sibs,
	                       NULL, seen, ctx);
}

/* A shelf's siblings as the table every other part asks has them */
static void sibs_note(const char *home, const sib_lists *sibs)
{
	lib_sibs_clear(home);
	for (int i = 0; i < sibs->n; i++) lib_sib_set(home, sibs->of[i].sib, sibs->of[i].folder);
}

void shelf_folders_from_card(systems_cfg *s)
{
	roms_dirs dirs = { 0 };
	game_list l = { 0 };
	sib_lists sibs;

	for (int i = 0; s && i < s->count; i++) {
		system_cfg *sc = &s->systems[i];

		if (!sc->es[0]) continue;
		if (!dirs.read) roms_dirs_read(P_ROMS, &dirs);
		shelf_folder_choose(sc->tag, sc->home, sc->es, sc->exts, &dirs, sc->folder,
		                    sizeof sc->folder, &l, &sibs, NULL, NULL);
		lib_free(&l);
		lib_folder_set(sc->home, sc->folder);
		sibs_note(sc->home, &sibs);
		sib_lists_free(&sibs);
	}
	roms_dirs_free(&dirs);
}

/* What a folder's scan left out, and what the folder takes, so a game that is
 * on the card and not on the shelf has its reason in the log */
static void log_left_out(const char *folder, const char *exts, const game_list *l)
{
	char names[LIB_SKIPS_SHOWN * (LIB_NAME + 4)] = "";
	int k, shown = l->skipped < LIB_SKIPS_SHOWN ? l->skipped : LIB_SKIPS_SHOWN;

	if (!l->skipped) return;
	for (k = 0; k < shown; k++) {
		size_t at = strlen(names);

		snprintf(names + at, sizeof names - at, "%s\"%s\"", k ? ", " : "", l->skipped_eg[k]);
	}
	fprintf(stderr, "scan: %-16s left out %d (it takes %s): %s%s\n", folder, l->skipped,
	        exts[0] ? exts : "anything", names, l->skipped > shown ? ", and more" : "");
}

/* A shelf's siblings joined to its finished list `l`, each titled by its own
 * folder's rows, and noted for the check (g_sibs) as shelf `row`'s. `kept`:
 * they are the saved file's. */
static void sibs_join(const system_cfg *sc, int row, bool kept, sib_lists *sibs, game_list *l)
{
	shown_sib *bigger;

	sibs_note(sc->home, sibs);
	if (!sibs->n) return;
	if ((bigger = realloc(g_sibs, (size_t)(g_nsibs + sibs->n) * sizeof *bigger))) g_sibs = bigger;
	for (int i = 0; i < sibs->n; i++) {
		sib_list *f = &sibs->of[i];

		if (bigger) {
			shown_sib *sh = &g_sibs[g_nsibs++];

			memset(sh, 0, sizeof *sh);
			sh->row = row;
			sh->sib = f->sib;
			snprintf(sh->folder, sizeof sh->folder, "%s", f->folder);
			sh->shown = lib_folder_digest(&f->list, f->sib, f->list.skipped);
			sh->saved = kept ? sh->shown : 0;
			sh->in_file = kept;
			sh->games = f->list.count;
			sh->left.skipped = f->list.skipped;
			memcpy(sh->left.skipped_eg, f->list.skipped_eg, sizeof sh->left.skipped_eg);
		}
		lib_scan_finish(f->folder, &f->list);
		lib_list_join(l, &f->list);
	}
	sib_lists_free(sibs);
}

/* The saved file's rows of the system `sc`, whose listing is `gl`: its own
 * folder's, then its siblings'. `row` its place in g_shown. How many rows
 * there are now. */
static int saved_rows_add(savedlib_row *rows, int n, const system_cfg *sc, int row, const game_list *gl)
{
	rows[n++] = (savedlib_row){ .folder = sc->folder, .exts = sc->exts, .list = gl };
	for (int i = 0; i < g_nsibs; i++)
		if (g_sibs[i].row == row)
			rows[n++] = (savedlib_row){ .folder = g_sibs[i].folder, .exts = sc->exts, .list = gl,
			                            .sib = g_sibs[i].sib, .left = &g_sibs[i].left };
	return n;
}

/* A system's place in g_shown, by the folder it reads as its own; -1 */
static int shown_at(const char *folder)
{
	for (int i = 0; i < g_nshown; i++)
		if (!strcmp(g_shown[i].folder, folder)) return i;
	return -1;
}

int scan_all_from(app *a, saved_lib *saved, bool save)
{
	int from_saved = 0;
	bool pm_installer = pm_can_install();
	bool splore = splore_here();
	roms_dirs dirs = { 0 };

	/* A second card's games joining or leaving read nothing of the system
	 * card: a check of it begun before still counts (shelves_card2_rebuild) */
	if (!g_card2_only) SDL_AtomicIncRef(&g_lib_gen);
	g_nshown = 0;
	free(g_sibs);
	g_sibs = NULL;
	g_nsibs = 0;
	g_saved_unknown = 0;
	for (int i = 0; i < a->sys.count; i++) {
		sysview *v = &a->view[i];
		system_cfg *sc = &a->sys.systems[i];
		bool kept = saved && savedlib_take(saved, sc->folder, sc->exts, &v->list);
		sib_lists sibs = { 0 };
		uint64_t digest;
		int row = -1;

		bool pm = is_ports(sc) && pm_installer;
		bool sp = splore && !strcmp(sc->tag, P8_TAG);

		/* The saved library under one of its EmulationStation names: the
		 * folder the last read of the card chose */
		if (!kept && saved && sc->es[0] &&
		    lib_folder_saved(saved, sc->es, sc->exts, sc->folder, sizeof sc->folder, &v->list)) {
			kept = true;
			lib_folder_set(sc->home, sc->folder);
		}
		if (kept && sc->es[0]) lib_sibs_saved(saved, sc->es, sc->exts, sc->folder, &sibs);
		if (!kept && sc->es[0]) {
			if (!dirs.read) roms_dirs_read(P_ROMS, &dirs);
			shelf_folder_choose(sc->tag, sc->home, sc->es, sc->exts, &dirs,
			                    sc->folder, sizeof sc->folder, &v->list, &sibs, NULL, NULL);
			lib_folder_set(sc->home, sc->folder);
		} else if (!kept) {
			lib_scan_listing(P_ROMS, sc->folder, sc->exts, &v->list);
		}
		/* The file's games with no added time yet, before the entries
		 * that are no games of the card (PortMaster's, Splore's) */
		if (kept)
			for (int k = 0; k < v->list.count; k++)
				g_saved_unknown += !sv_game(v, k)->card &&
				                   sv_game(v, k)->added == LIB_ADDED_UNKNOWN;
		for (int f = 0; kept && f < sibs.n; f++)
			for (int k = 0; k < sibs.of[f].list.count; k++)
				g_saved_unknown += sibs.of[f].list.items[k].added == LIB_ADDED_UNKNOWN;
		if (pm) pm_listing_add(&v->list);
		if (sp) splore_listing_add(&v->list);
		digest = lib_listing_digest(&v->list);
		if (g_nshown < CFG_MAX_SYSTEMS) {
			snprintf(g_shown[g_nshown].folder, sizeof g_shown[0].folder, "%s", sc->folder);
			snprintf(g_shown[g_nshown].exts, sizeof g_shown[0].exts, "%s", sc->exts);
			snprintf(g_shown[g_nshown].home, sizeof g_shown[0].home, "%s", sc->home);
			snprintf(g_shown[g_nshown].es, sizeof g_shown[0].es, "%s", sc->es);
			snprintf(g_shown[g_nshown].core, sizeof g_shown[0].core, "%s", sc->core);
			g_shown[g_nshown].shown = digest;
			g_shown[g_nshown].saved = kept ? digest : 0;
			g_shown[g_nshown].in_file = kept;
			g_shown[g_nshown].pm = pm;
			g_shown[g_nshown].splore = sp;
			row = g_nshown++;
		}
		from_saved += kept;
		lib_scan_finish(sc->folder, &v->list);
		/* Its sibling folders' games, as one shelf with its own folder's */
		if (sc->es[0]) sibs_join(sc, row, kept, &sibs, &v->list);
		/* A second card's games of the system, after its own, as one shelf:
		 * the digests above are the system card's alone */
		card2_shelf_join(sc, &v->list);
		shelf_dirs_init(v);
	}
	roms_dirs_free(&dirs);
	g_saved_extra = saved ? savedlib_untaken(saved) : 0;
	/* Read off the card (a rescan): the file is this now */
	if (save) {
		savedlib_row *rows = calloc((size_t)(CFG_MAX_SYSTEMS + g_nsibs), sizeof *rows);
		char path[LIB_PATH];
		saved_lib old;
		bool had;
		int n = 0;

		/* The added times the file had, kept for the games still there:
		 * a listing read off the card has none (src/savedlib.h) */
		saved_path(path, sizeof path);
		had = savedlib_load(path, ZYPEROS_VERSION, &old);
		/* each shelf in g_shown's place, as the loop above filled it */
		for (int i = 0; rows && i < a->sys.count && i < g_nshown; i++) {
			int first = n;

			n = saved_rows_add(rows, n, &a->sys.systems[i], i, sys_games(&a->view[i]));
			for (int k = first; had && k < n; k++)
				savedlib_fill_added(&old, rows[k].folder, rows[k].exts, rows[k].sib,
				                    sys_games(&a->view[i]));
		}
		if (had) savedlib_free(&old);
		if (g_save_lock) SDL_LockMutex(g_save_lock);
		if (!rows || !savedlib_write(path, ZYPEROS_VERSION, rows, n))
			fprintf(stderr, "saved library: could not write %s\n", path);
		if (g_save_lock) SDL_UnlockMutex(g_save_lock);
		free(rows);
	}
	for (int i = 0; i < a->sys.count; i++) {
		sysview *v = &a->view[i];
		const game_list *gl = sys_games(v);

		if (v->list.count > 0) {
			v->tex = calloc((size_t)v->list.count, sizeof *v->tex);
			v->tw = calloc((size_t)v->list.count, sizeof *v->tw);
			v->th = calloc((size_t)v->list.count, sizeof *v->th);
			v->cb = calloc((size_t)v->list.count, sizeof *v->cb);
			/* A count with no array behind it would be dereferenced on the
			 * next frame. An empty shelf is the honest answer. */
			if (!v->tex || !v->tw || !v->th || !v->cb) {
				free(v->tex); free(v->tw); free(v->th); free(v->cb);
				v->tex = NULL; v->tw = NULL; v->th = NULL; v->cb = NULL;
				lib_free(&v->list);
				shelf_dirs_free(v);
				gl = &v->list;
			}
		}
		if (v->all)
			fprintf(stderr, "scan: %-16s %d game%s, %d folder%s at the top\n",
			        a->sys.systems[i].folder, gl->count, gl->count == 1 ? "" : "s",
			        v->nfold, v->nfold == 1 ? "" : "s");
		else
			fprintf(stderr, "scan: %-16s %d game%s\n", a->sys.systems[i].folder,
			        gl->count, gl->count == 1 ? "" : "s");
		log_left_out(a->sys.systems[i].folder, a->sys.systems[i].exts, gl);
		for (int k = 0; k < g_nsibs; k++) {
			if (g_sibs[k].row != i) continue;
			fprintf(stderr, "scan: %-16s %d game%s of them, a folder of %s too\n", g_sibs[k].folder,
			        g_sibs[k].games, g_sibs[k].games == 1 ? "" : "s", a->sys.systems[i].name);
			log_left_out(g_sibs[k].folder, a->sys.systems[i].exts, &g_sibs[k].left);
		}
	}
	hide_empty_systems(a);
	/* Before the groups: Recents resolves an app played on this shelf */
	build_apps_shelf(a);
	build_favorites_shelf(a);
	build_recents_shelf(a);
	/* The lists read again at each scan: a list copied onto the card, or
	 * written by hand, shows after a rescan as a game does */
	coll_load(P_CARD);
	build_collections_shelf(a);
	/* After the other groups (DESIGN.md 11.88) */
	build_allgames_shelf(a);
	/* Before show_off_systems: a Ports shelf with PortMaster's entry alone
	 * is no game (no_games, pm_only_offer) */
	pm_offer_refresh(a);
	show_off_systems(a);
	build_mp4_shelf(a, true, saved != NULL);
	build_shots_shelf(a);
	build_add_shelf(a);
	return from_saved;
}

void scan_all_start(app *a, bool use_saved)
{
	saved_lib saved;
	char path[LIB_PATH];
	bool have = false;

	if (use_saved) {
		saved_path(path, sizeof path);
		have = savedlib_load(path, ZYPEROS_VERSION, &saved);
		if (!have) fprintf(stderr, "saved library: none to use, the card read\n");
	}
	if (have) {
		int systems = a->sys.count, n = scan_all_from(a, &saved, false);

		fprintf(stderr, "saved library: %d of %d shelves from it, the rest read off the card\n",
		        n, systems);
		savedlib_free(&saved);
	} else {
		scan_all_from(a, NULL, false);
	}
}

struct lib_check {
	int         gen;
	int         n;                /* the shelves */
	/* What it read: each shelf's own folder in its place, 0 to n - 1, then
	 * the siblings of them all, side[i] saying whose fresh[n + i] is */
	saved_shelf *fresh;
	int         nfresh;
	struct check_side { int row, sib; } *side;
	/* The siblings the shelves showed (g_sibs) */
	shown_sib   *sibs;
	int         nsibs;
	uint64_t    shown[CFG_MAX_SYSTEMS], saved[CFG_MAX_SYSTEMS];
	bool        in_file[CFG_MAX_SYSTEMS];
	bool        pm[CFG_MAX_SYSTEMS], splore[CFG_MAX_SYSTEMS];
	/* Each shelf's folder systems.cfg names and its EmulationStation names,
	 * and whether the check chose another folder than the one shown */
	char        home[CFG_MAX_SYSTEMS][LIB_NAME], es[CFG_MAX_SYSTEMS][160];
	char        core[CFG_MAX_SYSTEMS][CFG_STR];
	bool        moved[CFG_MAX_SYSTEMS];
	/* The folder each shelf showed, before the check chose again, and
	 * whether what it read there differs from what the shelf shows */
	char        was[CFG_MAX_SYSTEMS][LIB_NAME];
	bool        differs[CFG_MAX_SYSTEMS];
	/* What lib_check_import wrote of each folder's gamelist.xml, as fresh */
	es_import_list *got;
	bool        rewrite;          /* the file is not the card, or there is none */
	char        changed[96];      /* the folders the shelves are behind on, for the log */
	bool        behind;           /* and whether there are any */
	unsigned    ms;
	/* Videos/ as it is now, and as the shelf shows it */
	ml_videos   videos, vshown;
	bool        vdiffers;
	/* The games it has found so far, for the home to count with while it
	 * reads (lib_check_found): the folders read whole (`done`, this
	 * thread's alone) and the one it is reading, as far as it has got */
	int         done;
	atomic_int  found;
};

lib_check *lib_check_begin(void)
{
	lib_check *c;

	if (g_nshown <= 0 || !(c = calloc(1, sizeof *c))) return NULL;
	if (!(c->fresh = calloc((size_t)g_nshown, sizeof *c->fresh)) ||
	    (g_nsibs && !(c->sibs = malloc((size_t)g_nsibs * sizeof *c->sibs)))) {
		free(c->fresh);
		free(c->sibs);
		free(c);
		return NULL;
	}
	if (g_nsibs) memcpy(c->sibs, g_sibs, (size_t)g_nsibs * sizeof *c->sibs);
	c->nsibs = g_nsibs;
	if (!g_save_lock) g_save_lock = SDL_CreateMutex();
	c->gen = SDL_AtomicGet(&g_lib_gen);
	c->n = c->nfresh = g_nshown;
	c->rewrite = g_saved_extra > 0 || g_saved_unknown > 0;
	_Static_assert(sizeof c->fresh[0].folder == sizeof g_shown[0].folder &&
	               sizeof c->fresh[0].exts == sizeof g_shown[0].exts, "the same fields");
	for (int k = 0; k < c->n; k++) {
		memcpy(c->fresh[k].folder, g_shown[k].folder, sizeof c->fresh[k].folder);
		memcpy(c->was[k], g_shown[k].folder, sizeof c->was[k]);
		memcpy(c->fresh[k].exts, g_shown[k].exts, sizeof c->fresh[k].exts);
		c->shown[k] = g_shown[k].shown;
		c->saved[k] = g_shown[k].saved;
		c->in_file[k] = g_shown[k].in_file;
		c->pm[k] = g_shown[k].pm;
		c->splore[k] = g_shown[k].splore;
		memcpy(c->home[k], g_shown[k].home, sizeof c->home[k]);
		memcpy(c->es[k], g_shown[k].es, sizeof c->es[k]);
		memcpy(c->core[k], g_shown[k].core, sizeof c->core[k]);
	}
	ml_videos_copy(&g_videos, &c->vshown);
	atomic_init(&c->found, 0);
	return c;
}

/* A folder's read, as far as it has got: the games of the folders before
 * it and this one's so far */
static void check_seen(int games, void *ctx)
{
	lib_check *c = ctx;

	atomic_store_explicit(&c->found, c->done + games, memory_order_relaxed);
}

int lib_check_found(lib_check *c)
{
	return c ? atomic_load_explicit(&c->found, memory_order_relaxed) : 0;
}

/* A folder the shelves are behind on, for the log */
static void check_behind(lib_check *c, int k, const char *folder)
{
	size_t at = strlen(c->changed);

	c->differs[k] = true;
	if (at + strlen(folder) + 3 < sizeof c->changed)
		snprintf(c->changed + at, sizeof c->changed - at, "%s%s", at ? ", " : "", folder);
	c->behind = true;
}

/* Shelf `k`'s siblings as just read, held against the ones it showed and the
 * file's: a game in one of them, one that came or one that went is a change
 * as one in the shelf's own folder is. Their listings are kept after every
 * shelf's own (`fresh`). */
static void check_sibs(lib_check *c, int k, sib_lists *sibs)
{
	for (int s = 0; s < c->nsibs; s++) {
		bool there = false;

		if (c->sibs[s].row != k) continue;
		for (int i = 0; i < sibs->n && !there; i++) there = sibs->of[i].sib == c->sibs[s].sib;
		if (there) continue;
		c->rewrite = true;
		/* one whose last game the launcher deleted itself is no news */
		if (c->sibs[s].games > 0) check_behind(c, k, c->sibs[s].folder);
	}
	for (int i = 0; i < sibs->n; i++) {
		sib_list *f = &sibs->of[i];
		uint64_t d = lib_folder_digest(&f->list, f->sib, f->list.skipped);
		const shown_sib *was = NULL;
		saved_shelf *fresh;
		struct check_side *side;

		c->done += f->list.count;
		for (int s = 0; s < c->nsibs && !was; s++)
			if (c->sibs[s].row == k && c->sibs[s].sib == f->sib) was = &c->sibs[s];
		if (!was || !was->in_file || d != was->saved || strcmp(was->folder, f->folder)) c->rewrite = true;
		if (was ? d != was->shown || strcmp(was->folder, f->folder) : f->list.count > 0)
			check_behind(c, k, f->folder);
		if ((fresh = realloc(c->fresh, (size_t)(c->nfresh + 1) * sizeof *fresh))) c->fresh = fresh;
		if ((side = realloc(c->side, (size_t)(c->nfresh - c->n + 1) * sizeof *side))) c->side = side;
		if (!fresh || !side) continue;          /* sib_lists_free has its games */
		fresh = &c->fresh[c->nfresh];
		memset(fresh, 0, sizeof *fresh);
		snprintf(fresh->folder, sizeof fresh->folder, "%s", f->folder);
		memcpy(fresh->exts, c->fresh[k].exts, sizeof fresh->exts);
		fresh->list = f->list;
		memset(&f->list, 0, sizeof f->list);
		c->side[c->nfresh++ - c->n] = (struct check_side){ k, f->sib };
	}
	atomic_store_explicit(&c->found, c->done, memory_order_relaxed);
	sib_lists_free(sibs);
}

/* Videos/, which a start does not read before its first frame */
static void check_videos(lib_check *c)
{
	unsigned t0 = plat_now_ms();
	size_t at = strlen(c->changed);

	ml_videos_read(P_CARD, &c->videos);
	c->vdiffers = !ml_videos_same(&c->videos, &c->vshown);
	fprintf(stderr, "videos: Videos/ read after the first frame in %u ms, %d videos, %s\n", plat_now_ms() - t0,
	        c->videos.n, c->vdiffers ? "not what the shelf shows" : "as the shelf shows them");
	if (!c->vdiffers) return;
	c->behind = true;
	if (at + sizeof ", Videos" < sizeof c->changed)
		snprintf(c->changed + at, sizeof c->changed - at, "%sVideos", at ? ", " : "");
	SDL_LockMutex(g_save_lock);
	/* Not over a rescan's */
	if (SDL_AtomicGet(&g_lib_gen) == c->gen) videos_save(&c->videos);
	SDL_UnlockMutex(g_save_lock);
}

void lib_check_run(lib_check *c)
{
	unsigned t0 = plat_now_ms();
	char path[LIB_PATH];
	roms_dirs dirs = { 0 };

	for (int k = 0; k < c->n; k++) {
		sib_lists sibs = { 0 };
		uint64_t d;

		if (c->es[k][0]) {
			char was[LIB_NAME];

			/* The folder chosen again, from the card as it is now: an
			 * EmulationStation folder copied on since the saved library
			 * was written, or ZyperOS's own given games */
			if (!dirs.read) roms_dirs_read(P_ROMS, &dirs);
			snprintf(was, sizeof was, "%s", c->fresh[k].folder);
			shelf_folder_choose(c->home[k], c->home[k], c->es[k], c->fresh[k].exts, &dirs,
			                    c->fresh[k].folder, sizeof c->fresh[k].folder,
			                    &c->fresh[k].list, &sibs, check_seen, c);
			c->moved[k] = strcmp(was, c->fresh[k].folder) != 0;
			if (c->moved[k]) c->rewrite = true;
		} else {
			lib_scan_listing_seen(P_ROMS, c->fresh[k].folder, c->fresh[k].exts,
			                      &c->fresh[k].list, check_seen, c);
		}
		/* The folder's games as its listing has them, before the entries
		 * that are not games (PortMaster's, Splore's) */
		c->done += c->fresh[k].list.count;
		atomic_store_explicit(&c->found, c->done, memory_order_relaxed);
		if (c->pm[k]) pm_listing_add(&c->fresh[k].list);
		if (c->splore[k]) splore_listing_add(&c->fresh[k].list);
		d = lib_listing_digest(&c->fresh[k].list);
		if (!c->in_file[k] || d != c->saved[k]) c->rewrite = true;
		if (d != c->shown[k] || c->moved[k]) check_behind(c, k, c->fresh[k].folder);
		if (c->es[k][0]) check_sibs(c, k, &sibs);
	}
	check_videos(c);
	c->got = calloc((size_t)c->nfresh, sizeof *c->got);
	if (c->rewrite) {
		savedlib_row *rows = calloc((size_t)c->nfresh, sizeof *rows);
		saved_lib old;
		bool had;

		/* Each game's added time (src/savedlib.h): the file's where it had
		 * one, read off the card for the rest - every game once, after the
		 * update that brought the field, then the new ones alone. Here,
		 * behind the home, so no start has to before its first frame. */
		saved_path(path, sizeof path);
		had = savedlib_load(path, ZYPEROS_VERSION, &old);
		for (int k = 0; rows && k < c->nfresh; k++) {
			game_list *l = &c->fresh[k].list;
			int sib = k < c->n ? 0 : c->side[k - c->n].sib;

			if (had) savedlib_fill_added(&old, c->fresh[k].folder, c->fresh[k].exts, sib, l);
			for (int i = 0; i < l->count; i++)
				if (l->items[i].added == LIB_ADDED_UNKNOWN)
					l->items[i].added = lib_added(P_ROMS, c->fresh[k].folder,
					                              l->items[i].file, l->items[i].dir);
			rows[k] = (savedlib_row){ .folder = c->fresh[k].folder, .exts = c->fresh[k].exts,
			                          .list = l, .sib = sib };
		}
		if (had) savedlib_free(&old);
		SDL_LockMutex(g_save_lock);
		/* Not over a rescan's: the card may have changed since this read it */
		if (SDL_AtomicGet(&g_lib_gen) == c->gen &&
		    (!rows || !savedlib_write(path, ZYPEROS_VERSION, rows, c->nfresh)))
			fprintf(stderr, "saved library: could not write %s\n", path);
		SDL_UnlockMutex(g_save_lock);
		free(rows);
	}
	roms_dirs_free(&dirs);
	c->ms = plat_now_ms() - t0;
}


/* Read the card again and rebuild every shelf, for when something outside the
 * launcher has changed what is on it - which today means Wi-Fi File Transfer.
 *
 * Drop and rebuild rather than patch, on the same reasoning
 * drop_favorites_shelf gives: the cases are "a game appeared", "a game went",
 * "a system that was empty now has games", "a system emptied", and "the shelf
 * you are standing on is one of those". Patching five cases correctly is
 * harder than doing the whole thing again, and the whole thing is three
 * directory reads.
 *
 * The config is re-read because hide_empty_systems does not hide, it COMPACTS:
 * a system with no games is removed from systems[] and its entry overwritten.
 * Uploading the first ROM for a system is precisely what this feature is for,
 * so without the reload that system could never come back. */
bool g_order_release;

void system_order_load(void)
{
	char v[16];

	db_get_str(db_dev(), "systems.order", v, sizeof v, "az");
	g_order_release = !strcmp(v, "release");
}

/* MENU > Display > Game Names (DESIGN.md 11.71): "file" for File Name,
 * anything else Short, as it ships. Before the scan, which titles the games
 * by it (src/library.h, lib_names_set). */
void game_names_load(void)
{
	char v[16];

	db_get_str(db_dev(), GAME_NAMES_KEY, v, sizeof v, "short");
	lib_names_set(!strcmp(v, "file"));
}

void system_order_apply(systems_cfg *s)
{
	if (!g_order_release) cfg_sort_systems(s);
}

/* The game a rebuild keeps the place on, when its caller took the listings
 * out of the shelves first (shelves_card2_rebuild) */
static const char *g_keep_file;

/* Every shelf built again: rescan_all's, from the card, and lib_check's,
 * from the listings it read (`pre`). `keep_place` keeps the cursor on the
 * game it was on, which a check asks for: it comes by itself, a moment
 * after the shelf is up, and nobody asked for the list to start over. */
static void rebuild(app *a, saved_lib *pre, bool keep_place)
{
	char tag[sizeof a->sys.systems[0].tag];
	char path[CFG_STR * 2], file[LIB_PATH] = "", dir[LIB_PATH] = "", own[sizeof a->sys.systems[0].tag] = "";
	int i;

	/* Indices move when a system appears or empties, so the tag is the only
	 * handle on "where the player was" that survives the rebuild. */
	snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
	/* The folder of it the shelf showed, which a rescan keeps: a game copied
	 * into it shows where it went */
	if (a->sys.count > 0) snprintf(dir, sizeof dir, "%s", a->view[a->sys_cursor].dir);
	if (keep_place && g_keep_file) {
		snprintf(file, sizeof file, "%s", g_keep_file);
	} else if (keep_place && a->sys.count > 0) {
		const sysview *v = &a->view[a->sys_cursor];

		if (v->cursor >= 0 && v->cursor < v->list.count)
			snprintf(file, sizeof file, "%s", sv_game(v, v->cursor)->file);
		/* A group can have one file name from two systems: whose this is */
		if (file[0] && v->owner && !sv_game(v, v->cursor)->folder)
			snprintf(own, sizeof own, "%s", a->sys.systems[v->owner[v->cursor]].tag);
	}

	/* First, and on their own: their lists and owner maps are this file's
	 * allocations rather than lib_scan's, and their textures are their own. */
	drop_allgames_shelf(a);
	drop_shots_shelf(a);
	drop_collections_shelf(a);
	drop_recents_shelf(a);
	drop_favorites_shelf(a);

	/* The home's pictures stay: each is its system's art by its key, which
	 * no rebuild changes. Let go, the home drew its frames with no art, a
	 * dash for each system and "No artwork" for the one in focus, until
	 * the art workers had them again: under the row making room for the
	 * systems a start's read brought (home_arrive), and after every rescan */
	free_shelf_textures(a);
	/* The systems off the home with the rest: hide_empty_systems sets them
	 * aside again */
	for (i = 0; i < sys_kept(a); i++) {
		free(a->view[i].tex); free(a->view[i].tw); free(a->view[i].th);
		free(a->view[i].cb);
		free(a->view[i].album);                         /* MP4's, else NULL */
		lib_free(&a->view[i].list);
		shelf_dirs_free(&a->view[i]);
		memset(&a->view[i], 0, sizeof a->view[i]);
	}
	a->parked = 0;

	/* menu_shelf_width measures every row of every system's menu once and
	 * caches it. The set of systems is exactly what it measured across, so a
	 * rescan invalidates it - and the case that shows is a card that booted
	 * empty: with no systems there are no game-menu rows to measure, the
	 * panel is sized for the ZyperOS menu alone, and the first system to
	 * arrive gets "Integer tall" cut off inside a frame measured before it
	 * existed. */
	a->menu_w = 0;

	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	if (cfg_load_systems(path, &a->sys)) shelf_folders_apply(&a->sys);
	else {
		/* The card was readable a moment ago, so this is a card that has gone
		 * away underneath us. An empty shelf is the honest picture. */
		fprintf(stderr, "rescan: no usable %s\n", path);
		a->sys.count = 0;
		a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
		return;
	}
	system_order_apply(&a->sys);
	portzip_due();

	/* A rescan read the card, so the saved library is that now; a check's
	 * listings are the file already (lib_check_run) */
	scan_all_from(a, pre, !pre);
	display_load(a);     /* indexes by tag, so it is safe to run again */
	p8_take_now();       /* a PICO-8 zip copied since: Rescan takes it */
	core_load(a);
	sort_load(a);
	view_load(a);
	sort_all(a);

	a->sys_cursor = 0;
	for (i = 0; i < a->sys.count; i++)
		if (strcmp(a->sys.systems[i].tag, tag) == 0) { a->sys_cursor = i; break; }

	/* Whether the caller can stay where it was.
	 *
	 * Rescanning from inside a system's game list should leave you in that
	 * list looking at the new games, so the screen is not forced here. But the
	 * shelf being stood on can have emptied and gone - deleting the last ROM
	 * for a system over the network is the ordinary way - and then there is no
	 * list to stay in. Same rule refresh_favorites_shelf follows when the last
	 * favorite goes. */
	if (i >= a->sys.count || !a->sys.count) a->screen = SCREEN_SYSTEMS;

	if (a->sys.count) {
		sysview *v = &a->view[a->sys_cursor];
		int at = 0;

		/* Into the folder again, or as near it as is still there; on
		 * Collections, into the collection (src/collect.h) */
		if (dir[0] && (v->all || a->sys_cursor == shelf_coll_at(a)) && i < a->sys.count)
			shelf_open_dir(a, a->sys_cursor, dir, NULL);
		for (int k = 0; file[0] && k < v->list.count; k++)
			if (!strcmp(sv_game(v, k)->file, file) &&
			    (!own[0] || !v->owner || !strcmp(a->sys.systems[v->owner[k]].tag, own))) { at = k; break; }
		a->tint = a->sys.systems[a->sys_cursor].accent;
		/* The rebuilt view starts at zero, or on the kept game, and its
		 * coverflow has to agree, or the shelf animates from wherever the
		 * old one happened to be. */
		v->cursor = at;
		cf_reset(&v->cf, at);
		if (keep_place) games_reset(&v->row, at, v->list.count, plat_now_ms());
	}
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
}

/* Every shelf built again from the saved library, keeping the place: what
 * MENU > Display > Home Systems asks when it closes on a change. No read of
 * the card for a shelf the file has (a system turned on again comes from
 * it); the card for one it has not. */
void shelves_reload(app *a)
{
	saved_lib saved;
	char path[LIB_PATH];

	saved_path(path, sizeof path);
	if (savedlib_load(path, ZYPEROS_VERSION, &saved)) {
		rebuild(a, &saved, true);
		savedlib_free(&saved);
	} else {
		rebuild(a, NULL, true);
	}
}

/* The system card's games the shelves show, taken out of them as
 * listings for rebuild: the views are freed right after, and nothing was
 * read. A second card's games are left out (they join from its listing);
 * the groups' copies and MP4's albums are not a system's. */
static bool pre_from_views(app *a, saved_lib *pre)
{
	int n = sys_kept(a);

	pre->count = 0;
	if (!(pre->shelves = calloc((size_t)(n > 0 ? n : 1) + (size_t)g_nsibs, sizeof *pre->shelves))) return false;
	for (int i = 0; i < n; i++) {
		sysview *v = &a->view[i];
		const system_cfg *sc = &a->sys.systems[i];
		game_list *gl = sys_games(v);
		saved_shelf *sh;
		int keep = 0, row = shown_at(sc->folder);

		if (v->owner || v->album || is_mp4(sc) || !sc->folder[0]) continue;
		sh = &pre->shelves[pre->count++];
		snprintf(sh->folder, sizeof sh->folder, "%s", sc->folder);
		snprintf(sh->exts, sizeof sh->exts, "%s", sc->exts);
		sh->list = *gl;
		memset(gl, 0, sizeof *gl);
		if (gl == &v->list) v->cursor = 0;
		/* Its siblings' each a listing of its own again, as the saved
		 * library's file has them */
		for (int s = 0; row >= 0 && s < g_nsibs; s++) {
			saved_shelf *more = &pre->shelves[pre->count];
			int count = 0;

			if (g_sibs[s].row != row) continue;
			for (int k = 0; k < sh->list.count; k++)
				count += !sh->list.items[k].card && sh->list.items[k].sib == g_sibs[s].sib;
			more->list = g_sibs[s].left;
			more->list.scanned = true;
			if (count && !(more->list.items = calloc((size_t)count, sizeof *more->list.items))) {
				memset(more, 0, sizeof *more);
				continue;
			}
			snprintf(more->folder, sizeof more->folder, "%s", g_sibs[s].folder);
			memcpy(more->exts, sh->exts, sizeof more->exts);
			for (int k = 0; k < sh->list.count; k++)
				if (!sh->list.items[k].card && sh->list.items[k].sib == g_sibs[s].sib)
					more->list.items[more->list.count++] = sh->list.items[k];
			pre->count++;
		}
		for (int k = 0; k < sh->list.count; k++)
			if (!sh->list.items[k].card && !sh->list.items[k].sib)
				sh->list.items[keep++] = sh->list.items[k];
		sh->list.count = keep;
	}
	return true;
}

void shelves_card2_rebuild(app *a)
{
	static struct shown_keep { char b[sizeof g_shown]; } shown;
	int nshown = g_nshown, extra = g_saved_extra, nsibs = g_nsibs;
	shown_sib *sibs = NULL;
	saved_lib pre;
	char tag[sizeof a->sys.systems[0].tag] = "", file[LIB_PATH] = "";
	unsigned t0 = plat_now_ms();

	/* The place, by the game: rebuild keeps the file on the shelf stood on,
	 * and the listings are taken out of the views before it looks */
	if (a->sys.count > 0) {
		const sysview *v = &a->view[a->sys_cursor];

		snprintf(tag, sizeof tag, "%s", a->sys.systems[a->sys_cursor].tag);
		if (v->cursor >= 0 && v->cursor < v->list.count)
			snprintf(file, sizeof file, "%s", sv_game(v, v->cursor)->file);
	}
	memcpy(shown.b, g_shown, sizeof g_shown);
	if (nsibs && (sibs = malloc((size_t)nsibs * sizeof *sibs)))
		memcpy(sibs, g_sibs, (size_t)nsibs * sizeof *sibs);
	g_card2_only = true;
	if (pre_from_views(a, &pre)) {
		g_keep_file = file;
		rebuild(a, &pre, true);
		g_keep_file = NULL;
		savedlib_free(&pre);
	} else {
		/* No memory for the list of listings: the card read again */
		rebuild(a, NULL, true);
	}
	g_card2_only = false;
	/* What each shelf showed of the system card is what it showed */
	memcpy(g_shown, shown.b, sizeof g_shown);
	g_nshown = nshown;
	g_saved_extra = extra;
	if (sibs) {
		free(g_sibs);
		g_sibs = sibs;
		g_nsibs = nsibs;
	}
	fprintf(stderr, "card2: the shelves built again in %u ms, still on %s %s\n", plat_now_ms() - t0,
	        tag, file);
}

void rescan_all(app *a)
{
	/* The card read again: EmulationStation's indexes with it, and the
	 * menu music's folders on the player's own thread */
	wdog_hold("the shelves read again");     /* a whole card's read (wdog.h) */
	es_forget();
	rebuild(a, NULL, false);
	/* ...and the second card's, when it is in and used */
	card2_shelf_reread();
	bgm_rescan();
	wdog_release();
}

/* The saved library as the shelves are now, after a change the launcher
 * made itself and so knows without reading the card: the folder's digest
 * for the check, and the file for the next start (src/savedlib.h) */
static void saved_follow(app *a, const char *folder)
{
	savedlib_row *rows = calloc((size_t)(CFG_MAX_SYSTEMS + g_nsibs), sizeof *rows);
	char path[LIB_PATH];
	int i, n = 0;

	for (i = 0; i < g_nshown; i++) {
		const game_list *gl = NULL;
		int k;

		if (strcmp(g_shown[i].folder, folder)) continue;
		for (k = 0; k < sys_kept(a); k++)
			if (!a->view[k].owner && !strcmp(a->sys.systems[k].folder, folder))
				gl = sys_games(&a->view[k]);
		g_shown[i].shown = g_shown[i].saved = gl ? lib_listing_digest(gl) : 0;
		/* and its siblings', whichever folder the game was in */
		for (int s = 0; gl && s < g_nsibs; s++) {
			shown_sib *sh = &g_sibs[s];

			if (sh->row != i) continue;
			sh->shown = sh->saved = lib_folder_digest(gl, sh->sib, sh->left.skipped);
			sh->games = 0;
			for (k = 0; k < gl->count; k++)
				sh->games += !gl->items[k].card && gl->items[k].sib == sh->sib;
		}
	}
	/* The systems off the home too: the file is every system's */
	for (i = 0; rows && i < sys_kept(a) && i < CFG_MAX_SYSTEMS; i++) {
		const system_cfg *sc = &a->sys.systems[i];

		if (a->view[i].owner || !strcmp(sc->tag, MP4_TAG) || !sc->folder[0]) continue;
		n = saved_rows_add(rows, n, sc, shown_at(sc->folder), sys_games(&a->view[i]));
	}
	saved_path(path, sizeof path);
	if (g_save_lock) SDL_LockMutex(g_save_lock);
	if (!rows || !savedlib_write(path, ZYPEROS_VERSION, rows, n))
		fprintf(stderr, "saved library: could not write %s\n", path);
	if (g_save_lock) SDL_UnlockMutex(g_save_lock);
	free(rows);
}

/* One shelf's system taken off the home, or one of the systems off it
 * (app.parked): its arrays freed, the rest moved down, as
 * hide_empty_systems compacts them */
static void drop_system(app *a, int si)
{
	sysview *v = &a->view[si];
	int i, end = sys_kept(a);

	free(v->tex); free(v->tw); free(v->th); free(v->cb);
	free(v->album);
	lib_free(&v->list);
	shelf_dirs_free(v);
	for (i = si; i + 1 < end; i++) {
		a->sys.systems[i] = a->sys.systems[i + 1];
		a->view[i] = a->view[i + 1];
	}
	if (si < a->sys.count) a->sys.count--;
	else a->parked--;
	memset(&a->sys.systems[end - 1], 0, sizeof a->sys.systems[0]);
	memset(&a->view[end - 1], 0, sizeof a->view[0]);
}

/* A game deleted from the card (src/gamedel.h, DESIGN.md 11.31): off its own
 * shelf and off Favorites, in place, with no read of the card. The shelf
 * stood on keeps its place and its cursor goes to the next game, or the one
 * before at the end (gd_cursor_after); a shelf left empty goes, as an empty
 * system always has (hide_empty_systems), and the home is shown on the
 * system that took its place - or, with no games left on the card, the empty
 * home. Favorites keeps the game its cursor was on.
 *
 * In place rather than rescan_all, which is a read of every console's folder
 * for one file the launcher itself just deleted: on my card, 8,844 games on
 * exFAT, that is most of a second (lib_scan_listing). */
void shelf_drop_game(app *a, const char *tag, const char *file)
{
	char stand[sizeof a->sys.systems[0].tag], folder[CFG_STR] = "";
	group_keep fav, rec, all;
	coll_keep col;
	int was_sys, si, k, i;
	bool dropped_card = false;

	if (a->sys.count <= 0) return;
	snprintf(stand, sizeof stand, "%s", a->sys.systems[a->sys_cursor].tag);
	was_sys = a->sys_cursor;
	/* Every index from here on can name another game */
	free_all_textures(a);
	SDL_AtomicIncRef(&g_lib_gen);       /* a check that read the card before is moot */

	group_note(a, HOMESYS_FAV, &fav);
	group_note(a, HOMESYS_RECENT, &rec);
	group_note(a, HOMESYS_ALL, &all);
	coll_note(a, &col);
	/* All Games' places are in the games about to move: gone first */
	drop_allgames_shelf(a);
	drop_shots_shelf(a);
	drop_collections_shelf(a);
	drop_recents_shelf(a);
	drop_favorites_shelf(a);

	/* Its own system, on the home or off it (a game of one turned off is
	 * deleted from Favorites or Recents) */
	for (si = 0; si < sys_kept(a); si++)
		if (!strcmp(a->sys.systems[si].tag, tag)) break;
	if (si < sys_kept(a) && a->view[si].all &&
	    (k = lib_find_entry(a->view[si].all, NULL, 0, file)) >= 0) {
		/* A shelf with folders: off every game of the system, and the
		 * folder shown made again, its cursor on the entry that took the
		 * game's place, or up a folder when that one emptied */
		sysview *v = &a->view[si];
		game_list *all = v->all;
		int at = v->cursor;

		snprintf(folder, sizeof folder, "%s", a->sys.systems[si].folder);
		/* A second card's: its listing in the library follows */
		dropped_card = all->items[k].card;
		if (dropped_card) card2_shelf_forget(tag, file);
		memmove(&all->items[k], &all->items[k + 1],
		        (size_t)(all->count - k - 1) * sizeof *all->items);
		all->count--;
		/* The one it was told apart from goes back to its name */
		lib_titles_apart(all);
		shelf_show_dir(v, v->dir);
		sort_shelf(a, si);
		v->cursor = at < v->list.count ? at : v->list.count > 0 ? v->list.count - 1 : 0;
		fprintf(stderr, "delete: %s %s off its shelf, %d game%s left\n", tag, file,
		        all->count, all->count == 1 ? "" : "s");
		saved_follow(a, folder);
		if (all->count == 0) {
			fprintf(stderr, "delete: %s has no games left, off the home\n", tag);
			drop_system(a, si);
		}
	} else if (si < sys_kept(a) && (k = lib_find_entry(&a->view[si].list, NULL, 0, file)) >= 0) {
		sysview *v = &a->view[si];
		size_t rest = (size_t)(v->list.count - k - 1);

		snprintf(folder, sizeof folder, "%s", a->sys.systems[si].folder);
		dropped_card = sv_game(v, k)->card;
		if (dropped_card) card2_shelf_forget(tag, file);
		memmove(&v->list.items[k], &v->list.items[k + 1], rest * sizeof *v->list.items);
		if (v->tex) memmove(&v->tex[k], &v->tex[k + 1], rest * sizeof *v->tex);
		if (v->tw)  memmove(&v->tw[k],  &v->tw[k + 1],  rest * sizeof *v->tw);
		if (v->th)  memmove(&v->th[k],  &v->th[k + 1],  rest * sizeof *v->th);
		if (v->cb)  memmove(&v->cb[k],  &v->cb[k + 1],  rest * sizeof *v->cb);
		v->list.count--;
		/* The one it was told apart from goes back to its name, in its
		 * place (its picture is the place's) */
		lib_titles_apart(&v->list);
		/* Favorites First's two parts (DESIGN.md 11.70) close up with it */
		if (v->nfav && k >= v->fav_from && k < v->fav_from + v->nfav) v->nfav--;
		else if (v->nfav && k < v->fav_from) v->fav_from--;
		/* Its cursor: on the game, it is now on the next one; past the
		 * end, on the one before */
		if (v->cursor > k) v->cursor--;
		if (v->cursor >= v->list.count) v->cursor = v->list.count > 0 ? v->list.count - 1 : 0;
		fprintf(stderr, "delete: %s %s off its shelf, %d game%s left\n", tag, file,
		        v->list.count, v->list.count == 1 ? "" : "s");
		saved_follow(a, folder);
		if (v->list.count == 0) {
			fprintf(stderr, "delete: %s has no games left, off the home\n", tag);
			drop_system(a, si);
		}
	}
	/* The groups again, each on the game it was on, or where it was when
	 * that was the game deleted */
	build_favorites_shelf(a);
	build_recents_shelf(a);
	build_collections_shelf(a);
	/* Album's group again: the game's pictures stay, being the player's */
	build_shots_shelf(a);
	/* All Games before Add your games, the home's last card */
	build_allgames_shelf(a);
	build_add_shelf(a);
	group_put_back(a, HOMESYS_FAV, &fav);
	group_put_back(a, HOMESYS_RECENT, &rec);
	coll_put_back(a, &col);
	group_put_back(a, HOMESYS_ALL, &all);

	/* Back where the player stood. On the game's own shelf its cursor was
	 * the game, and moved above to the next one or the one before at the
	 * end (gd_cursor_after's rule); on Favorites the same, above */
	for (i = 0; i < a->sys.count; i++)
		if (!strcmp(a->sys.systems[i].tag, stand)) break;
	if (i < a->sys.count) {
		sysview *v = &a->view[i];

		a->sys_cursor = i;
		cf_reset(&v->cf, v->cursor);
		games_reset(&v->row, v->cursor, v->list.count, plat_now_ms());
	} else {
		/* The shelf stood on emptied and went: the home, on the system now
		 * in its place */
		a->sys_cursor = was_sys < a->sys.count ? was_sys : a->sys.count - 1;
		if (a->sys_cursor < 0) a->sys_cursor = 0;
		a->screen = SCREEN_SYSTEMS;
	}
	if (a->sys.count > 0) a->tint = a->sys.systems[a->sys_cursor].accent;
	home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
	/* A system gone with its last game: the list Diatom is told is the home's
	 * (its core stays mapped, as every core does) */
	premap_home_changed();
	/* The system card's copy of a game on both cards: the second card's
	 * takes its place (src/card2lib.h) */
	if (!dropped_card && card2_shelf_unhide(tag, file)) shelves_card2_rebuild(a);
}

/* Rename (src/gamern.h, DESIGN.md 11.41): the game's entry under its new
 * file and name, in place, as shelf_drop_game takes one off - no read of the
 * card. Its title is the library's for the new file, which a rename empties
 * (db_game_move), so the new name tidied (lib_title). Its shelf put in
 * order again, its cursor still on it where it was on it; Favorites made
 * again from the shelves; the saved library told. */
bool shelf_rename_game(app *a, const char *tag, const char *file, const char *new_file,
                       const char *new_name)
{
	char folder[CFG_STR], was[LIB_PATH] = "";
	int si, k, at;
	bool ours = false;            /* the system card's copy */
	sysview *v;
	game_entry *e;

	/* On the home or off it: a game of a system turned off is renamed from
	 * Favorites or Recents */
	for (si = 0; si < sys_kept(a); si++)
		if (!a->view[si].owner && !strcmp(a->sys.systems[si].tag, tag)) break;
	if (si >= sys_kept(a)) return false;
	v = &a->view[si];
	/* Every game of the system (sys_games), and on a shelf with folders the
	 * folder it shows too, if the game is in it: two copies of one entry,
	 * since `list` is made from `all` (src/shelfdir.h). The folder of games
	 * stays the game's, so it stays in the folder shown. */
	if ((k = lib_find_entry(sys_games(v), NULL, 0, file)) < 0) return false;
	snprintf(folder, sizeof folder, "%s", a->sys.systems[si].folder);
	k = lib_find_entry(&v->list, NULL, 0, file);
	if (v->cursor >= 0 && v->cursor < v->list.count)
		snprintf(was, sizeof was, "%s", v->cursor == k ? new_file : sv_game(v, v->cursor)->file);
	for (int c = 0; c < 2; c++) {
		game_list *gl = c ? &v->list : v->all;

		if (!gl || (k = lib_find_entry(gl, NULL, 0, file)) < 0) continue;
		e = &gl->items[k];
		if (!e->card) ours = true;
		/* A second card's: its listing in the library follows, once */
		if (e->card && c == 0) card2_shelf_renamed(tag, file, new_file, new_name);
		else if (e->card && !v->all) card2_shelf_renamed(tag, file, new_file, new_name);
		snprintf(e->file, sizeof e->file, "%s", new_file);
		snprintf(e->name, sizeof e->name, "%s", new_name);
		/* its title by the folder it is in on its own card */
		lib_display_title(db_lib(), game_folder(&a->sys.systems[si], e), e->file, e->name, e->title,
		                  sizeof e->title);
		e->apart = 0;
	}
	/* A game of the same title as the new name, or the one it was told
	 * apart from, told apart again (lib_titles_apart) */
	lib_titles_apart(sys_games(v));
	if (v->all) lib_titles_copy(&v->list, v->all);
	/* Every index from here on can name another game */
	free_all_textures(a);
	SDL_AtomicIncRef(&g_lib_gen);       /* a check that read the card before is moot */
	/* All Games' places and the collections' once, at the end */
	allgames_hold(true);
	sort_shelf(a, si);
	if (was[0] && (at = lib_find_entry(&v->list, NULL, 0, was)) >= 0) v->cursor = at;
	cf_reset(&v->cf, v->cursor);
	fprintf(stderr, "rename: %s %s is %s on its shelf\n", tag, file, new_file);
	saved_follow(a, folder);
	refresh_favorites_shelf(a);
	/* Its sessions moved with it (src/gamern.c), so Recents has it again */
	refresh_recents_shelf(a);
	/* And its lines in the collections (src/collect.h) */
	refresh_collections_shelf(a);
	/* Album's group stays as it is: its pictures keep the names they were
	 * taken with, and their count is the same (DESIGN.md 11.68) */
	/* All Games' places, its system's games sorted again */
	allgames_hold(false);
	allgames_follow(a);
	/* A second card's copy of it is a copy no longer: onto the shelves under
	 * the name it kept, as after Delete Game (src/card2lib.h) */
	if (ours && card2_shelf_unhide(tag, file)) shelves_card2_rebuild(a);
	return true;
}

/* A game's file as a number, for change_count's sets: FNV-1a, 64 bits */
static uint64_t file_key(const char *file)
{
	uint64_t h = 14695981039346656037ULL;

	for (; *file; file++) h = (h ^ (unsigned char)*file) * 1099511628211ULL;
	return h;
}

static int key_cmp(const void *a, const void *b)
{
	uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;

	return x < y ? -1 : x > y;
}

/* Whether a listing's entry is one the launcher puts there itself, no game:
 * PortMaster's on the Ports shelf, Splore's on PICO-8's */
static bool own_entry(const lib_check *c, int k, const game_entry *g)
{
	return (c->pm[k] && !strcasecmp(g->file, PM_SCRIPT)) || (c->splore[k] && splore_file(g->file));
}

/* A shelf's listings held against each other: its own folder's and its
 * siblings', as one library of games */
typedef struct {
	const game_list *of[LIB_SIBS + 1];
	int n;
} shelf_lists;

/* How many of `a`'s games `b` has not, by their files (shelf `k`'s listings,
 * read and shown). The system card's alone: a second card's games on the
 * shelf (game_entry.card) are its own listing's, which the check does not
 * read. */
static int games_not_in(const lib_check *c, int k, const shelf_lists *a, const shelf_lists *b)
{
	uint64_t *keys = NULL;
	int n = 0, nb = 0, total = 0;

	for (int l = 0; l < b->n; l++) total += b->of[l]->count;
	if (total > 0 && !(keys = malloc((size_t)total * sizeof *keys))) return 0;
	for (int l = 0; l < b->n; l++)
		for (int i = 0; i < b->of[l]->count; i++)
			if (!b->of[l]->items[i].card) keys[nb++] = file_key(b->of[l]->items[i].file);
	if (nb > 0) qsort(keys, (size_t)nb, sizeof *keys, key_cmp);
	for (int l = 0; l < a->n; l++)
		for (int i = 0; i < a->of[l]->count; i++) {
			const game_entry *g = &a->of[l]->items[i];
			uint64_t key = file_key(g->file);

			if (g->card || own_entry(c, k, g)) continue;
			if (!nb || !bsearch(&key, keys, (size_t)nb, sizeof *keys, key_cmp)) n++;
		}
	free(keys);
	return n;
}

/* The games each changed shelf has new and has lost against what it shows,
 * before the shelves are built again: a system with no games is no shelf,
 * and so had none. MP4's shelf is its albums, not its folder's files, and is
 * left out. */
static void change_count(const app *a, const lib_check *c, lib_change *ch)
{
	for (int k = 0; k < c->n; k++) {
		shelf_lists was = { { 0 }, 0 }, now = { { &c->fresh[k].list }, 1 };
		bool mp4 = false;

		if (!c->differs[k]) continue;
		for (int i = 0; i < sys_kept(a) && !was.n && !mp4; i++) {
			const system_cfg *sc = &a->sys.systems[i];

			if (a->view[i].owner || strcmp(sc->folder, c->was[k]) || strcmp(sc->exts, c->fresh[k].exts))
				continue;
			if (is_mp4(sc)) mp4 = true;
			else was.of[was.n++] = sys_games_c(&a->view[i]);
		}
		if (mp4) continue;
		for (int i = c->n; i < c->nfresh && now.n <= LIB_SIBS; i++)
			if (c->side[i - c->n].row == k) now.of[now.n++] = &c->fresh[i].list;
		ch->added += games_not_in(c, k, &now, &was);
		ch->gone += games_not_in(c, k, &was, &now);
	}
}

/* Whether the home's system `tag` (a system of games, not a group) is one of
 * the `n` in `tags` */
static bool tag_in(const char (*tags)[16], int n, const char *tag)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(tags[i], tag)) return true;
	return false;
}

bool lib_check_apply(app *a, lib_check *c, lib_change *ch, bool force)
{
	saved_lib pre;
	char home[CFG_MAX_SYSTEMS][16];
	int nhome = 0;
	lib_change none = { 0 };

	if (!ch) ch = &none;
	memset(ch, 0, sizeof *ch);
	if (!c->behind) {
		fprintf(stderr, "saved library: the card is as the shelves show it (%d shelves read in %u ms)\n",
		        c->n, c->ms);
		ch->known = true;
		if (!force) return false;
	}
	if (c->gen != SDL_AtomicGet(&g_lib_gen)) {                  /* read again since */
		ch->known = false;
		return false;
	}
	if (c->behind)
		fprintf(stderr, "saved library: the card changed (%s), the shelves read again\n", c->changed);
	else
		fprintf(stderr, "saved library: the shelves built again, as asked\n");
	change_count(a, c, ch);
	/* The systems on the home now, to count the ones that come */
	for (int i = 0; i < a->sys.count && nhome < CFG_MAX_SYSTEMS; i++)
		if (!a->view[i].owner && !is_mp4(&a->sys.systems[i]) && !is_add(&a->sys.systems[i]))
			snprintf(home[nhome++], sizeof home[0], "%s", a->sys.systems[i].tag);
	/* A folder the check chose again, for the systems.cfg rebuild reads */
	for (int k = 0; k < c->n; k++)
		if (c->moved[k]) lib_folder_set(c->home[k], c->fresh[k].folder);
	/* and its videos, for MP4's */
	if (c->vdiffers) {
		ml_videos_free(&g_videos);
		g_videos = c->videos;
		memset(&c->videos, 0, sizeof c->videos);
	}
	pre.shelves = c->fresh;
	pre.count = c->nfresh;
	rebuild(a, &pre, true);
	for (int i = 0; i < a->sys.count; i++)
		if (!a->view[i].owner && !is_mp4(&a->sys.systems[i]) && !is_add(&a->sys.systems[i]) && !tag_in(home, nhome, a->sys.systems[i].tag))
			ch->systems++;
	ch->known = true;
	fprintf(stderr, "saved library: %d new game%s, %d gone, %d new system%s on the home\n", ch->added,
	        ch->added == 1 ? "" : "s", ch->gone, ch->systems, ch->systems == 1 ? "" : "s");
	if (a->sys.count > 0) {
		const sysview *v = &a->view[a->sys_cursor];

		fprintf(stderr, "saved library: still on %s, %s\n", a->sys.systems[a->sys_cursor].tag,
		        v->list.count > 0 ? sv_game(v, v->cursor)->file : "no game");
	}
	return true;
}

void lib_check_free(lib_check *c)
{
	if (!c) return;
	for (int k = 0; k < c->nfresh; k++) {
		lib_free(&c->fresh[k].list);
		if (c->got) es_import_free(&c->got[k]);
	}
	ml_videos_free(&c->videos);
	ml_videos_free(&c->vshown);
	free(c->got);
	free(c->fresh);
	free(c->side);
	free(c->sibs);
	free(c);
}

/* es_import's question: a game whose file Rename never moves, so a row of
 * it from before Renames were marked is no Rename's. `ctx` is the core. */
static bool import_keeps_name(const game_entry *g, void *ctx)
{
	return gr_shown_only((const char *)ctx, g->file, g->dir);
}

void lib_check_import(lib_check *c)
{
	unsigned t0 = plat_now_ms();
	int rows = 0;

	for (int k = 0; c && c->got && k < c->nfresh; k++)
		if (c->fresh[k].list.count > 0)
			rows += es_import(P_ROMS, c->fresh[k].folder, &c->fresh[k].list, &c->got[k],
			                  import_keeps_name, c->core[k < c->n ? k : c->side[k - c->n].row]);
	if (rows)
		fprintf(stderr, "gamelist.xml: details of %d game%s into the library (%u ms)\n", rows,
		        rows == 1 ? "" : "s", plat_now_ms() - t0);
}

void lib_check_imported(lib_check *c,
                        void (*fn)(const char *folder, const es_import_list *l, void *ctx), void *ctx)
{
	for (int k = 0; c && c->got && k < c->nfresh; k++)
		if (c->got[k].n) fn(c->fresh[k].folder, &c->got[k], ctx);
}
