/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DLCARD2_H
#define ZYPEROS_DLCARD2_H
/* A download's part on the second card (MENU > Downloads, DESIGN.md 11.53
 * and "A second card").
 *
 * Each run of the downloads - covers, names and videos (src/artscrape.h),
 * achievement sets (src/radl.h), cheats (src/cheatsdl.h) - takes the second
 * card's games after the system card's, in the same run, and puts each
 * game's files where the game's own pages put them: its cover and its video
 * in .media beside it and its achievement set in .cheevos beside it, on its
 * own card through src/card2io.h (a download comes to RAM and is copied on);
 * its names in the library under its own folder, as its shelf reads them;
 * its cheats in the system card's Cheats/<folder of its system>, where the
 * in-game list reads them. Only the games on the shelves: a copy the system
 * card has too is that copy's (src/card2lib.h), so it is left out.
 *
 * The card can leave while a run goes on (pulled, ejected, lent to Flash
 * Drive, another card put in): a run asks `there` before each system and
 * each step of the card's part, and once it says no, that part ends there,
 * a request on its way for it dropped, and the run goes on with what is
 * left on the system card. The next Download, with the card back, starts
 * from what is still missing.
 *
 * Each run takes it once, as it begins (art_card2, radl_card2,
 * cheats_card2: for the next begin only), so a run that did not ask for it
 * never reads the second card. No SDL: the checks link the runs alone. */
#include "config.h"
#include "library.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

typedef struct dl_card2 {
	char root[LIB_PATH];       /* its games root (card2_games_root); "" for none */
	char sys_roms[LIB_PATH];   /* the system card's: where a copy of a game there too is */
	int n;
	struct {
		char tag[8];           /* the system (systems.cfg's tag) */
		char folder[LIB_NAME]; /* a folder its shelf reads on the second card */
	} s[LIB_SHELF_FOLDERS];    /* a system's own first, then its siblings (src/library.h) */
	/* Whether the card is still the one the run began with, in its slot,
	 * with room to write; NULL for always (a check's card) */
	bool (*there)(void);
} dl_card2;

/* The `k`th folder of system `tag` on the second card, from 0, NULL past
 * the last: at 0, when it has none of its games (or there is no second
 * card) */
static inline const char *dl_card2_folder(const dl_card2 *c, const char *tag, int k)
{
	for (int i = 0; c && c->root[0] && i < c->n; i++)
		if (!strcmp(c->s[i].tag, tag) && k-- == 0) return c->s[i].folder;
	return NULL;
}

/* Whether the run's part on the second card goes on */
static inline bool dl_card2_there(const dl_card2 *c)
{
	return c && c->root[0] && (!c->there || c->there());
}

/* The system card's folder `key` for a system, as a path: where a copy of
 * one of its second card's games is looked for */
static inline bool dl_card2_twin_dir(const dl_card2 *c, const char *key, char *out, size_t n)
{
	return c && c->sys_roms[0] && key && key[0] &&
	       snprintf(out, n, "%s/%s", c->sys_roms, key) < (int)n;
}

/* Whether `file`, a game's launch path in its folder, is in `twin` (a
 * dl_card2_twin_dir) too, or in a sibling of it: the system card's copy is
 * then the game, as the library has it (card2_twin_folder), and a run leaves
 * the second card's out. "" or NULL: no copy anywhere. */
static inline bool dl_card2_has_twin(const char *twin, const char *file)
{
	const char *slash = twin ? strrchr(twin, '/') : NULL, *f;
	char p[LIB_PATH * 3], home[LIB_NAME];
	struct stat st;

	if (!slash) return false;
	lib_folder_home(slash + 1, home, sizeof home);
	for (int k = 0; (f = lib_shelf_folder(home, slash + 1, k, NULL)); k++)
		if (snprintf(p, sizeof p, "%.*s/%s/%s", (int)(slash - twin), twin, f, file) < (int)sizeof p &&
		    stat(p, &st) == 0)
			return true;
	return false;
}

/* The games of a folder's listing that are another folder's on the shelf,
 * and so none of a run's or a count's there: on the second card, one the
 * system card has too (`twin`, a dl_card2_twin_dir; "" on the system card);
 * on either, one a folder of the same system before it has (`before`, `n` of
 * them under the same root: src/library.h, "The folders of one shelf") */
typedef struct dl_apart {
	char twin[LIB_PATH];
	const char *before[LIB_SIBS + 1];
	int n;
} dl_apart;

/* For system `s`'s `k`th folder, on the second card with `c`, else on the
 * system card; false when there is no way to say */
static inline bool dl_apart_of(dl_apart *a, const system_cfg *s, const dl_card2 *c, int k)
{
	const char *f;

	a->twin[0] = '\0';
	a->n = 0;
	if (c && !dl_card2_twin_dir(c, s->folder, a->twin, sizeof a->twin)) return false;
	while (a->n < k && a->n <= LIB_SIBS &&
	       (f = c ? dl_card2_folder(c, s->tag, a->n) : lib_shelf_folder(s->home, s->folder, a->n, NULL)))
		a->before[a->n++] = f;
	return true;
}

/* Those games taken out of the listing `l` of a folder under `root`, in
 * place, `exts` its system's. No read for a system with one folder. */
static inline void dl_apart_drop(game_list *l, const dl_apart *a, const char *root, const char *exts)
{
	int keep = 0;

	if (!l || !a) return;
	for (int k = 0; k < l->count && a->twin[0]; k++) {
		if (dl_card2_has_twin(a->twin, l->items[k].file)) continue;
		if (keep != k) l->items[keep] = l->items[k];
		keep++;
	}
	if (a->twin[0]) l->count = keep;
	for (int k = 0; k < a->n && l->count > 0; k++) {
		game_list b;
		const game_list *had = &b;

		memset(&b, 0, sizeof b);
		lib_scan_listing(root, a->before[k], exts, &b);
		lib_drop_doubles(l, &had, 1);
		lib_free(&b);
	}
}

#endif
