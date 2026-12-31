/* SPDX-License-Identifier: GPL-3.0-only */
/* Collections on the card (src/collect.h): the lists read in their every
 * form, kept as written, added to, taken from, renamed and deleted, and a
 * game's rename and delete followed. In a folder of its own under /tmp. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/collect.h"
#include "../src/search.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static char g_card[256];

static void put(const char *name, const char *text)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/Collections/%s", g_card, name);
	if (!(f = fopen(path, "wb"))) { perror(path); exit(2); }
	fputs(text, f);
	fclose(f);
}

static char *slurp(const char *name)
{
	static char buf[8192];
	char path[512];
	size_t n;
	FILE *f;

	snprintf(path, sizeof path, "%s/Collections/%s", g_card, name);
	buf[0] = '\0';
	if (!(f = fopen(path, "rb"))) return NULL;
	n = fread(buf, 1, sizeof buf - 1, f);
	buf[n] = '\0';
	fclose(f);
	return buf;
}

static int game(int i, int k, const char *folder, const char *file)
{
	char f[COLL_LINE], p[COLL_LINE];

	return coll_game(i, k, f, sizeof f, p, sizeof p) && !strcmp(f, folder) && !strcmp(p, file);
}

/* A game as the shelves hand one over: its names folded first */
static bool takes(int i, const char *title, const char *name)
{
	char t[256], f[256];

	sr_fold(title, t, sizeof t);
	sr_fold(name, f, sizeof f);
	return coll_matches(i, t, f);
}

int main(void)
{
	char f[COLL_LINE], p[COLL_LINE], dir[300];
	const char *s;
	int i;

	snprintf(g_card, sizeof g_card, "/tmp/collect-check.%d", (int)getpid());
	snprintf(dir, sizeof dir, "%s/Collections", g_card);
	mkdir(g_card, 0755);

	coll_load(g_card);
	ck(coll_count() == 0, "no Collections folder: no collection");

	mkdir(dir, 0755);
	put("Couch Co-op.txt", "\xEF\xBB\xBF/Roms/SNES/Kingdom Run.sfc\r\n"
	                       "Roms/GBA/Golden Sun.gba\n"
	                       "\n"
	                       "# kept for later\n"
	                       "PS/Night Drive/Night Drive (Disc 1).cue\n"
	                       "/mnt/SDCARD/Roms/GB/Pocket Quest.gb\n"
	                       "C:\\Games\\Roms\\NES\\Brick Hero.nes\n"
	                       "nothing here\n\n");
	put("rpgs to finish.TXT", "/Roms/GBC/Sky Fort.gbc\n");
	put("._Couch Co-op.txt", "macOS's shadow\n");
	put(".hidden.txt", "/Roms/NES/a.nes\n");
	put("notes.md", "/Roms/NES/a.nes\n");
	coll_load(g_card);
	ck(coll_count() == 2, "the .txt lists only, no dot file and no other kind");
	ck(!strcmp(coll_name(0), "Couch Co-op") && !strcmp(coll_name(1), "rpgs to finish"),
	   "named by their stems, A to Z in any case");
	ck(coll_find("COUCH CO-OP") == 0 && coll_find("Puzzles") < 0, "found by name in any case");
	ck(coll_lines(0) == 8, "every line kept, the file's own last end dropped");
	ck(coll_games(0) == 5, "five of them name a game");
	ck(game(0, 0, "SNES", "Kingdom Run.sfc"), "the BOM and the CR dropped, /Roms/ read");
	ck(game(0, 1, "GBA", "Golden Sun.gba"), "Roms/ without its slash");
	ck(!coll_game(0, 2, f, sizeof f, p, sizeof p), "an empty line is no game");
	ck(!coll_game(0, 3, f, sizeof f, p, sizeof p), "a note is no game");
	ck(game(0, 4, "PS", "Night Drive/Night Drive (Disc 1).cue"), "a path from Roms/ itself, a disc folder in it");
	ck(game(0, 5, "GB", "Pocket Quest.gb"), "a card's own mount before /Roms/");
	ck(game(0, 6, "NES", "Brick Hero.nes"), "backslashes read as slashes");
	ck(!coll_game(0, 7, f, sizeof f, p, sizeof p), "a line with no folder is no game");
	ck(coll_has(0, "gba", "Golden Sun.gba") && !coll_has(0, "GBA", "golden sun.gba"),
	   "the folder in any case, the path as it is");

	/* Added: at the end, written through, and once */
	ck(coll_add(1, "GBA", "Golden Sun.gba"), "a game added");
	s = slurp("rpgs to finish.TXT");
	ck(s && !strcmp(s, "/Roms/GBC/Sky Fort.gbc\n/Roms/GBA/Golden Sun.gba\n"),
	   "at the end, in the first form");
	ck(coll_add(1, "GBA", "Golden Sun.gba") && coll_lines(1) == 2, "a second add writes nothing");

	/* Taken out: every line naming it, the rest as written */
	ck(coll_remove(0, "SNES", "Kingdom Run.sfc"), "a game taken out");
	s = slurp("Couch Co-op.txt");
	ck(s && !strncmp(s, "Roms/GBA/Golden Sun.gba\n\n# kept for later\n", 42),
	   "the other lines kept as they were written");
	ck(coll_remove(0, "SNES", "Kingdom Run.sfc"), "taken out twice is still out");

	/* A game renamed and one deleted: every list follows */
	ck(coll_follow("GBA", "Golden Sun.gba", "Golden Sun (USA).gba") == 2, "a rename follows into both lists");
	ck(game(1, 1, "GBA", "Golden Sun (USA).gba") && coll_has(0, "GBA", "Golden Sun (USA).gba"),
	   "under its new name in each");
	ck(coll_follow("GBA", "Golden Sun.gba", "x.gba") == 0, "the old name is in none now");

	/* A list the card does not take (a folder stands where its new copy is
	 * written): said, kept as it was, and written by the same call later */
	{
		char tmp[600];

		snprintf(tmp, sizeof tmp, "%s/Collections/rpgs to finish.TXT.new", g_card);
		ck(mkdir(tmp, 0755) == 0, "the list's new copy held");
		ck(coll_follow("GBA", "Golden Sun (USA).gba", "GS.gba") == -1, "a list not written is said");
		ck(coll_has(1, "GBA", "Golden Sun (USA).gba") && !coll_has(1, "GBA", "GS.gba"),
		   "that list keeps the old line");
		ck(rmdir(tmp) == 0 && coll_follow("GBA", "Golden Sun (USA).gba", "GS.gba") == 1,
		   "and takes it at the next call");
		ck(coll_follow("GBA", "GS.gba", "Golden Sun (USA).gba") == 2, "back again");
	}
	ck(coll_forget("GBA", "Golden Sun (USA).gba") == 2 && !coll_has(0, "GBA", "Golden Sun (USA).gba") &&
	   coll_lines(1) == 1, "a delete takes it out of both");

	/* Names */
	ck(coll_name_check("  Puzzles  ", -1) == COLL_NAME_OK, "spaces at its ends do not count");
	ck(coll_name_check("   ", -1) == COLL_NAME_EMPTY, "nothing but spaces is no name");
	ck(coll_name_check("a/b", -1) == COLL_NAME_BAD && coll_name_check("what?", -1) == COLL_NAME_BAD &&
	   coll_name_check(".x", -1) == COLL_NAME_BAD && coll_name_check("x.", -1) == COLL_NAME_BAD,
	   "a character a file name cannot hold");
	ck(coll_name_check("couch co-op", -1) == COLL_NAME_TAKEN, "a name taken, in any case");
	ck(coll_name_check("Couch co-op", 0) == COLL_NAME_OK, "but its own, for a rename");
	{
		char long_name[200];

		memset(long_name, 'x', sizeof long_name - 1);
		long_name[sizeof long_name - 1] = '\0';
		ck(coll_name_check(long_name, -1) == COLL_NAME_LONG, "too long for a file's stem");
	}

	/* Made, renamed and deleted */
	i = coll_create(" Puzzles ", "NES", "Brick Hero.nes");
	ck(i == 1 && coll_count() == 3 && !strcmp(coll_name(1), "Puzzles"), "made, in its place A to Z");
	s = slurp("Puzzles.txt");
	ck(s && !strcmp(s, "/Roms/NES/Brick Hero.nes\n"), "its file holds its first game");
	ck(coll_create("puzzles", "NES", "a.nes") < 0 && coll_count() == 3, "a taken name makes none");
	i = coll_rename(1, "A Puzzle Box");
	ck(i == 0 && !strcmp(coll_name(0), "A Puzzle Box") && slurp("A Puzzle Box.txt") && !slurp("Puzzles.txt"),
	   "renamed, its file with it, and moved in the order");
	ck(coll_rename(0, "couch co-op") < 0 && !strcmp(coll_name(0), "A Puzzle Box"), "not onto another's name");
	ck(coll_delete(0) && coll_count() == 2 && !slurp("A Puzzle Box.txt") && !strcmp(coll_name(0), "Couch Co-op"),
	   "deleted, its file with it");

	/* The list whose file says .TXT, renamed: its new file is <name>.txt,
	 * the old one gone, on a card whose names keep case as on one that
	 * does not */
	i = coll_rename(1, "RPGs");
	ck(i >= 0 && !strcmp(coll_name(i), "RPGs") && slurp("RPGs.txt") && !slurp("rpgs to finish.TXT"),
	   "a .TXT list renamed to <name>.txt");
	ck(coll_add(i, "NES", "Brick Hero.nes") && slurp("RPGs.txt") && strstr(slurp("RPGs.txt"), "Brick Hero"),
	   "and written there after");
	i = coll_rename(i, "rpgs to finish");

	/* Read again: the same */
	coll_load(g_card);
	ck(coll_count() == 2 && coll_has(1, "GBC", "Sky Fort.gbc") && coll_games(0) == 3,
	   "read again as written");

	/* The notes: a filter, a place on the home, a game taken out */
	{
		char name[64], tag[8], tag2[8], pic[600];

		ck(!coll_home(0, name, sizeof name) && !coll_filter(0)[0], "a list of games alone is a folder");
		put("My Quest Games.txt", "#home: Quests\n#match: quest, night drive, -lost\n# home sweet home\n/Roms/GB/a.gb\n");
		put("My Quest Games.png", "x");
		put("Puzzles.txt", "# home \n#homework: no\n/Roms/NES/a.nes\n");
		put("Zoo.txt", "# home games of mine\n/Roms/NES/a.nes\n");
		coll_load(g_card);
		i = coll_find("My Quest Games");
		ck(coll_home(i, name, sizeof name) && !strcmp(name, "Quests"), "#home: its name on the home");
		ck(!strcmp(coll_filter(i), "quest, night drive, -lost"), "#match: its filter as written");
		ck(coll_picture(i, pic, sizeof pic) && strstr(pic, "/Collections/My Quest Games.png"), "its picture");
		ck(takes(i, "Pocket Qu\xC3\xA9st", "x") && takes(i, "x", "NIGHT-DRIVE (USA)"),
		   "in the title or the file's name, in any case and accent");
		ck(!takes(i, "Conquest", "conquest") && !takes(i, "Night", "Drive"),
		   "from a word's start, and the words together");
		ck(!takes(i, "Quest: The Lost Levels", "x") && !takes(i, "Quest", "Quest (Lost)"), "a word with - leaves it out");
		ck(coll_add(i, "NES", "b.nes") && strstr(slurp("My Quest Games.txt"), "#home: Quests\n#match:"),
		   "kept when a game is added");
		ck(coll_leave_out(i, "GBA", "Quest 2.gba") && coll_without(i, "gba", "Quest 2.gba") &&
		   !coll_without(i, "GBA", "Quest.gba") && coll_games(i) == 2, "one game left out, and it is no game of the list");
		ck(coll_follow("GBA", "Quest 2.gba", "Quest II.gba") == 1 && coll_without(i, "GBA", "Quest II.gba"),
		   "still left out when it is renamed");
		ck(coll_forget("GBA", "Quest II.gba") == 1 && !coll_without(i, "GBA", "Quest II.gba"), "and forgotten when deleted");
		ck(coll_set(i, "quest", true) && !strncmp(slurp("My Quest Games.txt"), "#match: quest\n#home: Quests\n", 28) &&
		   takes(i, "Quest: The Lost Levels", "x") && !takes(i, "Night Drive", "x") &&
		   strstr(slurp("My Quest Games.txt"), "# home sweet home\n/Roms/GB/a.gb\n/Roms/NES/b.nes\n"),
		   "its filter changed, its name on the home, its games and its other notes kept");
		ck(coll_set(i, "", false) && !coll_filter(i)[0] && !coll_home(i, NULL, 0) && !takes(i, "Quest", "x") &&
		   coll_games(i) == 2, "both taken off, its games kept");
		ck(coll_set(i, "quest", true) && coll_home(i, name, sizeof name) && !strcmp(name, "Quests") &&
		   !strstr(slurp("My Quest Games.txt"), "home-off"), "on again, with the name it had there");
		coll_home_tag(i, tag, sizeof tag);
		i = coll_rename(i, "Adventures");
		coll_home_tag(i, tag2, sizeof tag2);
		ck(i >= 0 && slurp("Adventures.png") && !slurp("My Quest Games.png"), "renamed, its picture with it");
		put("Two.png", "two");
		put("Two Two.txt", "#home\n/Roms/NES/a.nes\n");
		put("Two Two.png", "its own");
		coll_load(g_card);
		ck(coll_rename(coll_find("Two Two"), "Two") >= 0 && !strcmp(slurp("Two.png"), "two") &&
		   !strcmp(slurp("Two Two.png"), "its own"), "renamed onto another picture's name, both pictures kept");
		ck(coll_rename(coll_find("Adventures"), "ADVENTURES") >= 0 && slurp("ADVENTURES.png"),
		   "in other case, its picture with it");
		coll_rename(coll_find("ADVENTURES"), "Adventures");
		coll_delete(coll_find("Two"));
		i = coll_find("Adventures");
		coll_home_tag(i, tag2, sizeof tag2);
		ck(tag[0] == COLL_PIN_TAG && strlen(tag) == 7 && strcmp(tag, tag2), "another name, another tag");
		i = coll_find("Puzzles");
		ck(coll_home(i, name, sizeof name) && !strcmp(name, "Puzzles") && !coll_filter(i)[0] &&
		   !takes(i, "Puzzles", "Puzzles"), "#home alone: the list's own name, no game by name");
		ck(!coll_home(coll_find("Zoo"), NULL, 0), "a sentence that starts with home is a note");
		ck(coll_create_filter("Nothing", " , -x", true) < 0 && !slurp("Nothing.txt") && coll_filter_words("a,, -b, c d") == 2,
		   "a filter that looks for nothing makes nothing");
		i = coll_create_filter("Super Kart", "kart", true);
		put("Super Kart Two.txt", "#home\n#match: kart\n");
		coll_home_tag(i, tag, sizeof tag);
		ck(i >= 0 && !strcmp(slurp("Super Kart.txt"), "#match: kart\n#home\n") && takes(i, "Kart", "x"),
		   "made of a filter, in its place at once");
		coll_load(g_card);
		coll_home_tag(coll_find("Super Kart Two"), tag2, sizeof tag2);
		ck(strcmp(tag, tag2), "two names that start the same have two tags");
		coll_draft("zelda, -oracle");
		ck(takes(COLL_DRAFT, "Zelda", "x") && !takes(COLL_DRAFT, "Zelda: Oracle", "x") && !takes(COLL_DRAFT, "Mario", "x"),
		   "a filter tried before it is kept");
	}

	coll_free();
	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_card);
		if (system(cmd) != 0) fprintf(stderr, "collect-check: could not remove %s\n", g_card);
	}
	printf("collect: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
