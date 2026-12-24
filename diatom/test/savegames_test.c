/* SPDX-License-Identifier: GPL-3.0-only */
/* Game after game in one Diatom, as the launcher plays them, and each one's
 * battery save on the card after it: src/save.c by itself (savealone.h).
 *
 * Every game saves in play and is played on, so that the save's writer has
 * it and the way out finds nothing left to write; the last ones save as they
 * go out. Held after each: this game's file is its save, and no other game's
 * file has changed - not the one before, and not the next one's as it starts.
 * Among them a game with no battery, one whose battery comes late, the same
 * game twice, saves of other sizes, and one that saves nothing.
 *
 * Main's writer ended with the first game and was told so for good: from the
 * second on, a save made in play reached no card, and was left waiting for
 * the next game's writer, which put its own empty copy over that game's file.
 */
#include <time.h>

/* A second between two saves (WRITE_INTERVAL_US) goes by at once */
static time_t later;
static int card_clock(clockid_t c, struct timespec *t)
{
	int r = clock_gettime(c, t);

	t->tv_sec += later;
	return r;
}
#define clock_gettime card_clock
#include "../src/save.c"
#undef clock_gettime
#include "savealone.h"

/* What each game's file has to be */
static struct { const char *name; uint8_t b[RAM_MAX]; size_t n; bool there; } card[8];
static int ncard;

static int slot(const char *name)
{
	int i;

	for (i = 0; i < ncard; i++) if (!strcmp(card[i].name, name)) return i;
	card[ncard].name = name;
	return ncard++;
}

static bool file_is(int i)
{
	static uint8_t b[RAM_MAX + 1];
	char path[300];
	FILE *f;
	size_t n;

	snprintf(path, sizeof path, "%s/%s.srm", saves, card[i].name);
	if (!(f = fopen(path, "rb"))) return !card[i].there;
	n = fread(b, 1, sizeof b, f);
	fclose(f);
	return card[i].there && n == card[i].n && !memcmp(b, card[i].b, n);
}

/* Every file on the card is what its game last saved */
static void all_right(const char *when)
{
	int i;

	for (i = 0; i < ncard; i++)
		if (!file_is(i)) check(false, "%s: %s.srm is not its save", when, card[i].name);
}

static void frames(int n)
{
	while (n--) diatom_save_tick();
}

typedef enum { NOTHING, IN_PLAY, GOING_OUT, BOTH } how;

static void game(const char *name, size_t n, how h)
{
	static int nth;
	static const char *const HOW[] = { "saves nothing", "saves in play", "saves as it goes out",
	                                   "saves in play and again as it goes out" };
	int i = slot(name), was = fails;
	char when[120];

	nth++;
	snprintf(when, sizeof when, "game %d (%s) started", nth, name);
	game_start(name, n);
	/* The writer's thread has its time to start, as a game's first frames
	 * give it, and nothing has been saved yet */
	usleep(50000);
	all_right(when);
	if (card[i].there) check(!memcmp(ram, card[i].b, n), "game %d has its save", nth);

	if (h == IN_PLAY || h == BOTH) {
		memset(ram + n / 4, 0x10 + nth, n / 2);
		memcpy(card[i].b, ram, n);
		later += 5;
		frames(16);
		card[i].n = n;
		card[i].there = true;
		/* Played on: two seconds at most until the card has it */
		{ int k; for (k = 0; k < 2000 && !file_is(i); k++) usleep(1000); }
		snprintf(when, sizeof when, "game %d (%s) played on", nth, name);
		all_right(when);
	}
	if (h == GOING_OUT || h == BOTH) {
		memset(ram, 0x80 + nth, n / 2);
		memcpy(card[i].b, ram, n);
		card[i].n = n;
		card[i].there = true;
	}
	diatom_save_shutdown();
	snprintf(when, sizeof when, "game %d (%s) ended", nth, name);
	all_right(when);
	check(fails == was, "game %d, %s, %zu bytes of battery: it %s, and every file is right",
	      nth, name, n, HOW[h]);
}

int main(void)
{
	int i;
	char path[300];

	if (!mkdtemp(saves)) { perror(saves); return 2; }
	printf("battery saves, game after game in one Diatom:\n");

	game("Gold", 0x8000, IN_PLAY);
	game("Zelda", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, IN_PLAY);
	/* The next one starts with a save it does not touch */
	game("Gold", 0x8000, NOTHING);
	/* No battery in between, after a game that saved in play */
	game("Kirby", 0x800, IN_PLAY);
	game("Tetris", 0, NOTHING);
	game("Zelda", 0x2000, NOTHING);
	/* The same game twice */
	game("Metroid", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, NOTHING);
	game("Sonic", 0x10000, BOTH);
	game("Kirby", 0x800, GOING_OUT);
	game("Sonic", 0x10000, IN_PLAY);
	game("Gold", 0x8000, NOTHING);

	/* A battery the core has only once the game saves (late_look), after
	 * other games, and the game after it */
	{
		int d = slot("Picross");

		game_start("Picross", 0);
		frames(130);
		memset(ram, 0x5a, 0x200);
		memcpy(card[d].b, ram, 0x200);
		card[d].n = 0x200;
		card[d].there = true;
		ram_n = ram_then = 0x200;
		later += 5;
		frames(130);
		for (i = 0; i < 2000 && !file_is(d); i++) usleep(1000);
		check(file_is(d), "a battery that comes late: its save is on the card in play");
		diatom_save_shutdown();
		all_right("the late battery's game ended");
	}
	game("Zelda", 0x2000, NOTHING);

	/* The lid's FLUSH: what is new goes to the card, and nothing else is
	 * written over */
	{
		int d = slot("Lid");
		char longer[RAM_MAX];
		struct stat was, now;
		FILE *f;

		game_start("Lid", 0x2000);
		snprintf(path, sizeof path, "%s/Lid.srm", saves);
		check(diatom_save_flush_force() && access(path, F_OK) != 0, "the lid shut over a game that never saved: no file");
		memset(ram, 0x31, 0x2000);
		memcpy(card[d].b, ram, 0x2000);
		card[d].n = 0x2000;
		card[d].there = true;
		check(diatom_save_flush_force() && file_is(d), "a save in the last moment: on the card before the sleep");
		stat(path, &was);
		usleep(20000);
		check(diatom_save_flush_force() && !stat(path, &now) && now.st_ino == was.st_ino,
		      "shut again with nothing new: the file is left as it is");
		/* Handed to the writer, which has not run */
		memset(ram, 0x32, 0x2000);
		memcpy(card[d].b, ram, 0x2000);
		pthread_mutex_lock(&g_mx);
		memcpy(g_shadow, g_sram, g_sram_size);
		g_pending = true;
		pthread_mutex_unlock(&g_mx);
		check(diatom_save_flush_force() && file_is(d), "one the writer still had: on the card before the sleep");
		/* The writer's went to no card */
		memset(ram, 0x33, 0x2000);
		memcpy(card[d].b, ram, 0x2000);
		pthread_mutex_lock(&g_mx);
		memcpy(g_shadow, g_sram, g_sram_size);
		g_unwritten = true;
		pthread_mutex_unlock(&g_mx);
		check(diatom_save_flush_force() && file_is(d), "one the card had refused: written now");
		diatom_save_shutdown();

		/* A file longer than the core's battery RAM keeps its end */
		memset(longer, 0x44, sizeof longer);
		if ((f = fopen(path, "wb"))) { fwrite(longer, 1, 0x4000, f); fclose(f); }
		memset(card[d].b, 0x44, 0x4000);
		card[d].n = 0x4000;
		game_start("Lid", 0x2000);
		check(diatom_save_flush_force() && file_is(d), "a longer file: whole after the lid");
		diatom_save_shutdown();
	}

	for (i = 0; i < ncard; i++) {
		snprintf(path, sizeof path, "%s/%s.srm", saves, card[i].name);
		unlink(path);
	}
	rmdir(saves);
	if (fails) { printf("\n%d check(s) of the saves of game after game failed\n", fails); return 1; }
	printf("\nok: each game's save is on the card, and only its own\n");
	return 0;
}
