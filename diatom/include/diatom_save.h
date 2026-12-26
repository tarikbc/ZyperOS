/* SPDX-License-Identifier: GPL-3.0-only */
/* Where a game's battery save is: <folder>/<the ROM's file name without its
 * last extension><ext>, so "Saves/Game Boy Color/Pokemon Gold.srm" for
 * ".../Game Boy Color/Pokemon Gold.gbc", and its clock the same name with
 * ".rtc". Diatom names its files with it (src/save.c), and ZyperOS's
 * launcher, which compares a game's save with the one its auto state was
 * made with before it starts the game, finds the file with it too, so the
 * two never name different files. The folder is the one the launcher hands
 * Diatom for the game (RUN saves=, or --saves), or --save's.
 *
 * Plain C, header only, no libretro: the launcher includes it as it is. */
#ifndef DIATOM_SAVE_H
#define DIATOM_SAVE_H

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* Into `out` (`n` bytes); false when it does not fit */
static inline bool diatom_save_file(char *out, size_t n, const char *folder,
                                    const char *rom_path, const char *ext)
{
	const char *base = strrchr(rom_path, '/'), *dot;
	int w;

	base = base ? base + 1 : rom_path;
	dot  = strrchr(base, '.');
	w = snprintf(out, n, "%s/%.*s%s", folder ? folder : ".",
	             dot ? (int)(dot - base) : (int)strlen(base), base, ext);
	return w >= 0 && (size_t)w < n;
}

/* What the card says of the name `path`: 1 there (`st` filled), 0 no such
 * file, -1 it can't say, a folder it can't look into (EIO). That is not "no
 * such file": the game would go on from an older save, or from none, in
 * another folder. A name too long for the card is no file's */
static inline int diatom_save_look(const char *path, struct stat *st)
{
	if (!stat(path, st)) return 1;
	return errno == ENOENT || errno == ENOTDIR || errno == ENAMETOOLONG ? 0 : -1;
}

/* Whether a game's battery save is at `srm`: under its own name, or written
 * whole beside it with that name still to come (src/save.c, which gives it
 * the name as the game starts). Who chooses between two folders asks this and
 * not for the name alone. `other`, NULL for none, is the game's save in the
 * other folder: a file with its name still to come and shorter than that one
 * is a part, a first save not written whole, and not the game's save. Where
 * the card can't say, it is there: Diatom then reads none, says so, and
 * writes none until the card can */
static inline bool diatom_save_there(const char *srm, const char *other)
{
	char tmp[1100];
	struct stat st, o;
	int r;

	if (diatom_save_look(srm, &st)) return true;
	if (snprintf(tmp, sizeof tmp, "%s.tmp", srm) >= (int)sizeof tmp ||
	    !(r = diatom_save_look(tmp, &st))) return false;
	if (r < 0) return true;
	if (!S_ISREG(st.st_mode) || st.st_size <= 0) return false;
	return !other || stat(other, &o) || st.st_size >= o.st_size;
}

/* The `i`th (from 1) name beside a battery save `srm` for a file that was
 * moved aside whole, as the game did not get all of it (src/save.c):
 * "Pokemon Gold.srm.unread", then ".srm.unread2" and on, the first free one
 * taken, so none is ever written over. Theirs too: Delete Game, Rename, and
 * Sync, which leaves them on their card (src/syncfolders.c). */
#define DIATOM_SAVE_ASIDE_MAX 100
static inline bool diatom_save_aside(char *out, size_t n, const char *srm, int i)
{
	int w = i == 1 ? snprintf(out, n, "%s.unread", srm) : snprintf(out, n, "%s.unread%d", srm, i);

	return w >= 0 && (size_t)w < n;
}

/* The `i` of a file's name `file` in the save's folder, 0 for any other file.
 * One of them can be gone with those after it still there */
static inline int diatom_save_aside_of(const char *file, const char *srm)
{
	const char *leaf = strrchr(srm, '/');
	size_t l;
	int i;
	char nth[8];

	leaf = leaf ? leaf + 1 : srm;
	l = strlen(leaf);
	if (strncasecmp(file, leaf, l) || strncasecmp(file + l, ".unread", 7)) return 0;
	file += l + 7;
	if (!*file) return 1;
	i = atoi(file);
	snprintf(nth, sizeof nth, "%d", i > 1 && i < DIATOM_SAVE_ASIDE_MAX ? i : 0);
	return strcmp(nth, file) ? 0 : atoi(nth);
}

/* The hidden name beside a battery save `srm` for one that was written after
 * it and has not got its name (src/save.c): ".Pokemon Gold.srm.unread-newer".
 * One, the last. Nothing says whether every byte of it
 * is there, so the save stays the save. Delete Game and Rename take it along;
 * Sync leaves it, as every .srm.unread. Not src/leftover.h's ending: a file
 * named so may be another's data, and nothing removes or replaces it */
static inline bool diatom_save_newer(char *out, size_t n, const char *srm)
{
	const char *leaf = strrchr(srm, '/');
	int w;

	leaf = leaf ? leaf + 1 : srm;
	w = snprintf(out, n, "%.*s.%s.unread-newer", (int)(leaf - srm), srm, leaf);
	return w >= 0 && (size_t)w < n;
}

#endif
