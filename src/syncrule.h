/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCRULE_H
#define ZYPEROS_SYNCRULE_H

/* When Sync's engine may run, and what MENU > Connections > Sync and the top
 * bar say about it (DESIGN.md 11.80; my picks in the Sync lab: Game End and
 * Start, And After a Cut, Needs Wi-Fi).
 *
 * Syncthing runs only on the home: never during a game. As a game starts
 * the launcher stops its process (SIGSTOP), so it takes no CPU at all while
 * the game runs and costs no frame, and continues it (SIGCONT) as the game
 * ends, then asks it to scan that game's files at once: a save leaves as the
 * game ends. It also waits, stopped, while the handheld is off the charger
 * under the Screensaver's 20% line (SAVER_MIN_BATTERY) and while Getting hot
 * shows (src/heat.h), and while there is no network.
 *
 * What it says: the row's value is the state, never "On" (Off, Synced 2 min
 * ago, Syncing 40%, Not finished, Needs Wi-Fi); the top bar's mark is two
 * arrows round a circle while files move, with File Transfer's ring swept as
 * far as they have, and in the warning color, with no ring, after a sync
 * was cut short (Wi-Fi lost mid-file, the other one gone) until it finishes,
 * so nobody picks up the other handheld thinking the save is there.
 *
 * No SDL and no system calls: tools/sync-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	SR_OFF,          /* Sync off: nothing runs, the row says Off */
	SR_NO_ENGINE,    /* this image has no Syncthing: no row at all */
	SR_NEEDS_WIFI,   /* no radio and no other network: the row stays and says why */
	SR_NO_NETWORK,   /* a radio, not joined to any network yet */
	SR_WAIT_BATTERY, /* off the charger under SYNCRULE_MIN_BATTERY */
	SR_WAIT_HEAT,    /* Getting hot shows */
	SR_GAME,         /* a game runs: stopped, no CPU */
	SR_RUN           /* on the home with a network: it runs */
} sync_run;

/* The Screensaver's line (src/saver.h): under it, off the charger, it waits */
#define SYNCRULE_MIN_BATTERY 20

typedef struct {
	bool on;          /* MENU > Sync is On */
	bool engine;      /* the image has Syncthing (plat_system_has("syncthing")) */
	bool radio;       /* a Wi-Fi radio is here (plat_has_wifi) */
	bool network;     /* joined to a network: Wi-Fi, or a phone's USB tethering */
	bool in_game;     /* between a game's start and its end */
	int battery;      /* percent, -1 for not known */
	bool charging;
	bool hot;         /* Getting hot shows (g_heat.hot) */
} sync_facts;

/* What the engine may do with these facts. In this order: no engine, off,
 * a game, no network, the battery, the heat; else it runs. A phone's USB
 * tethering is a network too, so `network` with no radio runs. */
sync_run syncrule_run(const sync_facts *f);

/* Whether the process should be running (SIGCONT) rather than stopped */
bool syncrule_runs(sync_run r);

/* ---- what is moving, as the launcher reads it from Syncthing's events --- */

#define SYNCSTAT_PEERS   8
#define SYNCSTAT_FOLDERS 64

typedef struct {
	char id[64];            /* a device's ID as Syncthing writes it */
	bool connected;
} syncstat_peer;

typedef struct {
	/* Each (folder, device): what that device still needs from this one,
	 * in bytes, and the folder's whole size; and what this one needs */
	struct {
		char folder[64];
		long long remote_need[SYNCSTAT_PEERS];
		long long remote_global[SYNCSTAT_PEERS];
		long long need, global;
		bool syncing;          /* this one pulling (StateChanged syncing) */
	} f[SYNCSTAT_FOLDERS];
	int nf;
	syncstat_peer peer[SYNCSTAT_PEERS];
	int np;
	bool cut;                  /* a sync cut short, not finished since */
	long long last_done;       /* unix time everything last finished, 0 never */
	bool moving_before;
} syncstat;

void syncstat_init(syncstat *s, long long last_done);
/* A device met or lost (DeviceConnected, DeviceDisconnected) */
void syncstat_peer_set(syncstat *s, const char *id, bool connected, long long now);
/* FolderCompletion: `id`'s need of `folder`, of its global bytes */
void syncstat_remote(syncstat *s, const char *folder, const char *id, long long need, long long global,
                     long long now);
/* FolderSummary: this handheld's own need of `folder` */
void syncstat_local(syncstat *s, const char *folder, long long need, long long global, long long now);
/* StateChanged: the folder pulling or not */
void syncstat_state(syncstat *s, const char *folder, bool syncing, long long now);
/* The engine stopped (a game, the network gone, the battery, the heat):
 * whatever was moving is cut short, and every device is gone until the
 * engine meets it again */
void syncstat_halt(syncstat *s, long long now);
/* A folder taken out of the config (its group turned off) */
void syncstat_drop_folder(syncstat *s, const char *folder);

/* Files moving now between this handheld and a device it is connected to */
bool syncstat_moving(const syncstat *s);
/* How far, 0 to 100, across everything moving; -1 when nothing moves */
int  syncstat_pct(const syncstat *s);

/* The top bar's mark: none, the arrows with the ring at `pct`, or the
 * arrows in warning with no ring */
typedef enum { SYNCMARK_NONE, SYNCMARK_RING, SYNCMARK_WARN } sync_mark;
sync_mark syncstat_mark(const syncstat *s, sync_run r, int *pct);

/* MENU's row value for `r` and these files, into `out`: the words come from
 * src/i18n (Off, Needs Wi-Fi, Syncing 40%, Not finished, Synced 2 min ago,
 * Not synced yet, Waiting for Wi-Fi, Waits to charge, Waits to cool down) */
void syncstat_value(const syncstat *s, sync_run r, long long now, char *out, size_t n);

#endif
