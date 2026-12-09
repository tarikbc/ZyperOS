/* SPDX-License-Identifier: GPL-3.0-only */
/* The cores Diatom maps ahead, the home's (src/premap.h): which, in what
 * order, and what is never one. Recents' and Favorites' games count whatever
 * home.hidden says of their systems (#621). The home's systems are given as the
 * launcher's scan leaves them (only systems with games), each on the home
 * unless MENU > Display > Home Systems' word turns it off (src/homesys.h,
 * the same parser the launcher reads home.hidden with). */
#include <stdio.h>
#include <string.h>

#include "../src/homesys.h"
#include "../src/premap.h"

static int checks, failures;

static void ck(int ok, const char *what, const char *got)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s (got \"%s\")\n", what, got ? got : "");
	}
}

/* A system with games on the card: its tag and the core it runs on now */
typedef struct {
	const char *tag, *core;
} card_sys;

/* The list for a card, with `hidden` as home.hidden says it */
static const char *list_for(const card_sys *card, int n, const char *hidden,
                            const premap_game *first, int nfirst, const premap_game *own, int nown)
{
	static premap_list l;
	premap_sys sys[16];
	int i;

	homesys_parse(hidden);
	for (i = 0; i < n; i++)
		sys[i] = (premap_sys){ card[i].tag, card[i].core, homesys_shown(card[i].tag) };
	premap_build(&l, sys, n, first, nfirst, own, nown);
	return l.names;
}

int main(void)
{
	const char *got;

	{
		const card_sys nes[] = { { "FC", "fceumm" } };

		got = list_for(nes, 1, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm"), "a card with only NES games: fceumm, and nothing else", got);
	}
	{
		const card_sys none[1] = { { "FC", "fceumm" } };

		got = list_for(none, 0, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(got, ""), "a card with no games: no core", got);
	}
	{
		const card_sys two[] = { { "FC", "fceumm" }, { "GB", "mgba" } };

		got = list_for(two, 2, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm,mgba"), "NES and Game Boy: both, in the home's order", got);
		got = list_for(two, 2, "GB", NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm"), "the Game Boy turned off the home: its core leaves the list", got);
		got = list_for(two, 2, "PRT,GB", NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm"), "...with other tags in the word too", got);
		got = list_for(two, 2, "FC,GB", NULL, 0, NULL, 0);
		ck(!strcmp(got, ""), "every system off: no core", got);
	}
	{
		/* MENU > Core: the Game Boy on Gambatte. The launcher hands the
		 * chosen core in (core_load writes it into the system) */
		const card_sys gb[] = { { "FC", "fceumm" }, { "GB", "gambatte" } };

		got = list_for(gb, 2, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm,gambatte"), "a system's chosen core, not its default", got);
	}
	{
		/* Adding games of a new system later: the next list has its core */
		const card_sys before[] = { { "FC", "fceumm" } };
		const card_sys after[] = { { "FC", "fceumm" }, { "MD", "genesis_plus_gx" } };
		char was[PREMAP_LIST];

		snprintf(was, sizeof was, "%s", list_for(before, 1, NULL, NULL, 0, NULL, 0));
		got = list_for(after, 2, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(was, "fceumm") && !strcmp(got, "fceumm,genesis_plus_gx"),
		   "games of a new system copied on: its core joins the list", got);
		got = list_for(after, 2, "MD", NULL, 0, NULL, 0);
		ck(!strcmp(got, "fceumm"), "...not when that system is off the home", got);
	}
	{
		const card_sys card[] = { { "FC", "fceumm" }, { "GB", "mgba" }, { "SFC", "snes9x2010" },
		                          { "MD", "genesis_plus_gx" } };
		/* Recents: a Genesis game, then a Game Boy one; Favorites: a SNES
		 * game, then a NES one */
		const premap_game first[] = { { 3, NULL }, { 1, NULL }, { 2, "" }, { 0, NULL } };

		got = list_for(card, 4, NULL, first, 4, NULL, 0);
		ck(!strcmp(got, "genesis_plus_gx,mgba,snes9x2010,fceumm"),
		   "Recents' and Favorites' games first, in their order", got);
		/* #621: a system turned off keeps its games on Recents and
		 * Favorites, and their cores stay mapped */
		got = list_for(card, 4, "MD", first, 4, NULL, 0);
		ck(!strcmp(got, "genesis_plus_gx,mgba,snes9x2010,fceumm"),
		   "a game on Recents of a system off the home: its core still on the list", got);
		got = list_for(card, 4, "MD,GB,SFC,FC", first, 4, NULL, 0);
		ck(!strcmp(got, "genesis_plus_gx,mgba,snes9x2010,fceumm"),
		   "...every system off: Recents' and Favorites' cores alone", got);
		got = list_for(card, 4, "MD,GB,SFC,FC", first, 2, NULL, 0);
		ck(!strcmp(got, "genesis_plus_gx,mgba"),
		   "...and only theirs, no other system's", got);
		{
			/* Favorites: a Game Boy game, then a Game Boy Advance one,
			 * both on mgba, and the Game Boy one again on Recents */
			const card_sys share[] = { { "FC", "fceumm" }, { "GB", "mgba" }, { "GBA", "mgba" } };
			const premap_game twice[] = { { 1, NULL }, { 1, NULL }, { 2, NULL } };

			got = list_for(share, 3, "GB,GBA", twice, 3, NULL, 0);
			ck(!strcmp(got, "mgba,fceumm"),
			   "Recents' and Favorites' games on one core, their systems off: the core once", got);
		}
		{
			const premap_game bad[] = { { -1, NULL }, { 9, NULL }, { 4, NULL } };

			got = list_for(card, 4, NULL, bad, 3, NULL, 0);
			ck(!strcmp(got, "fceumm,mgba,snes9x2010,genesis_plus_gx"),
			   "a game whose system is none of these adds nothing", got);
		}
	}
	{
		/* A game's own core (core.GB.<file>: the Link Cable's Gambatte) */
		const card_sys card[] = { { "FC", "fceumm" }, { "GB", "mgba" } };
		const premap_game own[] = { { 1, "gambatte" } };
		const premap_game first[] = { { 1, "gambatte" } };

		got = list_for(card, 2, NULL, NULL, 0, own, 1);
		ck(!strcmp(got, "fceumm,mgba,gambatte"), "a game's own core, after its system's", got);
		got = list_for(card, 2, NULL, first, 1, own, 1);
		ck(!strcmp(got, "gambatte,fceumm,mgba"), "...first when the game is on Recents", got);
		got = list_for(card, 2, "GB", first, 1, own, 1);
		ck(!strcmp(got, "gambatte,fceumm"),
		   "...its own core still, and not its system's, when its system is off the home", got);
		got = list_for(card, 2, "GB", NULL, 0, own, 1);
		ck(!strcmp(got, "fceumm"),
		   "...and neither when its system is off the home and it is on neither shelf", got);
	}
	{
		/* One core for two systems, ports and programs, a shelf with no core */
		const card_sys card[] = { { "GB", "mgba" }, { "GBA", "mgba" }, { "PRT", "port" },
		                          { "PICO", "run:ZyperOS/pico8.sh" }, { "FAV", "" }, { "P8", "fake08" } };

		got = list_for(card, 6, NULL, NULL, 0, NULL, 0);
		ck(!strcmp(got, "mgba,fake08"),
		   "a core two systems share once; a port, a program and no core never", got);
	}
	{
		premap_list l;
		char name[48];
		int i, added = 0;

		premap_clear(&l);
		ck(!premap_add(&l, "a,b") && !premap_add(&l, "../x") && !premap_add(&l, "a b") &&
		   !premap_add(&l, ".x") && !premap_add(&l, NULL) && !premap_add(&l, "") && l.n == 0,
		   "a name with a comma, a path, a space, or hidden, is no core's", l.names);
		for (i = 0; i < 200; i++) {
			snprintf(name, sizeof name, "core_number_%03d_with_a_long_name", i);
			added += premap_add(&l, name);
		}
		ck(strlen(l.names) < PREMAP_LIST && added == l.n && added > 20 &&
		   premap_has(&l, "core_number_000_with_a_long_name") &&
		   !premap_has(&l, "core_number_199_with_a_long_name"),
		   "a list past its room keeps the first cores whole and leaves the rest out", NULL);
		ck(l.names[strlen(l.names) - 1] != ',' && !premap_has(&l, "core_number"),
		   "...with no name cut, and no comma at its end", NULL);
	}

	printf("premap: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
