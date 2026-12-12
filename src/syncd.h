/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCD_H
#define ZYPEROS_SYNCD_H

/* Sync (DESIGN.md 11.80): saves, states and the chosen settings kept the
 * same on a player's handhelds, phone and computer, on Syncthing
 * (package/syncthing in plastron), behind ZyperOS's own screens
 * (src/sync_screen.h). Off until the player turns it on: a card that never
 * opens MENU > Connections > Sync changes nothing and starts nothing.
 *
 * The engine. Syncthing runs as the launcher's child while Sync is on and
 * the handheld is on the home with a network (src/syncrule.h), its
 * configuration, keys and database in .userdata/<handheld>/sync (each
 * handheld its own device), its web page and REST API on 127.0.0.1 alone
 * with a key made here (src/stapi.h); its log in logs/syncthing.log. It is
 * the first thing the kernel takes back if a game needs the memory
 * (oom_score_adj 1000): it is started again on the home.
 *
 *   a game starts   the newer save of it from another device first, while
 *                   the loading picture says so (B plays without it); two
 *                   saves of it met, the player picks (src/syncconfl.h);
 *                   then the process is stopped (SIGSTOP): no CPU at all
 *                   while the game runs, so no frame is ever lost to it
 *   a game ends     the process goes on (SIGCONT), Favorites, Play Time and
 *                   the settings written out (src/synclists.h,
 *                   src/syncgroups.h), and the game's folders scanned at
 *                   once, so its save leaves as it ends
 *   on the home     Syncthing works as files change and devices appear;
 *                   the launcher reads its events a second apart for the
 *                   top bar's mark and MENU's row (src/syncrule.h)
 *
 * Syncthing's defaults stay for the rest: global discovery, relays and NAT
 * traversal on, so two devices paired once find each other from any
 * network, always over TLS from end to end; usage and crash reports off;
 * every folder versioned (Staggered, 30 days).
 *
 * Pairing two handhelds (my pick: Compare a Code): the handhelds with Sync
 * on hear each other on the Wi-Fi by a datagram of the launchers' own
 * (SYNCD_BEACON_PORT: who is here, with its device ID and its name, which
 * Syncthing's own local discovery does not carry). One adds the other's
 * device; the other's Syncthing sees it ask (its pending devices, the ID
 * proved by TLS) and its launcher asks the player, both showing the six
 * digits of src/syncpair.h; A on each shares the folders both ways. A phone
 * or a computer (my pick: Find It on the Wi-Fi): the devices Syncthing's
 * local discovery heard, less the handhelds; the one chosen is added and
 * its Syncthing asks there, Add for the device and Add for each folder. */

#include <stdbool.h>
#include <stddef.h>

#include "syncconfl.h"
#include "syncgroups.h"
#include "syncrule.h"

#define SYNCD_PORT        8384     /* Syncthing's GUI port, on 127.0.0.1 only */
#define SYNCD_BEACON_PORT 56398    /* the launchers' word to each other, beside the Link Cable's */
#define SYNCD_DEVICES     16
#define SYNCD_NEAR        8
#define SYNCD_NAME        64
#define SYNCD_ID          64

/* The launcher's facts at a pass (src/syncrule.h's sync_facts, the game's
 * own flag kept here) */
typedef struct {
	bool radio, network, charging, hot;
	int battery;
} syncd_facts;

/* At the start: this handheld's name ("Pixel 2 7F2A", the Link Cable's),
 * whether the image has Syncthing, and the card's systems (their Roms
 * folders' names, whose save folders Sync may make, and their cores,
 * "mgba, gpsp", which the states' folder lists) */
void syncd_init(const char *name, bool engine, const char *const *systems, const char *const *cores, int nsys);

/* Every pass out of a game (tick_theme's): the engine started, continued
 * or stopped as the facts say; its events read a second apart; the
 * pairing's datagrams. True when what the row or the mark say changed
 * (a redraw). */
bool syncd_tick(const syncd_facts *f, unsigned now_ms);

/* MENU's switch: on starts it (at the next pass), off stops the process
 * (its config and the card's files stay) */
bool syncd_on(void);
void syncd_set_on(bool on);
/* Whether the image has the engine: the row is there only then */
bool syncd_engine(void);
sync_run syncd_run(void);

/* What Syncs' switches (src/syncgroups.h): the folders shared follow */
unsigned syncd_groups(void);
void syncd_set_group(sync_group g, bool on);

/* The row's words and the top bar's mark */
void syncd_value(char *out, size_t n);
sync_mark syncd_mark(int *pct);

/* ---- the devices --------------------------------------------------------- */

typedef struct {
	char id[SYNCD_ID];
	char name[SYNCD_NAME];
	char via[SYNCD_NAME];   /* the computer that introduced it, by name; "" for one paired here */
	bool connected;
	long long seen;         /* unix time this one last saw it connected, 0 never */
} syncd_device;

int  syncd_devices(syncd_device *out, int max);
/* Stop syncing with one: out of Syncthing's devices; the files stay */
bool syncd_device_remove(const char *id);
const char *syncd_self_name(void);
const char *syncd_self_id(void);

/* ---- pairing a handheld --------------------------------------------------- */

typedef enum {
	SYNCD_PAIR_NONE,
	SYNCD_PAIR_ASKED,      /* this one picked the other; the code is shown here */
	SYNCD_PAIR_WAITING,    /* A here; waiting for the other's */
	SYNCD_PAIR_DONE,       /* both said yes */
	SYNCD_PAIR_REFUSED     /* the other said no, or this one did */
} syncd_pair_state;

/* The handhelds with Sync on that answered on this Wi-Fi (a datagram is
 * sent asking as this is called, at most a second apart) */
int  syncd_near(syncd_device *out, int max);
/* Pick one of them: its device added, its launcher told */
bool syncd_pair_pick(const char *id);
/* A on the code's page here; B anywhere (no) */
void syncd_pair_yes(void);
void syncd_pair_no(void);
syncd_pair_state syncd_pair_now(char *name, size_t nn, char *code, size_t cn);
/* Another handheld asks this one (its Syncthing saw it, and its launcher
 * said so): its name and the code; false for none */
bool syncd_incoming(char *name, size_t nn, char *code, size_t cn);

/* ---- a phone or a computer ----------------------------------------------- */

typedef struct {
	char id[SYNCD_ID];
	char addr[48];          /* its address on the Wi-Fi, for its row */
} syncd_hub;

int  syncd_hubs(syncd_hub *out, int max);
bool syncd_hub_add(const char *id);
/* It reached this one (its Syncthing added this handheld): its name, which
 * Syncthing takes from its hello; the player accepts it by that name, and
 * only then are the folders shared with it (src/syncpeers.h) */
bool syncd_hub_connected(char *name, size_t n);
bool syncd_hub_accept(void);
/* Accepted, and connected */
bool syncd_hub_linked(char *name, size_t n);
void syncd_hub_stop(void);

/* ---- pairing from away (a computer or a phone on another network) ------- *
 * Pair From Away shows this handheld's device ID as a QR code (and as text
 * behind X): the player adds it in Syncthing there (Add Remote Device), and
 * once that device reaches this one, over global discovery or a relay, it
 * is a pending device here and the page asks. Accepted, it is added as the
 * handhelds' introducer, as a computer found on the Wi-Fi is. */
bool syncd_away_pending(char *id, size_t in, char *name, size_t nn);
bool syncd_away_accept(const char *id, const char *name);
void syncd_away_dismiss(const char *id);
/* Syncthing up and answering: the pages that add a device need it */
bool syncd_ready(void);
/* Its process, 0 for none (tools/syncd-check.c reads its state) */
long syncd_engine_pid(void);

/* ---- a game's edges ------------------------------------------------------- */

/* A game of a system whose Roms folder is `folder`: the folder its battery
 * save is in. <card>/Saves/<folder> where it is there already, or Sync
 * syncs saves (the folder made, its save copied in from Saves/ the first
 * time: src/syncsaves.h); else <card>/Saves, as always. */
void syncd_save_dir(const char *folder, const char *stem, char *out, size_t n);

/* Before the start: is a newer copy of the game's save or state on its way
 * from a device this one reaches? Its name and how far, 0 to 100 (-1 not
 * known). False when there is nothing to wait for. */
bool syncd_fetching(const char *folder, const char *stem, const char *state_base, char *from, size_t fn,
                    int *pct);
/* Two saves of the game met: both, newer first, each with where it was
 * made (the device's name) and how long that device played the game */
typedef struct {
	syncconfl_file f;
	char where[SYNCD_NAME];
	long played_s;
} syncd_conflict;
bool syncd_conflict_find(const char *folder, const char *stem, const char *tag, const char *file,
                    syncd_conflict out[2]);
bool syncd_conflict_pick(const char *folder, const char *stem, const char *keep);

/* The game runs: the process stopped. Ends: it goes on, and the game's
 * files are scanned at once (`folder` its system's, `state_base` its states'
 * names' start) */
void syncd_game_begin(void);
void syncd_game_end(const char *folder);
/* The shelf's own pass: a game that ended by a way that did not say so
 * (it never started) ended */
void syncd_game_over(void);

/* Power off: Syncthing told to stop, and waited for, so its database is
 * whole */
void syncd_quit(void);

/* What the last merge brought from the others, a group a bit, taken once:
 * the launcher reloads what it shows (src/sync_screen.c) */
unsigned syncd_changed_take(void);

/* A shot's made-up state (--sync KIND, src/sync_screen.h's sync_shot):
 * nothing started and nothing asked, three devices, two handhelds near, two
 * computers heard, and the pairing, the row's words as KIND says */
void syncd_shot(const char *kind);

#endif
