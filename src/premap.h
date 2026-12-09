/* SPDX-License-Identifier: GPL-3.0-only */
/* The cores Diatom maps ahead of any game: the home's (DESIGN.md 11.75).
 *
 * Diatom keeps every core it opens mapped until it exits, so a game's second
 * start skips the dlopen and retro_init, and it maps cores ahead of the first
 * game once the launcher has drawn (its PREMAP), so the first start skips them
 * too: a cold dlopen is 10-179 ms by the core (diatom/src/core.c). Until
 * 2026-12-03 that was every core on the card, memory on a handheld that never
 * plays most of those systems (moroboshi69 on the Discord). My decision
 * that day (option B), as lean as it can be, with no core mapped for a
 * system with no games: the cores of the systems on the home, which have
 * games on the card and are not turned off in MENU > Display > Home Systems
 * (src/homesys.h). And my second the same day (#621): the cores of the
 * games on Recents and Favorites too, whatever home.hidden says of their
 * systems, as a system turned off keeps its games there. A game of any other
 * system starts as before; its core opens at its RUN, cold, and stays open
 * after.
 *
 * The list, in the order Diatom maps it, so the likeliest are first: the cores
 * of Recents' games, as the shelf has them (the game played last first), then
 * Favorites', each its own core or its system's, on the home or not; then each
 * system on the home in the home's order, its chosen core (MENU > Core,
 * core.<TAG>) and then the cores its games have of their own
 * (core.<TAG>.<file>, the Link Cable's Gambatte). Each core once; never a port
 * or a program ("port", "run:..."), which Diatom does not run. A Recents or
 * Favorites shelf turned off itself has no games to give.
 *
 * Plain C, no SDL and no database: src/premap_home.c gathers the home and
 * sends the list, and tools/premap-check.c holds this. */
#ifndef ZYPEROS_PREMAP_H
#define ZYPEROS_PREMAP_H

#include <stdbool.h>
#include <stddef.h>

/* The list's bytes with its end: Diatom's PREMAP cores= takes 1024
 * (diatom/src/diatom.h, diatom_msg.cores). A full card's every core, the 36
 * config/systems.cfg names (2026-12-03), is 350; past this, a core is left
 * out and opens at its RUN. */
#define PREMAP_LIST 1024

typedef struct {
	char names[PREMAP_LIST];   /* "fceumm,mgba", "" for none */
	int  n;
} premap_list;

/* A system as the home has it: its tag, the core it runs on now (the chosen
 * one), and whether it is on the home (games, and not turned off) */
typedef struct {
	const char *tag;
	const char *core;
	bool        home;
} premap_sys;

/* A game: its system's index in the premap_sys array, and its own core, NULL
 * or "" for its system's */
typedef struct {
	int         sys;
	const char *core;
} premap_game;

void premap_clear(premap_list *l);
/* `core` as config/systems.cfg names it, added at the end: false for a port,
 * a program, no name, one in already, or no room */
bool premap_add(premap_list *l, const char *core);
bool premap_has(const premap_list *l, const char *core);

/* The list for a home: `first` the games of Recents then Favorites, in their
 * shelves' order, each taken whether its system is on the home or not; `own`
 * the games that have a core of their own, any order, taken only for a
 * system on the home */
void premap_build(premap_list *out, const premap_sys *sys, int nsys,
                  const premap_game *first, int nfirst,
                  const premap_game *own, int nown);

#endif
