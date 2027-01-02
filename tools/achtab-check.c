/* SPDX-License-Identifier: GPL-3.0-only */
/* The in-game menu's Achievements tab, as words and rows (src/achtab.h):
 * every state a game's set can be in says its own sentence, in the order
 * that decides it; the counts line in each of its three forms; and each
 * achievement's row as the list over the shelf draws it too.
 *
 *     make check-achtab
 *
 * No SDL, no card: the facts are made up here, the way src/ingame_screen.c's gm_at_facts
 * gathers them on a device. */
#include <stdio.h>
#include <string.h>

#include "../src/achtab.h"
#include "../src/i18n.h"

static int bad;

#define ck(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); bad++; } \
} while (0)

static at_facts none_yet(void)
{
	at_facts f;

	memset(&f, 0, sizeof f);
	f.signed_in = true;
	f.set = CHV_UNCHECKED;
	f.no_hash = RA_HASH_OK;
	return f;
}

int main(void)
{
	at_facts f;
	char buf[128], val[32];
	cheevo c;
	menu_row row;
	unsigned vcol = 99;
	int s;

	i18n_set(LANG_EN);
	printf("achtab: the states, in the order that decides them\n");

	f = none_yet();
	f.count = 36;
	f.no_hash = RA_HASH_NO_SYSTEM;
	f.signed_in = false;
	ck(at_state_of(&f) == AT_LIST, "a set on the card is the list, whatever else is true");
	f = none_yet();
	f.no_hash = RA_HASH_NO_SYSTEM;
	f.signed_in = false;
	f.fetching = true;
	ck(at_state_of(&f) == AT_NOT_SYSTEM, "no hash for the system, before the account or a fetch");
	f.no_hash = RA_HASH_NO_FILE;
	ck(at_state_of(&f) == AT_NOT_FILE, "no hash for the file, likewise");
	f = none_yet();
	f.signed_in = false;
	f.set = CHV_NONE;              /* chv_state_of's answer with nobody signed in */
	ck(at_state_of(&f) == AT_SIGNED_OUT, "nobody signed in, rather than chv_state_of's none");
	f = none_yet();
	f.fetching = true;
	ck(at_state_of(&f) == AT_WAITING, "the set on its way");
	f = none_yet();
	ck(at_state_of(&f) == AT_UNCHECKED, "never played with a network");
	f.set = CHV_NONE;
	ck(at_state_of(&f) == AT_NONE, "asked, and RetroAchievements has none");
	f.count = 36;
	f.match = true;
	ck(at_state_of(&f) == AT_MATCH, "a match has no set, whatever the game's own has");
	f.own_battery = true;
	ck(at_state_of(&f) == AT_MATCH_OFF, "nor one from the player's own save, whose progress is not temporary");
	f.own_battery = false;
	f.match = false;
	f.count = 0;
	/* A cheat on since the game started says so over everything, the list
	 * on the card too: nothing in it can fire until the next start */
	f.count = 36;
	f.cheats_paused = true;
	ck(at_state_of(&f) == AT_PAUSED, "a cheat has been on: paused, a set on the card or not");

	printf("achtab: each state but the list has a sentence of its own\n");
	for (s = AT_NOT_SYSTEM; s < AT_STATES; s++) {
		int t;

		for (t = s + 1; t < AT_STATES; t++)
			if (at_message((at_state)s) == at_message((at_state)t)) break;
		snprintf(buf, sizeof buf, "state %d: \"%.60s...\"", s, T(at_message((at_state)s)));
		ck(t == AT_STATES && *T(at_message((at_state)s)), buf);
	}
	ck(at_message(AT_UNCHECKED) == S_CHEEVOS_UNCHECKED_PAGE,
	   "never played with a network says the whole of what A on the Game tab's row says");

	printf("achtab: the counts line\n");
	f = none_yet();
	f.count = 36; f.earned = 3; f.points = 25; f.points_total = 415;
	ck(!strcmp(at_counts(&f, buf, sizeof buf), "3 / 36 · 25 / 415 points"), buf);
	f.pending = 2;
	ck(!strcmp(at_counts(&f, buf, sizeof buf), "3 / 36 · 2 waiting to send"), buf);
	f.pending = 0; f.earned = 36; f.points = 415;
	ck(!strcmp(at_counts(&f, buf, sizeof buf), "Mastered · 415 points"), buf);
	f.pending = 1;
	ck(!strcmp(at_counts(&f, buf, sizeof buf), "36 / 36 · 1 waiting to send"),
	   "all earned, one still to send: not Mastered yet");

	printf("achtab: an achievement's row\n");
	memset(&c, 0, sizeof c);
	c.points = 10;
	snprintf(c.title, sizeof c.title, "Violated Heavens");
	at_row(&c, &row, &vcol, val, sizeof val);
	ck(!strcmp(row.label, "Violated Heavens") && !strcmp(row.value, "10") && !row.live && vcol == 0,
	   "not earned: its points, quiet, the plain color");
	snprintf(c.progress, sizeof c.progress, "74/100");
	at_row(&c, &row, &vcol, val, sizeof val);
	ck(!strcmp(row.value, "74 / 100"), "a count moving, where its points are");
	c.earned_now = true;
	at_row(&c, &row, &vcol, val, sizeof val);
	ck(!strcmp(row.value, "10") && row.live && vcol == AT_VCOL_EARNED,
	   "earned this game: its points again, in the earned color");
	c.earned_now = false;
	c.earned = true;
	at_row(&c, &row, NULL, val, sizeof val);
	ck(row.live, "earned before: the same, and a NULL color is no crash");

	printf("achtab: Pop-ups in This Game, the row over the list\n");
	f = none_yet();
	f.popups = CHV_POPUPS_ALL;
	vcol = 99;
	at_popups_row(&f, &row, &vcol);
	ck(!strcmp(row.label, "Pop-ups in This Game") && !strcmp(row.value, "All") && row.live && vcol == 0,
	   "as every game: All, the plain color");
	f.popups = CHV_POPUPS_UNLOCKS;
	at_popups_row(&f, &row, &vcol);
	ck(!strcmp(row.value, "Unlocks Only") && row.live && vcol == 0,
	   "every game with Progress Pop-ups Off: Unlocks Only, the plain color");
	f.popups_own = true;
	at_popups_row(&f, &row, &vcol);
	ck(!strcmp(row.value, "Unlocks Only") && vcol == AT_VCOL_EARNED,
	   "Unlocks Only for this one alone, in the color a changed value has");
	f.popups = CHV_POPUPS_OFF;
	at_popups_row(&f, &row, &vcol);
	ck(!strcmp(row.value, "Off") && row.live && vcol == AT_VCOL_EARNED, "Off for this one alone: the same color");
	f.popups_own = false;
	at_popups_row(&f, &row, NULL);
	ck(!strcmp(row.value, "Off") && row.live, "every game Off: Off, and it can still be turned");
	f.popups = CHV_POPUPS_PROGRESS;
	at_popups_row(&f, &row, &vcol);
	ck(!strcmp(row.value, "Progress") && row.live && vcol == 0,
	   "every game with Achievement Pop-ups alone Off: Progress");
	ck(AT_FIRST_ROW == 1 && AT_ROWS_MAX == CHV_MAX + AT_FIRST_ROW, "a whole set fits under it");

	if (bad) {
		printf("\nFAIL: %d\n", bad);
		return 1;
	}
	printf("\nok: the Achievements tab says what each state is\n");
	return 0;
}
