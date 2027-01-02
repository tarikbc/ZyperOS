/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_APPS_SCREEN_H
#define ZYPEROS_APPS_SCREEN_H

/* The Apps shelf (DESIGN.md 11.102, 11.105; docs/apps.md): installed apps as
 * a system on the home, before MP4, where the system starts apps (its "has"
 * line says `apps`, plat_system_has: what the image carries, less what the
 * running kernel cannot do, which launch.sh asks at each start; never a
 * handheld's name). src/appshelf.h reads the card; this is the launcher's side of it:
 * the shelf's entries, each icon as a cover, the line under a name, A and
 * X, an app's details with Remove App, and the files asked of zyapp for an
 * app that has none beside its pack yet.
 *
 * The shelf is a games shelf: its row, its Grid and its List are the
 * shelves' own (src/games.h, src/gamegrid.h, src/gamelist.h), an icon where
 * a cover is, square as an album's. No Video view: an app has no snap. */
#include "app.h"
#include "appshelf.h"
#include "keyhints.h"
#include "panel.h"      /* menu_style: a question over a screen of its own */

#include <stdbool.h>
#include <stddef.h>

/* Whether this system starts apps, and whether it has the store (its "has"
 * line says `store`: an image with the store's engine and its key; the
 * store's entry is drawn and reached only there) */
bool apps_has(void);
const char *apps_first_list(void);
void apps_receive(app *a);
/* Whether the card's apps may be read for File Transfer's places: 1, 0, or -1
 * while launch.sh has not said it yet. It may know that before the home has
 * its Apps shelf: apps_has follows on the shelf's next pass, and no pass of
 * the shelf's comes while a page is open over it. */
int  apps_folders(void);
bool apps_store_has(void);
/* Whether this handheld starts no apps yet, as the start said it (the "has"
 * line says `apps-closed`, which launch.sh writes where its answer is no):
 * Apps is on the home all the same, and behind it is one page that says so
 * (src/store_screen.h's store_open). Nothing of the card's Apps is
 * read there, and nothing is started or fetched. Never with apps_has. */
bool apps_closed(void);
/* Whether a system is Apps, by its tag */
bool is_apps(const system_cfg *s);
/* The shelf's index on the home, or -1 (src/shelfbuild.c) */
int shelf_apps_at(const app *a);
/* The Apps shelf read again from the card, in place: the shelf stood on
 * kept, its cursor on the app it was on or the one that took its place;
 * the home when Apps went with its last app. Recents after it, whose apps
 * are this shelf's. */
void refresh_apps_shelf(app *a);

/* The card's apps as the shelf's entries, the store's first where there is
 * one: a malloc'd list for the shelf to own (lib_free), each app's file its
 * id and its title its name; how many, 0 with nothing to show. The apps
 * themselves are kept here until the next call (apps_item). On a handheld
 * that starts none yet, the first entry alone. Asks zyapp, off
 * the frame, for the files of each app that lacks them. */
int apps_shelf_entries(game_entry **items);
/* The app an entry is, as last read; NULL for the store's entry and for an
 * entry that is no app */
const app_item *apps_item(const game_entry *g);
bool apps_is_store(const game_entry *g);
/* Every app of the last read, in the shelf's order, for the store's
 * Installed tab; how many. Good until the shelf is read again. */
int apps_items(const app_item **out);
/* The store's entry first, whatever the order (as Splore is on its shelf) */
void apps_pin(game_entry *v, int n);
/* How many of a shelf's entries are no app (the store's): 1 or 0 */
int apps_shelf_offers(const app *a, int sys);

/* An entry's icon for slot (s, i): asked of an art worker, or with none
 * made here. False when `g` is not on a shelf of apps' own (owner `o`). */
bool apps_cover_want(app *a, int s, int i, int o, const game_entry *g);
/* The same made now, on the frame, for a screen that cannot wait (the
 * loading screen): the caller's to destroy. NULL for no app. */
SDL_Texture *apps_cover_now(app *a, int o, const game_entry *g, int *w, int *h);

/* What the shelf says of the focused entry (DESIGN.md 11.102): the line
 * under its name in its three colors (`origin` text-dim; `needs` warning,
 * or accent-ink with `needs_ink`), A's word, and on the Apps shelf itself
 * the foot's keys. `is` false: `g` is no app's entry, nothing set. */
typedef struct {
	bool is, store, needs_ink;
	const char *origin, *needs, *a_word;
	key_hint foot[4];
	int nfoot;
} apps_words;
void apps_words_of(app *a, int o, const game_entry *g, apps_words *w);

/* A, X and Y on the focused entry when it is an app's (on Apps, and on
 * Recents): true when the press was its own */
bool apps_keys(app *a, sysview *v);
/* A: the store, an app started (launch_app), or why it does not start */
void apps_open(app *a, int o, const game_entry *g);
/* X: Details, the panel a game's X opens (11.3), for an app: what is known of
 * it in rows, or Details that opens its page in the store, then Favorite,
 * and Remove App last */
void apps_more(app *a, int o, const game_entry *g);
/* Details over the store's list or an app's page in it (`over`'s backdrop,
 * src/store_screen.c, src/store_page.c):
 * Favorite, Open with `open` (an update waits, and the version on the card
 * still opens), Remove App. What it did, for the screen to go on from. */
typedef enum { APPS_MORE_NONE, APPS_MORE_PAGE, APPS_MORE_OPEN, APPS_MORE_REMOVED } apps_more_did;
apps_more_did apps_more_over(app *a, const char *id, bool open, const menu_style *over);
/* Remove App's question and its yes: true when the app went, and a toast
 * says so or why not. For Storage's page too. */
bool apps_remove_ask(app *a, const char *id);
/* The same over a screen of its own (`over`'s backdrop): an app's page */
bool apps_remove_ask_over(app *a, const char *id, const menu_style *over, void *ctx);
/* An app opened by its id, from its page in the store (src/store_page.c):
 * the shelf's own A on it, the Apps shelf's cursor put on it first where it
 * is not, so the shelf comes back on it */
void apps_open_id(app *a, const char *id);

/* Once a pass of the shelf's loop: zyapp's files come, the shelf is read
 * again; a look changed (Corners, the accent), the icons are made again */
void apps_tick(app *a);

/* Why the app asked for last did not start, where launch.sh says it did not
 * (its APP_NO): one line over the shelf, once, by the main loop's first pass
 * after the first frame. False with nothing to say. */
bool apps_no_say(app *a);

/* A on Get Apps is store_open, and Store Page in an app of the store's Details
 * its page (src/store_screen.h) */

/* Host shots: Details with the cursor on Remove App or at its top, and the
 * question, over the shelf, for the app under the cursor */
void apps_more_preview(app *a, bool on_remove);
/* ...and Details over an app's page, which the caller has drawn */
void apps_more_over_preview(app *a, const char *id, bool open);
void apps_remove_preview(app *a);
/* --apps-said WORD: what A says on a broken or a stopped app, Remove App's
 * one frame, and its two messages, over the shelf; stopped-ask, Stopped
 * App's question (src/store_screen.h) */
void apps_said_preview(app *a, const char *word);
extern const char *shot_apps_said;

#endif
