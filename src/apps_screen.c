/* SPDX-License-Identifier: GPL-3.0-only */
/* The Apps shelf's own words, covers and keys. See src/apps_screen.h. */
#include "apps_screen.h"

#include "apphandoff.h"
#include "appicon.h"
#include "hometoast.h"
#include "place.h"
#include "startearly.h"
#include "confirmq.h"
#include "device/profile.h"   /* plat_system_has */
#include "favorites.h"
#include "game_menu.h"         /* gi_foot */
#include "launch_screen.h"
#include "look.h"
#include "menu_panel.h"
#include "panel.h"
#include "shelfbuild.h"
#include "shelf_keys.h"
#include "spawn.h"
#include "stats.h"
#include "store_run.h"
#include "store_screen.h"
#include "sys_menu.h"
#include "texload.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* The shell starts ordinary launchers after apps_ask. An earlier launcher
 * has only the image flags until the shell has handed it the decision. */
static app_handoff decision;
/* The same decision as it was read (apps_answered), before the shelf took it */
static app_handoff answer;

static bool apps_may(const app_handoff *h)
{
	if (start_early_was() && h->mode != APP_OPEN && h->mode != APP_FIRST) return false;
	return plat_system_has("apps") && !plat_system_has("apps-closed");
}

bool apps_has(void) { return apps_may(&decision); }

bool apps_store_has(void) { return apps_has() && plat_system_has("store"); }

bool apps_closed(void)
{
	if (!start_early_was()) return plat_system_has("apps-closed");
	/* The shell can request the warning even on an image without Apps.
	 * Only apps_has() grants access to the card or to an app. */
	return decision.mode == APP_CLOSED;
}

const char *apps_first_list(void)
{
	const char *s;

	if (!apps_has()) return "";
	if (start_early_was()) {
		if (decision.mode == APP_FIRST) return decision.pairs;
		return plat_system_has("apps-first") ? "" : NULL;
	}
	s = getenv("ZYPEROS_APPS_FIRST");
	if (!s) return plat_system_has("apps-first") ? "" : NULL;
	return strlen(s) < sizeof decision.pairs && app_pairs(s) ? s : "";
}

/* The shell's record read, once it is there. Never waited for: five looks a
 * second, whoever asks. */
static bool apps_answered(void)
{
	static unsigned last;
	unsigned now;
	const char *pid = "/dev/early.pid", *done = "/dev/early.done", *record = "/run/zyperos-apps";

	if (answer.mode != APP_PENDING) return true;
	now = plat_now_ms();
	if (last && now - last < 200) return false;
	last = now;
#ifdef ZYPEROS_DESK
	if (!getenv("ZYPEROS_FLAG_DIR") || !*getenv("ZYPEROS_FLAG_DIR")) return false;
	pid = plat_flag(pid);
	done = plat_flag(done);
	record = plat_flag(record);
#endif
	return app_take(&answer, getpid(), pid, done, record);
}

int apps_folders(void)
{
	if (!start_early_was() || decision.mode != APP_PENDING) return apps_has();
	return apps_answered() ? apps_may(&answer) : -1;
}

/* Only the shelf pass after Home may install the result. Never wait for it. */
void apps_receive(app *a)
{
	if (!start_early_was() || decision.mode != APP_PENDING || !apps_answered()) return;
	decision = answer;
	if (!apps_has() && !apps_closed()) return;
	refresh_apps_shelf(a);
	if (place_restore_apps(a) && a->sys.count > 0) {
		a->tint = a->sys.systems[a->sys_cursor].accent;
		home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
	}
	redraw_now();
}

bool is_apps(const system_cfg *s)
{
	return s && !strcmp(s->tag, APPS_TAG);
}

/* ---- the card's apps, as last read ---------------------------------------- */

static app_item *g_items;
static int g_n;

const app_item *apps_item(const game_entry *g)
{
	for (int i = 0; g && i < g_n; i++)
		if (!strcmp(g_items[i].id, g->file)) return &g_items[i];
	return NULL;
}

int apps_items(const app_item **out)
{
	*out = g_items;
	return g_n;
}

bool apps_is_store(const game_entry *g)
{
	return g && !strcmp(g->file, APPS_STORE_FILE);
}

void apps_pin(game_entry *v, int n)
{
	for (int i = 1; i < n; i++)
		if (apps_is_store(&v[i])) {
			game_entry e = v[i];

			memmove(v + 1, v, (size_t)i * sizeof *v);
			v[0] = e;
			return;
		}
}

int apps_shelf_offers(const app *a, int sys)
{
	const sysview *v = &a->view[sys];

	if (v->owner || !is_apps(&a->sys.systems[sys])) return 0;
	for (int i = 0; i < v->list.count; i++)
		if (apps_is_store(sv_game(v, i))) return 1;
	return 0;
}

/* ---- an app's files, asked of zyapp ----------------------------------------
 *
 * `zyapp extract PACK DIR` copies a pack's manifest and icon out beside it
 * (tools/zyapp.c): the store does it at install and `zyper push` over the
 * cable. An app that has neither beside its pack, or older ones than the
 * pack (a pack copied onto the card by hand, an update that ended early),
 * shows by its id until they come. The launcher asks for them here: one
 * zyapp at a time on a thread of its own, so no frame waits for a mount,
 * each held to EXTRACT_S, and each pack asked once (g_tried), so a pack
 * zyapp gives nothing for is not asked about at every read of the card.
 * When the thread ends the shelf is read again (apps_tick).
 *
 * zyapp is the image's, where no card can change it. On a computer there
 * is none: nothing is asked, and such an app keeps its id and a plain
 * plate. ZYPEROS_ZYAPP stands for it in the checks. */
#define ZYAPP_PROGRAM "/usr/lib/zyperos/zyapp"
#define EXTRACT_S     20

typedef struct {
	char id[ZYPACK_ID_MAX + 1];
	long pack_time;
} tried;
static tried g_tried[APPS_MAX];
static int g_ntried;

typedef struct {
	char program[APPS_PATH], card[APPS_PATH];
	/* `done` of the `n` were asked for: the thread stops between two packs
	 * where work that can wait may not run (a game started) */
	int n, done;
	char id[][ZYPACK_ID_MAX + 1];
} extract_job;

static SDL_Thread *g_extract;
static extract_job *g_extract_job;
static SDL_atomic_t g_extract_done;
/* The shelf's last read left work that can wait (src/panel.h, late work):
 * the files of a pack with none beside it, and the store's word on the
 * apps. apps_tick starts it, never before the home's first frame. */
static bool g_late_ask;
/* The store's count of changes to the apps, as the shelf's last read had it */
static unsigned g_shelf_gen;

static const char *zyapp_program(void)
{
	const char *p = getenv("ZYPEROS_ZYAPP");

	return p && *p ? p : ZYAPP_PROGRAM;
}

/* One pack's files: zyapp run to its end by fork and exec, never a shell
 * (src/spawn.h), and ended when it is not back after EXTRACT_S (a card that
 * stopped answering). What it said goes to the log. */
static void extract_one(const extract_job *j, const char *id)
{
	char pack[APPS_PATH * 2 + 64], dir[APPS_PATH * 2 + 64], out[512];
	char *argv[5];
	int st;

	/* A path that does not fit is no path: zyapp is not asked about a
	 * name that was cut, which could be another app's */
	st = snprintf(dir, sizeof dir, "%s/%s/%s", j->card, APPS_DIR, id);
	if (st < 0 || (size_t)st >= sizeof dir ||
	    (st = snprintf(pack, sizeof pack, "%s/%s", dir, APPS_PACK)) < 0 || (size_t)st >= sizeof pack) {
		fprintf(stderr, "apps: %s: its folder has no path that fits; its files are not asked for\n", id);
		return;
	}
	argv[0] = (char *)j->program;
	argv[1] = "extract";
	argv[2] = pack;
	argv[3] = dir;
	argv[4] = NULL;
	out[0] = '\0';
	st = spawn_capture(argv, out, sizeof out, EXTRACT_S);
	out[strcspn(out, "\r\n")] = '\0';
	if (st == -2) fprintf(stderr, "apps: %s: zyapp extract not back after %d s, ended\n", id, EXTRACT_S);
	else if (st == -1) fprintf(stderr, "apps: %s: could not start %s\n", id, j->program);
	else fprintf(stderr, "apps: %s: zyapp extract, status %d%s%s\n", id, st, out[0] ? ": " : "", out);
}

static int extract_thread(void *arg)
{
	extract_job *j = arg;

	/* The first is asked for at once (the ask itself waited for its
	 * moment); before each other, the question again: a game that started
	 * meanwhile has the card and the processor to itself, and the rest is
	 * asked for after it (apps_tick) */
	for (j->done = 0; j->done < j->n; j->done++) {
		if (j->done && !late_work_may()) break;
		extract_one(j, j->id[j->done]);
	}
	SDL_AtomicSet(&g_extract_done, 1);
	return 0;
}

/* What the device remembers past this run (its settings, "apps.no_files":
 * "id time" a pack, ";" between them): the packs that were asked for their
 * files and gave none. Such a pack is asked once, not at every start; a
 * new pack under the id is asked again. The newest TRIED_KEPT of them. */
#define TRIED_KEY  "apps.no_files"
#define TRIED_KEPT 6
static bool g_tried_loaded;

static void tried_load(void)
{
	char v[TRIED_KEPT * (ZYPACK_ID_MAX + 24) + 8], *at, *end;

	if (g_tried_loaded) return;
	g_tried_loaded = true;
	db_get_str(db_dev(), TRIED_KEY, v, sizeof v, "");
	for (at = v; *at && g_ntried < APPS_MAX; at = end) {
		char id[ZYPACK_ID_MAX + 2] = "";
		long t = 0;

		end = strchr(at, ';');
		if (end) *end++ = '\0';
		else end = at + strlen(at);
		if (sscanf(at, "%33s %ld", id, &t) != 2 || !zypack_id_ok(id) || t <= 0) continue;
		snprintf(g_tried[g_ntried].id, sizeof g_tried[0].id, "%s", id);
		g_tried[g_ntried++].pack_time = t;
	}
}

/* After an ask ended and the card was read again: what is still without
 * its files and was asked for with this pack, written where it differs */
static void tried_keep(void)
{
	char v[TRIED_KEPT * (ZYPACK_ID_MAX + 24) + 8] = "", was[sizeof v];
	size_t n = 0;
	int kept = 0;

	for (int i = g_n - 1; i >= 0 && kept < TRIED_KEPT; i--) {
		const app_item *it = &g_items[i];
		int w;

		if (!it->stale) continue;
		for (int k = 0; k < g_ntried; k++)
			if (!strcmp(g_tried[k].id, it->id) && g_tried[k].pack_time == it->pack_time) {
				w = snprintf(v + n, sizeof v - n, "%s%s %ld", n ? ";" : "", it->id, it->pack_time);
				if (w > 0 && (size_t)w < sizeof v - n) {
					n += (size_t)w;
					kept++;
				} else {
					v[n] = '\0';
				}
				break;
			}
	}
	db_get_str(db_dev(), TRIED_KEY, was, sizeof was, "");
	if (strcmp(was, v) != 0) db_set_str(db_dev(), TRIED_KEY, v);
}

/* An id that was put on the list of asked ones and then not asked for (the
 * thread stopped before it): off the list, so that it is asked again */
static void tried_not(const char *id)
{
	for (int i = 0; i < g_ntried; i++)
		if (!strcmp(g_tried[i].id, id)) {
			g_tried[i] = g_tried[--g_ntried];
			return;
		}
}

static bool was_tried(const app_item *it)
{
	for (int i = 0; i < g_ntried; i++)
		if (!strcmp(g_tried[i].id, it->id)) {
			if (g_tried[i].pack_time == it->pack_time) return true;
			g_tried[i].pack_time = it->pack_time;     /* another pack since */
			return false;
		}
	if (g_ntried < APPS_MAX) {
		snprintf(g_tried[g_ntried].id, sizeof g_tried[0].id, "%s", it->id);
		g_tried[g_ntried++].pack_time = it->pack_time;
	}
	return false;
}

/* The apps of the last read that lack their files, asked for; nothing
 * while an earlier ask still runs (its end reads the card again). Nor in a
 * release candidate that has Apps open for its first test alone (launch.sh's
 * apps_first): to copy a pack's files out is to mount it, and there only the
 * test's own packs are opened, by launch.sh. An app with no files is on the
 * shelf by its id. */
static void extract_ask(void)
{
	extract_job *j;
	int want = 0, i;

	if (g_extract || SDL_AtomicGet(&g_extract_done) || apps_first_list()) return;
	for (i = 0; i < g_n; i++) want += g_items[i].stale;
	if (!want || access(zyapp_program(), X_OK) != 0) return;
	tried_load();
	if (!(j = calloc(1, sizeof *j + (size_t)want * sizeof j->id[0]))) return;
	snprintf(j->program, sizeof j->program, "%s", zyapp_program());
	snprintf(j->card, sizeof j->card, "%s", P_CARD);
	for (i = 0; i < g_n; i++)
		if (g_items[i].stale && !was_tried(&g_items[i]))
			snprintf(j->id[j->n++], sizeof j->id[0], "%s", g_items[i].id);
	if (!j->n || !(g_extract = SDL_CreateThread(extract_thread, "zyperos-apps", j))) {
		for (i = 0; i < j->n; i++) tried_not(j->id[i]);
		free(j);
		return;
	}
	g_extract_job = j;
}

/* ---- the shelf's entries ---------------------------------------------------- */

static const char *line_word(apps_line l)
{
	switch (l) {
	case APPLINE_FROM_CARD: return T(S_APPS_FROM_CARD);
	case APPLINE_LEFT:      return T(S_APPS_LEFT);
	case APPLINE_BROKEN:    return T(S_APPS_BROKEN);
	case APPLINE_STOPPED:   return T(S_APPS_STOPPED);
	case APPLINE_UPDATE:    return T(S_APPS_UPDATE);
	default:                return "";
	}
}

int apps_shelf_entries(game_entry **items)
{
	static const char *const LINE[] = { "", "what", "from-card", "left", "broken", "stopped", "update" };
	const bool closed = apps_closed(), store = apps_store_has() || closed;
	game_entry *v;
	int skipped = 0, n, k = 0;

	*items = NULL;
	free(g_items);
	g_items = NULL;
	/* The card's apps are not looked at where none of them starts */
	g_n = apps_has() ? apps_list(P_CARD, &g_items, &skipped) : 0;
	n = g_n + store;
	if (skipped)
		fprintf(stderr, "apps: %d folder%s of %s/%s left out: no app's (a name that is no id, a link, no %s)\n",
		        skipped, skipped == 1 ? "" : "s", P_CARD, APPS_DIR, APPS_PACK);
	if (n <= 0 || !(v = calloc((size_t)n, sizeof *v))) return 0;
	if (store) {
		snprintf(v[k].name, sizeof v[k].name, "%s", APPS_STORE_FILE);
		snprintf(v[k].file, sizeof v[k].file, "%s", APPS_STORE_FILE);
		snprintf(v[k].title, sizeof v[k].title, "%s", T(S_APPS_GET));
		v[k++].added = LIB_ADDED_UNKNOWN;
	}
	if (closed) {
		*items = v;
		return n;
	}
	for (int i = 0; i < g_n; i++, k++) {
		const app_item *it = &g_items[i];
		apps_line l = apps_line_of(it);

		snprintf(v[k].name, sizeof v[k].name, "%s", it->id);
		snprintf(v[k].file, sizeof v[k].file, "%s", it->id);
		snprintf(v[k].title, sizeof v[k].title, "%s", it->name);
		/* Recently Added goes by the pack */
		v[k].added = it->pack_time;
		/* The shelf as the log has it: each app, its name and its line */
		fprintf(stderr, "apps: %s \"%s\" %s%s%s%s\n", it->id, it->name, LINE[l],
		        l == APPLINE_WHAT ? " \"" : "", l == APPLINE_WHAT ? it->what : "", l == APPLINE_WHAT ? "\"" : "");
	}
	/* A pack's files where it has none beside it, and what the store says
	 * of the apps where that is older than the list it is made from
	 * (src/store_run.h): both start a process, and neither is needed for
	 * the shelf to show (an app without its files has its id and the plain
	 * mark). So they wait for their moment, in apps_tick. */
	g_late_ask = true;
	g_shelf_gen = stq_gen_apps();
	*items = v;
	return n;
}

/* ---- an entry's icon as its cover ------------------------------------------- */

/* The look the shelf's icons were made in: Corners and the accent are in
 * their pixels (apps_tick) */
static unsigned g_look_made;

static void icon_order(const game_entry *g, appicon_order *o, char *path, size_t n)
{
	const app_item *it = apps_item(g);

	memset(o, 0, sizeof *o);
	path[0] = '\0';
	o->square = look_square();
	if (apps_is_store(g)) {
		o->kind = APPICON_STORE;
		o->plate = ui_rgb(theme()->accent);
		o->mark = ui_rgb(theme()->on_accent);
		return;
	}
	o->kind = APPICON_APP;
	o->plate = ui_rgb(theme()->raised);
	o->grey = it && it->state == APPSTATE_STOPPED;
	if (it && it->has_icon) snprintf(path, n, "%s/%s/%s/%s", P_CARD, APPS_DIR, it->id, APPS_ICON);
}

static SDL_Texture *icon_texture(app *a, const appicon_order *o, const char *path, int *w, int *h,
                                 SDL_Surface **keep)
{
	bool plain = false;
	SDL_Surface *s = appicon_make(o, path, &plain);
	SDL_Texture *t;

	if (!s) return NULL;
	/* A plate of the theme's colors is the theme's, as a generated card */
	t = plain ? ui_card_upload(a->r, s, theme_index()) : SDL_CreateTextureFromSurface(a->r, s);
	if (t) { *w = s->w; *h = s->h; }
	if (keep && t) *keep = s;
	else SDL_FreeSurface(s);
	return t;
}

bool apps_cover_want(app *a, int s, int i, int o, const game_entry *g)
{
	sysview *v = &a->view[s];
	appicon_order order;
	char path[APPS_PATH * 2];

	if (!is_apps(&a->sys.systems[o]) || (!apps_is_store(g) && !apps_item(g))) return false;
	icon_order(g, &order, path, sizeof path);
	if (!texload_want_icon(s, i, path, &order, theme_index()) && !g_loads_held) {
		SDL_Surface *surf = NULL;

		/* No worker (a shot): made on the frame */
		if (v->tex[i]) SDL_DestroyTexture(v->tex[i]);
		v->tex[i] = icon_texture(a, &order, path, &v->tw[i], &v->th[i], &surf);
		v->cb[i] = 1.0f;
		if (surf) {
			grid_note(a, s, i, surf, false);
			SDL_FreeSurface(surf);
		}
	}
	return true;
}

SDL_Texture *apps_cover_now(app *a, int o, const game_entry *g, int *w, int *h)
{
	appicon_order order;
	char path[APPS_PATH * 2];

	if (!is_apps(&a->sys.systems[o]) || (!apps_is_store(g) && !apps_item(g))) return NULL;
	icon_order(g, &order, path, sizeof path);
	return icon_texture(a, &order, path, w, h, NULL);
}

/* ---- what the shelf says --------------------------------------------------- */

void apps_words_of(app *a, int o, const game_entry *g, apps_words *w)
{
	static char updates[64];
	const app_item *it = apps_item(g);
	const sysview *v = &a->view[a->sys_cursor];
	bool own = is_apps(&a->sys.systems[a->sys_cursor]) && !v->owner;
	apps_line l;
	int n = 0;

	memset(w, 0, sizeof *w);
	if (!g || !is_apps(&a->sys.systems[o]) || (!it && !apps_is_store(g))) return;
	w->is = true;
	w->store = apps_is_store(g);
	/* Open, on the store's entry too: A's hint has the room of a word
	 * ("Open the store" ran past the screen's edge in every language) */
	w->a_word = T(S_GAMES_OPEN);
	/* A on a stopped or a broken app starts nothing: it says why (Stopped
	 * App's question, or one line), and its hint says that */
	if (it && !apps_starts(it)) w->a_word = T(S_APPS_KEY_WHY);
	if (w->store) {
		/* What waits in the store, counted; empty with none */
		int waits = 0;

		for (int i = 0; i < g_n; i++) waits += g_items[i].state == APPSTATE_UPDATE;
		if (waits) {
			snprintf(updates, sizeof updates, TN(S_APPS_UPDATES, waits), waits);
			w->needs = updates;
			w->needs_ink = true;
		}
	} else {
		l = apps_line_of(it);
		/* What it is, or where it is from, on its own shelf: on Recents
		 * that place is the system's and when it was played */
		if (l == APPLINE_WHAT) w->origin = own ? it->what : NULL;
		else if (l == APPLINE_FROM_CARD || l == APPLINE_LEFT) w->origin = own ? line_word(l) : NULL;
		else if (l != APPLINE_NONE) {
			w->needs = line_word(l);
			w->needs_ink = l == APPLINE_UPDATE;
		}
	}
	if (!own) return;
	/* The Apps shelf's foot: B, START to its next View (Covers, Grid, List
	 * and round: no Video), and X on an app */
	w->foot[n++] = (key_hint){ "B", T(S_GAMES_SYSTEMS) };
	w->foot[n++] = (key_hint){ "START", T(v->grid ? S_GAMES_TO_LIST : v->listed ? S_GAMES_TO_COVERS
	                                              : S_GAMES_TO_GRID) };
	if (!w->store) w->foot[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	w->nfoot = n;
}

/* ---- A ------------------------------------------------------------------------ */

/* A dead entry says why (DESIGN.md 1): a broken app what to do, a stopped one
 * the catalog's own reason where it gave one */
static void app_unstarted(const char *name, bool broken, const char *why)
{
	hometoast_about(broken ? TOASTART_TORN : TOASTART_STOPPED, TOAST_WARNING, name,
	                broken ? T(S_APPS_BROKEN_WHY) : why[0] ? why : T(S_APPS_STOPPED_WHY), true);
}

void apps_open(app *a, int o, const game_entry *g)
{
	const app_item *it = apps_item(g);

	if ((!apps_has() && !apps_closed()) || !is_apps(&a->sys.systems[o])) return;
	if (apps_is_store(g)) {
		uisound_play(DS_SOUND_ACCEPT);
		store_open(a);
		return;
	}
	if (!it) { uisound_play(DS_SOUND_DENY); return; }
	/* A stopped app where there is a store: Stopped App's question, whose
	 * Update leads to the app's page (DESIGN.md 11.105) */
	if (!it->broken && it->state == APPSTATE_STOPPED) {
		char id[ZYPACK_ID_MAX + 1];

		/* The question runs frames, and its Update or its Remove reads the
		 * shelf again: `it`, `g` and the shelf's list are another read's
		 * by the time it is back, and nothing here touches them after.
		 * (It says no before anything is drawn where it is not its to
		 * ask; then they are as they were.) */
		snprintf(id, sizeof id, "%s", it->id);
		if (store_stopped_ask(a, it)) {
			fprintf(stderr, "apps: %s not started: stopped\n", id);
			return;
		}
	}
	if (!apps_starts(it)) {
		uisound_play(DS_SOUND_DENY);
		fprintf(stderr, "apps: %s not started: %s\n", it->id, it->broken ? "broken" : "stopped");
		app_unstarted(it->name, it->broken, it->state_text);
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		return;
	}
	launch_app(a, it->id, NULL);
}

#define APP_NO "/tmp/zyperos_app_no"     /* launch.sh's */

bool apps_no_say(app *a)
{
	static bool looked;
	char line[ZYPACK_ID_MAX + 16] = "", *id;
	const char *name, *text;
	FILE *f;

	if (looked) return false;
	looked = true;
	if (!(f = fopen(plat_flag(APP_NO), "r"))) return false;
	if (!fgets(line, sizeof line, f)) line[0] = 0;
	fclose(f);
	unlink(plat_flag(APP_NO));
	line[strcspn(line, "\n")] = 0;
	if (!(id = strchr(line, '\t'))) return false;
	*id++ = 0;
	if (!zypack_id_ok(id)) return false;
	text = !strcmp(line, "newer") ? T(S_STORE_APP_NEEDS_SYSTEM)
	       : !strcmp(line, "closed") ? T(S_APPS_CLOSED) : T(S_LAUNCH_COULDNT_START);
	/* By its name where the shelf was read; one with no apps has the id */
	name = id;
	for (int i = 0; i < g_n; i++)
		if (!strcmp(g_items[i].id, id)) name = g_items[i].name;
	fprintf(stderr, "app: %s was not started (%s), said\n", id, line);
	uisound_play(DS_SOUND_DENY);
	hometoast_about(!strcmp(line, "newer") ? TOASTART_UPDATE : !strcmp(line, "closed") ? TOASTART_SHUT : TOASTART_TORN,
	                !strcmp(line, "newer") || !strcmp(line, "closed") ? TOAST_WARNING : TOAST_FAILED, name, text, true);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return true;
}

void apps_open_id(app *a, const char *id)
{
	sysview *v = &a->view[a->sys_cursor];
	int at = shelf_apps_at(a);

	/* On it already, on Apps or on Recents: the shelf's own A */
	if (a->screen == SCREEN_GAMES && v->cursor >= 0 && v->cursor < v->list.count &&
	    !sv_game(v, v->cursor)->folder && !strcmp(sv_game(v, v->cursor)->file, id)) {
		int o = shelf_owner(a, a->sys_cursor, v->cursor);

		if (is_apps(&a->sys.systems[o])) {
			apps_open(a, o, sv_game(v, v->cursor));
			return;
		}
	}
	/* Else the Apps shelf's cursor goes onto it first, so its loading
	 * screen and its way back are the shelf's (launch_app) */
	v = at >= 0 ? &a->view[at] : NULL;
	for (int i = 0; v && i < v->list.count; i++)
		if (!strcmp(sv_game(v, i)->file, id)) {
			a->sys_cursor = at;
			a->screen = SCREEN_GAMES;
			v->cursor = i;
			cf_reset(&v->cf, i);
			games_reset(&v->row, i, v->list.count, plat_now_ms());
			apps_open(a, at, sv_game(v, i));
			return;
		}
	uisound_play(DS_SOUND_DENY);
	fprintf(stderr, "apps: %s is not on the shelf; nothing opened\n", id);
}

/* ---- X: Details --------------------------------------------------------------- */

#define AD_MAX 14
enum { ADK_FACT, ADK_ASK, ADK_FAVORITE, ADK_DETAILS, ADK_OPEN, ADK_REMOVE };

typedef struct {
	app *a;
	app_item it;
	char size[24];
	char ask_label[ZYPACK_ASKS + 1][100];   /* a name, and its picture's mark before it */
	const char *ask_reason[ZYPACK_ASKS + 1];
	toastart_id ask_art[ZYPACK_ASKS + 1];
	int nask;
	int kind[AD_MAX];   /* its rows', the foot's left out */
	/* What the menu is for: an app of the store's has its page for its
	 * details (`page`), one row in; on that page itself (`on_page`) the
	 * rows are what the page does not carry, with Open while an update
	 * waits (`open`) */
	bool page, on_page, open;
	bool can_fav, fav, fav_changed;
	apps_more_did did;
	menu_style st;
} details_ctx;

static void details_gather(details_ctx *c, const char *id)
{
	unsigned long long all = 0;
	int i;

	if (!apps_read(P_CARD, id, &c->it)) {
		memset(&c->it, 0, sizeof c->it);
		snprintf(c->it.id, sizeof c->it.id, "%s", id);
		snprintf(c->it.name, sizeof c->it.name, "%s", id);
		c->it.broken = true;
	}
	c->size[0] = '\0';
	if (apps_size(P_CARD, id, &all, NULL)) sys_menu_bytes(all, c->size, sizeof c->size);
	c->nask = 0;
	for (i = 0; i < c->it.nasks && c->nask < ZYPACK_ASKS; i++) {
		const char *what = c->it.asks[i].what;

		/* Its picture before its name (MENU_ART_MARK), the page's and the
		 * questions' own (DESIGN.md 11.105) */
		menu_art_label(!strcmp(what, "rumble") ? DS_PIXEL_RUMBLE : !strcmp(what, "lights") ? DS_PIXEL_LIGHTS
		               : !strcmp(what, "card") ? DS_PIXEL_CARD : DS_PIXEL_INTERNET,
		               !strcmp(what, "rumble") ? T(S_SYSMENU_RUMBLE) : !strcmp(what, "lights") ? T(S_APPS_ASK_LIGHTS)
		               : !strcmp(what, "card") ? T(S_APPS_ASK_CARD) : T(S_APPS_ASK_INTERNET),
		               c->ask_label[c->nask], sizeof c->ask_label[0]);
		c->ask_art[c->nask] = !strcmp(what, "rumble") ? TOASTART_RUMBLE : !strcmp(what, "lights") ? TOASTART_LIGHTS
		                      : !strcmp(what, "card") ? TOASTART_SD : TOASTART_GLOBE;
		c->ask_reason[c->nask++] = c->it.asks[i].reason;
	}
	if (c->it.folder[0]) {
		char name[96];

		snprintf(name, sizeof name, T(S_APPS_ASK_FOLDER), c->it.folder);
		menu_art_label(DS_PIXEL_FOLDER, name, c->ask_label[c->nask], sizeof c->ask_label[0]);
		c->ask_reason[c->nask++] = NULL;
	}
}

/* Its rows (11.3's panel, as a game's X opens): what is known of it, then
 * what can be done to it, Remove App last where Delete Game is. An app
 * with no page in the store has its details in the rows, as a game has:
 * Version, Size on the Card, Made By, a row for each thing it asks for
 * with the maker's reason, or one line that says it asks for nothing, and
 * License. An app of the store's has Details, which opens its page. Then
 * Favorite, as a game's. On the page itself: Favorite, Open while
 * an update waits, Remove App. A broken app has its size and Remove App:
 * nothing else of it is known. */
static int details_rows(details_ctx *c, menu_row *rows)
{
	int n = 0, i;

	if (c->page || c->on_page) {
		if (c->can_fav) {
			c->kind[n] = ADK_FAVORITE;
			rows[n++] = (menu_row){ T(S_CONTROLS_FAVORITE), T(c->fav ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE), true };
		}
		if (c->open) {
			c->kind[n] = ADK_OPEN;
			rows[n++] = (menu_row){ T(S_GAMES_OPEN), NULL, true };
		}
		if (c->page) {
			c->kind[n] = ADK_DETAILS;
			rows[n++] = (menu_row){ T(S_APPS_STORE_PAGE), NULL, true };
		}
		c->kind[n] = ADK_REMOVE;
		rows[n++] = (menu_row){ T(S_APPS_REMOVE), NULL, true };
		return n;
	}
	if (c->it.known) {
		c->kind[n] = ADK_FACT;
		rows[n++] = (menu_row){ T(S_ABOUT_VERSION), c->it.version, false };
	}
	if (c->size[0]) {
		c->kind[n] = ADK_FACT;
		rows[n++] = (menu_row){ T(S_APPS_SIZE), c->size, false };
	}
	if (c->it.known) {
		c->kind[n] = ADK_FACT;
		rows[n++] = (menu_row){ T(S_APPS_MADE_BY), c->it.by, false };
		/* A row with a reason is live: under the cursor its words slide
		 * whole, and A says them in a toast, never cut */
		for (i = 0; i < c->nask; i++) {
			c->kind[n] = ADK_ASK;
			rows[n++] = (menu_row){ c->ask_label[i], c->ask_reason[i], c->ask_reason[i] != NULL };
		}
		/* One line, the row whole: its words beside a label do not fit
		 * a row in any language */
		if (!c->nask) {
			c->kind[n] = ADK_FACT;
			rows[n++] = (menu_row){ T(S_APPS_ASKS_NOTHING), NULL, false };
		}
		c->kind[n] = ADK_FACT;
		rows[n++] = (menu_row){ T(S_APPS_LICENSE), c->it.license, false };
	}
	if (c->can_fav) {
		c->kind[n] = ADK_FAVORITE;
		rows[n++] = (menu_row){ T(S_CONTROLS_FAVORITE), T(c->fav ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE), true };
	}
	c->kind[n] = ADK_REMOVE;
	rows[n++] = (menu_row){ T(S_APPS_REMOVE), NULL, true };
	return n;
}

/* and their foot, a game's: Y is Favorite */
static int details_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	details_ctx *c = ctx;

	(void)max;
	*heading = c->it.name;
	return gi_foot(rows, details_rows(c, rows), c->can_fav);
}

bool apps_remove_ask(app *a, const char *id)
{
	return apps_remove_ask_over(a, id, NULL, NULL);
}

static void remove_failed(void)
{
	hometoast_sentences(TOASTART_TRASH, TOAST_FAILED, T(S_APPS_REMOVE_FAILED), true);
}

static void removed_say(unsigned long long bytes)
{
	char sz[24], said[96];

	sys_menu_bytes(bytes, sz, sizeof sz);
	snprintf(said, sizeof said, T(S_APPS_REMOVED), sz);
	hometoast_sentences(TOASTART_TRASH, TOAST_DONE, said, true);
}

bool apps_remove_ask_over(app *a, const char *id, const menu_style *over, void *ctx)
{
	char q[512], name[ZYPACK_TEXT(ZYPACK_NAME_CHARS)];
	unsigned long long bytes = 0;
	app_item it;
	bool yes;

	/* Read again as the question is asked: its name and its card folder
	 * are the card's now, whatever the shelf showed */
	if (!apps_read(P_CARD, id, &it)) {
		memset(&it, 0, sizeof it);
		snprintf(it.name, sizeof it.name, "%s", id);
	}
	snprintf(name, sizeof name, "%s", it.name);
	if (it.known && it.folder[0]) cq_text(CQ_APP_REMOVE_FOLDER, q, sizeof q, name, it.folder);
	else cq_text(CQ_APP_REMOVE, q, sizeof q, name);
	yes = confirm_ask_over(a, it.known && it.folder[0] ? CQ_APP_REMOVE_FOLDER : CQ_APP_REMOVE, q, over, ctx);
	if (!yes || !a->running) return false;
	wait_toast_over(a, TOASTART_TRASH, T(S_APPS_REMOVING), over, ctx);
	/* Its folder under Apps and nothing else: appshelf.h says what refuses */
	if (!apps_remove(P_CARD, id, &bytes)) {
		struct stat sb;
		char dir[APPS_PATH * 2];

		snprintf(dir, sizeof dir, "%s/%s/%s", P_CARD, APPS_DIR, id);
		fprintf(stderr, "apps: remove %s: not all of it went\n", id);
		if (lstat(dir, &sb) == 0 || !zypack_id_ok(id)) {
			remove_failed();
			return false;
		}
	}
	fprintf(stderr, "apps: removed %s, %llu bytes, %d play rows\n", id, bytes, stats_forget(APPS_TAG, id));
	/* and off the favorites, as a deleted game is (src/gamedel.c) */
	fav_forget(APPS_TAG, id);
	removed_say(bytes);
	return true;
}

static menu_result details_key(app *a, void *ctx, in_button key, int sel)
{
	details_ctx *c = ctx;
	menu_row rows[AD_MAX + GI_FOOT];
	const char *heading;
	int n = details_build(c, rows, AD_MAX + GI_FOOT, &heading);
	const int kind = sel >= 0 && sel < n && rows[sel].live ? c->kind[sel] : ADK_FACT;

	/* X closes it, the button that opened it, as a game's */
	if (key == IN_X) { uisound_play(DS_SOUND_BACK); return MENU_DONE; }
	/* Y from any row, or A on the Favorite row, as a game's: the favorite,
	 * written through at once, and Y takes the cursor to the row
	 * (DESIGN.md 11.31) */
	if (c->can_fav && (key == IN_Y || (key == IN_ACCEPT && kind == ADK_FAVORITE))) {
		int i;

		for (i = 0; key == IN_Y && i < n; i++)
			if (rows[i].live && c->kind[i] == ADK_FAVORITE) menu_cursor_to(i);
		fav_toggle_heard(APPS_TAG, c->it.id);
		fav_save();
		c->fav = fav_is(APPS_TAG, c->it.id);
		c->fav_changed = true;
		return MENU_STAY;
	}
	if (key != IN_ACCEPT || sel >= n || !rows[sel].live) return MENU_STAY;
	if (kind == ADK_ASK) {
		for (int i = 0; i < c->nask; i++)
			if (rows[sel].label == c->ask_label[i])
				hometoast_about(c->ask_art[i], TOAST_PLAIN, menu_art_words(c->ask_label[i]), c->ask_reason[i], true);
	} else if (kind == ADK_DETAILS) {
		c->did = APPS_MORE_PAGE;
		return MENU_DONE;
	} else if (kind == ADK_OPEN) {
		c->did = APPS_MORE_OPEN;
		return MENU_DONE;
	} else if (kind == ADK_REMOVE) {
		if (apps_remove_ask_over(a, c->it.id, c->st.backdrop ? &c->st : NULL, NULL)) {
			c->did = APPS_MORE_REMOVED;
			return MENU_DONE;
		}
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return MENU_STAY;
}

/* Whether an app can be a favorite: one whose words are known. A broken
 * one is a name alone, and the store's entry is no app. */
static bool more_can_fav(const app_item *it)
{
	return it->known && !it->broken;
}

static details_ctx *more_new(app *a, const char *id, unsigned accent)
{
	details_ctx *c = calloc(1, sizeof *c);

	if (!c) return NULL;
	c->a = a;
	details_gather(c, id);
	c->can_fav = more_can_fav(&c->it);
	c->fav = c->can_fav && fav_is(APPS_TAG, c->it.id);
	c->st.accent = accent;
	c->st.fixed_w = menu_std_width(a);
	c->st.pin_foot = c->st.close = true;   /* Y's hint, as on a game's */
	return c;
}

void apps_more(app *a, int o, const game_entry *g)
{
	details_ctx *c;
	char id[ZYPACK_ID_MAX + 1];
	apps_more_did did;
	bool fav;

	if (!is_apps(&a->sys.systems[o]) || !apps_item(g) || !(c = more_new(a, g->file, a->sys.systems[o].accent))) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	uisound_play(DS_SOUND_ACCEPT);
	/* An app of the store's has its page for its details (DESIGN.md
	 * 11.104); one that came over the cable, a broken one and every app of
	 * an image with no store have them in the rows */
	c->page = store_has_page(apps_item(g));
	/* its id, from the shelf's own read of it: the menu and the page run
	 * frames, and neither `g` nor that read is touched after */
	snprintf(id, sizeof id, "%s", c->it.id);
	menu_run(a, &c->st, details_build, details_key, c);
	did = c->did;
	fav = c->fav_changed;
	if (did == APPS_MORE_REMOVED) {
		/* Off the shelf in place, as Delete Game leaves a shelf */
		refresh_apps_shelf(a);
	} else if (fav) {
		refresh_favorites_shelf(a);
	}
	free(c);
	if (did == APPS_MORE_PAGE && a->running) store_page_open(a, id, false);
}

apps_more_did apps_more_over(app *a, const char *id, bool open, const menu_style *over)
{
	details_ctx *c = more_new(a, id, ZYPEROS_ACCENT);
	apps_more_did did;

	if (!c) {
		uisound_play(DS_SOUND_DENY);
		return APPS_MORE_NONE;
	}
	uisound_play(DS_SOUND_ACCEPT);
	c->on_page = true;
	c->open = open;
	if (over) c->st.backdrop = over->backdrop;
	menu_run(a, &c->st, details_build, details_key, c);
	did = c->did;
	/* Favorites is built again under the page, the shelf's cursor kept by
	 * its tag: the page's own list is the store's and does not move */
	if (c->fav_changed && did != APPS_MORE_REMOVED) refresh_favorites_shelf(a);
	free(c);
	return did;
}

void apps_more_preview(app *a, bool on_remove)
{
	sysview *v = &a->view[a->sys_cursor];
	details_ctx *c;
	menu_row rows[AD_MAX + GI_FOOT];
	const char *heading;
	int o, n, sel = 0;

	if (v->list.count == 0) return;
	o = shelf_owner(a, a->sys_cursor, v->cursor);
	if (!(c = more_new(a, sv_game(v, v->cursor)->file, a->sys.systems[o].accent))) return;
	c->page = store_has_page(apps_item(sv_game(v, v->cursor)));
	n = details_build(c, rows, AD_MAX + GI_FOOT, &heading);
	/* Where the panel opens: its first live row; or on Remove App */
	while (sel < n - 1 && !rows[sel].live) sel++;
	for (int i = 0; on_remove && i < n; i++)
		if (rows[i].live && c->kind[i] == ADK_REMOVE) sel = i;
	draw_shelf(a);
	ui_scrim(a->r, 0);
	g_menu_pin_foot = g_menu_close = true;
	menu_draw(a, heading, rows, n, sel, menu_std_width(a), a->sys.systems[o].accent);
	g_menu_pin_foot = g_menu_close = false;
	free(c);
}

void apps_more_over_preview(app *a, const char *id, bool open)
{
	details_ctx *c = more_new(a, id, ZYPEROS_ACCENT);
	menu_row rows[AD_MAX + GI_FOOT];
	const char *heading;
	int n;

	if (!c) return;
	c->on_page = true;
	c->open = open;
	n = details_build(c, rows, AD_MAX + GI_FOOT, &heading);
	ui_scrim(a->r, 0);
	g_menu_pin_foot = g_menu_close = true;
	menu_draw(a, heading, rows, n, 0, menu_std_width(a), ZYPEROS_ACCENT);
	g_menu_pin_foot = g_menu_close = false;
	free(c);
}

void apps_remove_preview(app *a)
{
	sysview *v = &a->view[a->sys_cursor];
	const app_item *it = v->list.count ? apps_item(sv_game(v, v->cursor)) : NULL;
	char q[512];

	if (!it) return;
	if (it->known && it->folder[0]) cq_text(CQ_APP_REMOVE_FOLDER, q, sizeof q, it->name, it->folder);
	else cq_text(CQ_APP_REMOVE, q, sizeof q, it->name);
	draw_shelf(a);
	ui_scrim(a->r, 0);
	confirm_preview(a, it->known && it->folder[0] ? CQ_APP_REMOVE_FOLDER : CQ_APP_REMOVE, q);
}

void apps_said_preview(app *a, const char *word)
{
	sysview *v = &a->view[a->sys_cursor];
	const char *name = v->list.count ? sv_game(v, v->cursor)->title : "";

	/* Stopped App's question, where the image has the store (11.105) */
	if (!strcmp(word, "stopped-ask")) {
		store_stopped_preview(a, v->list.count ? apps_item(sv_game(v, v->cursor)) : NULL);
		return;
	}
	draw_shelf(a);
	if (!strcmp(word, "removing")) hometoast_wait(TOASTART_TRASH, T(S_APPS_REMOVING));
	else if (!strcmp(word, "removed")) removed_say(1800000ull);
	else if (!strcmp(word, "failed")) remove_failed();
	else app_unstarted(name, !strcmp(word, "broken"), "");
}

/* ---- the keys ----------------------------------------------------------------- */

bool apps_keys(app *a, sysview *v)
{
	const game_entry *g;
	int o;

	if (v->list.count <= 0 || v->cursor < 0 || v->cursor >= v->list.count) return false;
	g = sv_game(v, v->cursor);
	o = shelf_owner(a, a->sys_cursor, v->cursor);
	if (g->folder || !is_apps(&a->sys.systems[o])) return false;
	if (a->in.pressed[IN_ACCEPT]) {
		apps_open(a, o, g);
		return true;
	}
	if (a->in.pressed[IN_X]) {
		/* The store's entry has nothing more: a press nobody can act on
		 * still gets its sound */
		if (apps_is_store(g)) uisound_play(DS_SOUND_DENY);
		else apps_more(a, o, g);
		return true;
	}
	/* Y starts a game over; an app has nothing to start over from */
	if (a->in.pressed[IN_Y]) {
		uisound_play(DS_SOUND_DENY);
		return true;
	}
	return false;
}

/* ---- once a pass ---------------------------------------------------------------- */

/* The store's engine and the packs' files, once the start is over: what
 * zystore ended, an ask for files that came back, and the work the shelf's
 * read left for its moment */
static void apps_tick_store(app *a)
{
	/* zystore ended something that changes an app or what the store says
	 * of one (an update by itself, state.txt written again): read again */
	if (apps_store_has()) {
		stq_tick();
		if (g_shelf_gen != stq_gen_apps()) {
			refresh_apps_shelf(a);
			redraw_now();
		}
	}

	if (SDL_AtomicGet(&g_extract_done)) {
		extract_job *j = g_extract_job;

		SDL_WaitThread(g_extract, NULL);
		g_extract = NULL;
		g_extract_job = NULL;
		SDL_AtomicSet(&g_extract_done, 0);
		/* What the thread did not come to is asked for again */
		for (int i = j ? j->done : 0; j && i < j->n; i++) tried_not(j->id[i]);
		free(j);
		if (apps_has()) refresh_apps_shelf(a);
		tried_keep();
	}
	/* The work the shelf's read left, at its moment: not before the home's
	 * first frame, not in the seconds after it, not around a game */
	if (g_late_ask && !g_extract && late_work_may()) {
		g_late_ask = false;
		if (apps_has()) {
			extract_ask();
			stq_shelf_built();
		}
	}
}

void apps_tick(app *a)
{
	int at;

	/* Before the start is over (src/panel.h: the home's first frame and
	 * the seconds after it) this asks nothing of the store, the card or
	 * the system's file: it only compares the look's number below, which
	 * is memory. So a start pays nothing here for apps. */
	if (late_work_start_over()) apps_tick_store(a);
	at = shelf_apps_at(a);
	/* Corners or the accent changed: the plates are made again, as cards
	 * are after a change of theme. The shelf's own, and Recents' copies. */
	if (g_look_made != look_gen()) {
		g_look_made = look_gen();
		for (int s = 0; s < a->sys.count; s++) {
			sysview *v = &a->view[s];

			if (s != at && !v->owner) continue;
			for (int i = 0; v->tex && i < v->list.count; i++)
				if (v->tex[i] && is_apps(&a->sys.systems[shelf_owner(a, s, i)])) {
					SDL_DestroyTexture(v->tex[i]);
					v->tex[i] = NULL;
					/* and what the Grid kept of it (src/gamegrid.h) */
					gg_drop(&v->gart, i);
				}
		}
		redraw_now();
	}
}
