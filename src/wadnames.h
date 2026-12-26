/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_WADNAMES_H
#define ZYPEROS_WADNAMES_H

/* The names of Doom's games, whose files are named for the engine and not
 * for a reader: "freedoom1.wad" is Freedoom: Phase 1. PrBoom and every mod
 * look an IWAD up by that file name (libretro-prboom's find_iwad lists), so
 * the file can't be named better; the shelf names it instead, where nothing
 * else does (lib_display_title). A WAD that isn't here, a mod above all, goes
 * by its file. */

#include <stddef.h>
#include <string.h>
#include <strings.h>

/* The name of the game whose launch path is `file`, or NULL */
static inline const char *wad_title(const char *file)
{
	static const struct { const char *stem, *title; } W[] = {
		{ "doom1",     "Doom (Shareware)" },
		{ "doom",      "Doom" },
		{ "doomu",     "The Ultimate Doom" },
		{ "doom2",     "Doom II: Hell on Earth" },
		{ "doom2f",    "Doom II: L'Enfer sur Terre" },
		{ "tnt",       "Final Doom: TNT: Evilution" },
		{ "plutonia",  "Final Doom: The Plutonia Experiment" },
		{ "freedoom1", "Freedoom: Phase 1" },
		{ "freedoom2", "Freedoom: Phase 2" },
		{ "freedoom",  "Freedoom" },
		{ "freedm",    "FreeDM" },
		{ "chex",      "Chex Quest" },
		{ "heretic1",  "Heretic (Shareware)" },
		{ "heretic",   "Heretic" },
		{ "hexen",     "Hexen: Beyond Heretic" },
		{ "blasphem",  "Blasphemer" },
	};
	const char *base = strrchr(file, '/'), *dot;
	size_t i;

	base = base ? base + 1 : file;
	dot = strrchr(base, '.');
	if (!dot || (strcasecmp(dot, ".wad") && strcasecmp(dot, ".iwad"))) return NULL;
	for (i = 0; i < sizeof W / sizeof W[0]; i++)
		if (strlen(W[i].stem) == (size_t)(dot - base) &&
		    !strncasecmp(W[i].stem, base, (size_t)(dot - base)))
			return W[i].title;
	return NULL;
}

#endif
