/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCGROUPS_H
#define ZYPEROS_SYNCGROUPS_H

/* What Syncs (DESIGN.md 11.81): one switch a group, each handheld its own
 * (two handhelds may well want two themes). On as Sync starts: Saves,
 * States, Favorites and Play Time, Theme and Look, Sounds and Music,
 * Language and Clock, Game Options and Cheats. Off: Wi-Fi Networks and
 * Accounts (the saved networks' passwords, RetroAchievements' and
 * ScreenScraper's sign-ins), which the player turns on knowingly.
 *
 * Never synced, and no switch says otherwise: what is one handheld's own
 * because its hardware is (the display and the panel, the sticks'
 * calibration, LED Lights, brightness and volume, hotkeys and button maps,
 * shaders and scaling, the battery and Charge Limit, USB, Bluetooth,
 * rumble, the sound's output and its equalizer, Developer Mode, Sync's own
 * switches). A setting is synced only when a group below names it.
 *
 * The settings travel as Favorites do (src/synclists.h): each handheld
 * writes the settings of its groups that are on as a small text file of its
 * own, each with the time it last changed here, in Sync's settings folder
 * (and the private ones in a folder of their own, shared only while that
 * group is on); each reads the others', and a newer value of a group on
 * here replaces its own. Escaped: a tab "\t", a line break "\n", a
 * backslash "\\".
 *
 *   zyperos-settings<TAB>1
 *   name<TAB>Brick 0C11
 *   model<TAB>brick
 *   set<TAB><group><TAB><D or L><TAB><key><TAB><unix time><TAB><1 or 0><TAB><value>
 *
 * The cores' options ("coreopt.") and the core a system or a game plays on
 * ("core.") are taken only from a handheld of the same model (its device
 * id, src/device/<id>_profile.c): each model's profile tunes the cores'
 * defaults for its own screen and chip, and a core chosen on one may not
 * be on another. A file with no model line gives none of them. The cheats
 * that are on ("cheats.") and the Super Game Boy's ("sgb.") come from all.
 *   wifi<TAB><ssid><TAB><key_mgmt><TAB><psk as wpa_supplicant writes it>
 *
 * D is the handheld's database (zyperos.db), L the card's library
 * (library.db); 0 a setting gone back to its default. No SDL:
 * tools/sync-check.c holds the groups, the merge and the networks. */

#include <stdbool.h>
#include <stddef.h>

#include "db.h"

typedef enum {
	SG_SAVES,
	SG_STATES,
	SG_LISTS,      /* Favorites and Play Time */
	SG_LOOK,       /* Theme and Look */
	SG_SOUND,      /* Sounds and Music */
	SG_LANG,       /* Language and Clock */
	SG_GAMEOPTS,   /* Game Options and Cheats */
	SG_PRIVATE,    /* Wi-Fi Networks and Accounts */
	SG_COUNT
} sync_group;

/* The group's word in the files and its switch's key in the handheld's
 * database ("sync.<word>"); whether it is on as Sync starts */
const char *syncgroups_word(sync_group g);
bool syncgroups_default(sync_group g);
/* The switches as they are here: a bit a group */
unsigned syncgroups_mask(db *dev);
void syncgroups_set(db *dev, sync_group g, bool on);

/* The group a setting is in, by its database and key, or SG_COUNT for one
 * that is never synced */
sync_group syncgroups_of(bool library, const char *key);

typedef struct {
	int changed[SG_COUNT];   /* settings the others changed here, a group */
	int networks;            /* Wi-Fi networks this handheld did not have */
	bool wrote;
} syncgroups_result;

/* A saved Wi-Fi network, as wpa_supplicant.conf writes it */
#define SYNCGROUPS_NETS 32
typedef struct {
	char ssid[33];
	char key_mgmt[32];
	char psk[80];        /* as written: "a passphrase" in quotes, or 64 hex digits; "" open */
} sync_net;

/* The networks of a wpa_supplicant.conf's text; how many */
int syncgroups_wpa_parse(const char *text, sync_net *out, int max);

/* One pass, at Sync's edges: this handheld's settings of the groups on in
 * `mask` against its file in `dir` (`self`.txt), the others' files read,
 * newer values of those groups set here, and this one's file written again
 * when its text changes. `nets`/`nnets` are this handheld's saved networks
 * (SG_PRIVATE only, else NULL); a network another handheld has and this one
 * lacks goes into `add` (at most SYNCGROUPS_NETS, `nadd`) for the caller to
 * save (wifi_remember). */
bool syncgroups_merge(db *dev, db *lib, unsigned mask, const char *dir, const char *self,
                      const char *name, const char *model, long long now, const sync_net *nets, int nnets,
                      sync_net *add, int *nadd, syncgroups_result *out);

/* A setting taken only from a handheld of the same model ("coreopt.",
 * "core.") */
bool syncgroups_model_bound(const char *key);

#endif
