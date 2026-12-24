/* EmulationStation's folders and media, on a card made of small files
 * (src/esmedia.h, src/library.h).
 *
 *   make check-esmedia
 *
 * The card holds three layouts another system leaves:
 *
 *   - Batocera's and Knulli's, Roms/nds: a gamelist.xml with relative and
 *     absolute paths, escapes, a disc set listed by its .m3u, a <folder>
 *     and an empty <game/>; images/<name>-thumb, -image and -marquee, and
 *     videos/<name>-video.mp4;
 *   - Skraper's media/ layout with no list, Roms/psx: media/images/ and
 *     media/videos/;
 *   - ROGUE OS's, Roms/sfc: images/<name>.png and nothing else.
 *
 * Each game's cover and video are found in es_media's order, a missing file
 * falls through to the next, a folder with no ES media answers nothing, and
 * the frame's ask (no `wait`) answers only once the index is built. The
 * details read as ZyperOS keeps them, and es_import writes a row only for a
 * game with none and something to say. Rename's half: es_files pairs each
 * file named after the game with its new name, and es_list_rename moves the
 * entry, the rest of the list byte for byte as it was. And the scan: images/
 * and gamelist.xml are not games it left out, and lib_folder_pick and the
 * folder table answer as the shelf needs. One shelf has the games of all its
 * system's folders (src/folderpick.h): Arcade's of cps1, cps2 and cps3, with
 * and without games in the system's own, a set in two of them listed once,
 * the saved library giving the same shelf back, and a folder that comes or
 * goes seen by the check after the start.
 *
 * And the one lookup everything that shows a game's picture asks, the shelf
 * and the File Transfer page alike (game_media): the game's own in .media
 * first, an empty one not counted, then ES's; and one folder's index
 * forgotten (es_forget_folder) reads the folder again.
 *
 * Links src/esmedia.c, src/library.c, src/folderpick.c, src/savedlib.c,
 * src/config.c, src/snaps.c and src/db.c, and not SDL.
 */
#include "../src/db.h"
#include "../src/esmedia.h"
#include "../src/folderpick.h"
#include "../src/library.h"
#include "../src/savedlib.h"
#include "../src/snaps.h"

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/zyperos-esmedia-check-XXXXXX";
static char roms[300];
static int failures;

#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void put(const char *rel, const char *text)
{
	char p[1200], *s;
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	for (s = p + strlen(root) + 1; (s = strchr(s, '/')); s++) {
		*s = '\0';
		mkdir(p, 0755);
		*s = '/';
	}
	f = fopen(p, "wb");
	if (!f) { perror(p); exit(1); }
	fputs(text, f);
	fclose(f);
}

static bool there_rom(const char *name)
{
	char p[1200];

	snprintf(p, sizeof p, "%s/nds/%s", roms, name);
	return access(p, F_OK) == 0;
}

static bool ends(const char *s, const char *tail)
{
	size_t a = strlen(s), b = strlen(tail);

	return a >= b && !strcmp(s + a - b, tail);
}

static char *slurp(const char *rel)
{
	char p[1200], *buf;
	FILE *f;
	long n;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	if (!(f = fopen(p, "rb"))) return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = calloc(1, (size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
	fclose(f);
	return buf;
}

static const char LIST[] =
	"<?xml version=\"1.0\"?>\n"
	"<gameList>\n"
	"\t<folder><path>./Old</path><name>Old</name></folder>\n"
	"\t<game/>\n"
	"\t<game id=\"1\" source=\"ScreenScraper.fr\">\n"
	"\t\t<path>./Mario Kart DS (USA).nds</path>\n"
	"\t\t<name>Mario Kart DS</name>\n"
	"\t\t<desc>Race &amp; battle, caf&#233; &lt;8&gt; players</desc>\n"
	"\t\t<image>./images/Mario Kart DS (USA)-image.png</image>\n"
	"\t\t<thumbnail>./images/Mario Kart DS (USA)-thumb.png</thumbnail>\n"
	"\t\t<marquee>./images/Mario Kart DS (USA)-marquee.png</marquee>\n"
	"\t\t<video>./videos/Mario Kart DS (USA)-video.mp4</video>\n"
	"\t\t<rating>0.85</rating>\n"
	"\t\t<releasedate>20051114T000000</releasedate>\n"
	"\t\t<developer>Nintendo</developer>\n"
	"\t\t<publisher>Nintendo</publisher>\n"
	"\t\t<genre>Racing</genre>\n"
	"\t\t<players>1-8</players>\n"
	"\t\t<favorite>true</favorite>\n"
	"\t\t<manual>./Mario Kart DS (USA) Bonus.nds</manual>\n"
	"\t</game>\n"
	"\t<game>\n"
	"\t\t<path>/userdata/roms/nds/Tetris DS (Europe).nds</path>\n"
	"\t\t<name>Tetris DS (Europe)</name>\n"
	"\t\t<image>/userdata/roms/nds/images/Tetris DS (Europe)-image.png</image>\n"
	"\t</game>\n"
	"\t<game>\n"
	"\t\t<path>./Disc Set/Disc Set.m3u</path>\n"
	"\t\t<name><![CDATA[Disc <Set>]]></name>\n"
	"\t\t<desc/>\n"
	"\t\t<image>./images/gone.png</image>\n"
	"\t</game>\n"
	"\t<game><path>../../etc/passwd</path><name>Out</name><image>../../etc/x.png</image></game>\n"
	"</gameList>\n";

/* es_import's keeps_name for the check: the .zip sets are arcade sets */
static bool keeps_zip(const game_entry *g, void *ctx)
{
	size_t n = strlen(g->file);

	(void)ctx;
	return n > 4 && !strcmp(g->file + n - 4, ".zip");
}

/* ---- the folders of one shelf ---------------------------------------------- */

#define ARC_ES   "fbneo,fba,fbalpha,cps1,cps2,cps3,varcade,hbmame"
#define ARC_EXTS "zip,7z"

/* The Arcade shelf of the card as the start reads it: its own folder's name
 * into `own`, its games of every folder into `l`, the siblings left in
 * `sibs` (emptied of their games) */
static void arcade_read(const char *home, char *own, size_t n, game_list *l, sib_lists *sibs)
{
	roms_dirs d = { 0 };

	roms_dirs_read(roms, &d);
	lib_folder_choose(roms, "scan", "Roms", "ARCADE", home, ARC_ES, ARC_EXTS, &d, own, n, l, sibs, NULL);
	roms_dirs_free(&d);
}

static int in_folder(const game_list *l, int sib)
{
	int n = 0;

	for (int i = 0; i < l->count; i++) n += l->items[i].sib == sib;
	return n;
}

static const game_entry *game_of(const game_list *l, const char *file)
{
	int k = lib_find_entry(l, NULL, 0, file);

	return k < 0 ? NULL : &l->items[k];
}

/* What the check after a start compares: each folder's games (src/shelfbuild.c) */
static uint64_t shelf_digest(const char *own, const game_list *l, const sib_lists *sibs)
{
	uint64_t h = lib_folder_digest(l, 0, l->skipped);

	for (const char *p = own; *p; p++) h = h * 131 + (unsigned char)*p;
	for (int i = 0; i < sibs->n; i++)
		h = h * 1000003 + lib_folder_digest(&sibs->of[i].list, sibs->of[i].sib, sibs->of[i].list.skipped) +
		    (uint64_t)sibs->of[i].sib;
	return h;
}

static void many_folders(void)
{
	char own[LIB_NAME];
	game_list l = { 0 };
	sib_lists sibs = { 0 };
	const char *f;
	int sib, k;

	printf("the folders of one shelf:\n");
	/* The card of the report: the system's own folder with no game, and the
	 * three boards' folders with some */
	put("Roms/Arcade/readme.txt", "x");
	put("Roms/cps1/ffight.zip", "x");
	put("Roms/cps1/sf2.zip", "x");
	put("Roms/cps1/pang.zip", "x");
	put("Roms/cps2/ssf2t.zip", "x");
	put("Roms/cps2/PANG.zip", "x");             /* cps1's too, in capitals */
	put("Roms/cps2/xmcota.zip", "x");
	put("Roms/cps3/jojo.zip", "x");
	put("Roms/cps3/redearth.zip", "x");
	put("Roms/cps3/sfiii3.zip", "x");
	put("Roms/cps3/warzard.zip", "x");
	put("Roms/cps3/old/sfiii.zip", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps3"));                             /* the most games, as before */
	CHECK(l.count == 5 && in_folder(&l, 0) == 5);
	CHECK(sibs.n == 2);
	if (sibs.n == 2) {
		CHECK(!strcmp(sibs.of[0].folder, "cps1") && sibs.of[0].sib == 4 && sibs.of[0].list.count == 3);
		CHECK(!strcmp(sibs.of[1].folder, "cps2") && sibs.of[1].sib == 5 && sibs.of[1].list.count == 2);
		CHECK(!game_of(&sibs.of[1].list, "PANG.zip"));   /* once: the es line's order */
		for (k = 0; k < sibs.of[1].list.count; k++) CHECK(sibs.of[1].list.items[k].sib == 5);
		/* `file` is in the game's own folder, never "../cps1/sf2.zip" */
		CHECK(game_of(&sibs.of[0].list, "sf2.zip") && game_of(&sibs.of[0].list, "sf2.zip")->sib == 4);
	}

	/* Saved and taken back: the shelf's own folder's listing first, then
	 * each other's under its own name */
	{
		char path[400], back_own[LIB_NAME];
		game_list back = { 0 };
		sib_lists back_sibs = { 0 };
		savedlib_row rows[3];
		saved_lib s;
		uint64_t was = shelf_digest(own, &l, &sibs);

		snprintf(path, sizeof path, "%s/saved", root);
		rows[0] = (savedlib_row){ .folder = own, .exts = ARC_EXTS, .list = &l };
		for (k = 0; k < sibs.n && k < 2; k++)
			rows[k + 1] = (savedlib_row){ .folder = sibs.of[k].folder, .exts = ARC_EXTS,
			                              .list = &sibs.of[k].list, .sib = sibs.of[k].sib };
		CHECK(savedlib_write(path, "v1", rows, 1 + k) && savedlib_load(path, "v1", &s) && s.count == 1 + k);
		CHECK(lib_folder_saved(&s, ARC_ES, ARC_EXTS, back_own, sizeof back_own, &back) &&
		      !strcmp(back_own, "cps3") && back.count == 5);
		lib_sibs_saved(&s, ARC_ES, ARC_EXTS, back_own, &back_sibs);
		CHECK(back_sibs.n == 2 && savedlib_untaken(&s) == 0);
		CHECK(back_sibs.n == 2 && back_sibs.of[1].sib == 5 && back_sibs.of[1].list.count == 2 &&
		      back_sibs.of[1].list.items[0].sib == 5);
		CHECK(shelf_digest(back_own, &back, &back_sibs) == was);

		/* A game put in another of its folders, and then a folder gone,
		 * are both a changed shelf */
		lib_free(&back);
		sib_lists_free(&back_sibs);
		put("Roms/cps1/strider.zip", "x");
		arcade_read("Arcade", back_own, sizeof back_own, &back, &back_sibs);
		CHECK(back_sibs.n == 2 && back_sibs.of[0].list.count == 4);
		CHECK(shelf_digest(back_own, &back, &back_sibs) != was);
		savedlib_free(&s);
		lib_free(&back);
		sib_lists_free(&back_sibs);
	}
	lib_free(&l);
	sib_lists_free(&sibs);
	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s/cps2'", roms);
		CHECK(system(cmd) == 0);
	}
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps3") && sibs.n == 1 && !strcmp(sibs.of[0].folder, "cps1") && sibs.of[0].list.count == 4);
	lib_free(&l);
	sib_lists_free(&sibs);

	/* The system's own folder with games: the shelf's own, and a set it has
	 * too is the own folder's */
	put("Roms/Arcade/galaga.zip", "x");
	put("Roms/Arcade/sf2.zip", "x");
	put("Roms/cps2/ssf2t.zip", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "Arcade") && l.count == 2);
	CHECK(sibs.n == 3 && sibs.of[0].sib == 4 && sibs.of[1].sib == 5 && sibs.of[2].sib == 6);
	CHECK(sibs.n == 3 && sibs.of[0].list.count == 3 && !game_of(&sibs.of[0].list, "sf2.zip"));
	CHECK(sibs.n == 3 && sibs.of[1].list.count == 1 && sibs.of[2].list.count == 5);

	/* The table every other part asks which folders a shelf has */
	lib_folder_set("Arcade", own);
	lib_sibs_clear("Arcade");
	for (k = 0; k < sibs.n; k++) lib_sib_set("Arcade", sibs.of[k].sib, sibs.of[k].folder);
	CHECK((f = lib_shelf_folder("Arcade", own, 0, &sib)) && !strcmp(f, "Arcade") && sib == 0);
	CHECK((f = lib_shelf_folder("Arcade", own, 1, &sib)) && !strcmp(f, "cps1") && sib == 4);
	CHECK((f = lib_shelf_folder("Arcade", own, 3, &sib)) && !strcmp(f, "cps3") && sib == 6);
	CHECK(!lib_shelf_folder("Arcade", own, 4, &sib));
	CHECK(lib_shelf_has("Arcade", own, "CPS2") && !lib_shelf_has("Arcade", own, "cps4"));
	{
		char h[LIB_NAME];

		/* a title, a picture or a core by the system: cps2 is Arcade's */
		CHECK(!strcmp(lib_folder_home("cps2", h, sizeof h), "Arcade"));
		lib_sibs_clear("Arcade");
		CHECK(!strcmp(lib_folder_home("cps2", h, sizeof h), "cps2"));
		CHECK(!lib_shelf_folder("Arcade", own, 1, &sib));
	}
	lib_free(&l);
	sib_lists_free(&sibs);

	/* A card with one folder a system: nothing of the above */
	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "cd '%s' && rm -rf cps1 cps2 Arcade", roms);
		CHECK(system(cmd) == 0);
	}
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps3") && l.count == 5 && sibs.n == 0 && in_folder(&l, 0) == 5);
	lib_free(&l);
	sib_lists_free(&sibs);
}

/* What the shelf's folder `at` gives a run that reads it alone
 * (src/dlcard2.h): whether `file` is one of its games there */
static bool apart(const char *const *folders, int n, int at, const char *file)
{
	game_list l = { 0 };
	bool found;

	lib_scan_listing(roms, folders[at], ARC_EXTS, &l);
	lib_folder_apart(&l, roms, folders, n, at, ARC_EXTS);
	found = game_of(&l, file) != NULL;
	lib_free(&l);
	return found;
}

/* The next made-up card, a folder of its own: its Roms/ in `roms`, and its
 * states and saves where the rule looks for them */
static void card_new(const char *name)
{
	char states[400], saves[400];

	snprintf(roms, sizeof roms, "%s/%s/Roms", root, name);
	snprintf(states, sizeof states, "%s/%s/shared/.zyperos", root, name);
	snprintf(saves, sizeof saves, "%s/%s/Saves", root, name);
	lib_saves_at(states, saves);
}

static void shelf_free(game_list *l, sib_lists *sibs)
{
	lib_free(l);
	sib_lists_free(sibs);
}

/* Three folders with the same three games among them, cps3 with the most:
 * its own ffight, and cps1's and cps2's strider and sf2 */
static void three_boards(const char *card)
{
	static const char *const GAMES[] = {
		"cps1/ffight.zip", "cps1/sf2.zip", "cps1/old/strider.zip",
		"cps2/ssf2t.zip", "cps2/SF2.zip", "cps2/ffight.zip", "cps2/old/strider.zip",
		"cps3/ffight.zip", "cps3/jojo.zip", "cps3/redearth.zip", "cps3/sfiii3.zip", "cps3/warzard.zip",
	};
	char rel[300];

	card_new(card);
	for (size_t i = 0; i < sizeof GAMES / sizeof GAMES[0]; i++) {
		snprintf(rel, sizeof rel, "%s/Roms/%s", card, GAMES[i]);
		put(rel, "x");
	}
}

/* A game two folders of one shelf have under the same launch path: the copy
 * with the player's state or save is the one listed */
static void the_copy_with_the_save(void)
{
	static const char *const F[] = { "cps3", "cps1", "cps2" };     /* as the shelf has them */
	char own[LIB_NAME], was_roms[sizeof roms];
	game_list l = { 0 };
	sib_lists sibs = { 0 };
	const game_list *cps1, *cps2;
	uint64_t was;

	printf("a game in two folders of one shelf: the copy with its save:\n");
	snprintf(was_roms, sizeof was_roms, "%s", roms);

	/* No save anywhere: the order alone, the folder with the most games
	 * and then the es line's */
	three_boards("two1");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps3") && l.count == 5 && sibs.n == 2);
	if (sibs.n != 2) return;
	cps1 = &sibs.of[0].list;
	cps2 = &sibs.of[1].list;
	CHECK(cps1->count == 2 && cps2->count == 1);
	CHECK(game_of(&l, "ffight.zip") && game_of(cps1, "sf2.zip") && game_of(cps1, "old/strider.zip"));
	was = shelf_digest(own, &l, &sibs);
	shelf_free(&l, &sibs);

	/* What is no state of it changes nothing: its picture alone, another
	 * game's, another system's folder's, the flat save both copies share
	 * and a clock with no save */
	put("two1/shared/.zyperos/cps2/SF2.zip.auto.bmp", "x");
	put("two1/shared/.zyperos/cps2/sf2ce.zip.auto.state", "x");
	put("two1/shared/.zyperos/NES/sf2.zip.auto.state", "x");
	put("two1/Saves/sf2.srm", "x");
	put("two1/Saves/cps2/sf2.rtc", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(sibs.n == 2 && shelf_digest(own, &l, &sibs) == was);
	shelf_free(&l, &sibs);

	/* A state of cps2's copy, a slot's of the one in a folder of games, and
	 * a battery save where Sync keeps it: cps2's are listed, over the
	 * folder before it and over the shelf's own */
	put("two1/shared/.zyperos/cps2/SF2.zip.auto.state", "x");
	put("two1/shared/.zyperos/cps2/strider.zip.3.state", "x");
	put("two1/Saves/cps2/ffight.srm", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps3") && sibs.n == 2);
	if (sibs.n != 2) return;
	cps1 = &sibs.of[0].list;
	cps2 = &sibs.of[1].list;
	CHECK(l.count == 4 && !game_of(&l, "ffight.zip"));
	CHECK(cps1->count == 0);
	CHECK(cps2->count == 4 && game_of(cps2, "SF2.zip") && game_of(cps2, "old/strider.zip") &&
	      game_of(cps2, "ffight.zip") && game_of(cps2, "ssf2t.zip"));
	CHECK(game_of(cps2, "SF2.zip") && game_of(cps2, "SF2.zip")->sib == 5);
	/* a run that reads one folder agrees with the shelf on each */
	for (int at = 0; at < 3; at++) {
		CHECK(apart(F, 3, at, "sf2.zip") == false);
		CHECK(apart(F, 3, at, "SF2.zip") == (at == 2));
		CHECK(apart(F, 3, at, "old/strider.zip") == (at == 2));
		CHECK(apart(F, 3, at, "ffight.zip") == (at == 2));
	}
	CHECK(apart(F, 3, 0, "jojo.zip") && apart(F, 3, 2, "ssf2t.zip"));
	shelf_free(&l, &sibs);

	/* Both with a state: the order again */
	put("two1/shared/.zyperos/cps1/sf2.zip.1.state", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(sibs.n == 2 && game_of(&sibs.of[0].list, "sf2.zip") && !game_of(&sibs.of[1].list, "SF2.zip"));
	CHECK(apart(F, 3, 1, "sf2.zip") && !apart(F, 3, 2, "SF2.zip"));
	shelf_free(&l, &sibs);

	/* A game played from cps1, then more games copied into cps2, which is
	 * the shelf's own now: the game is still cps1's */
	three_boards("two2");
	put("two2/shared/.zyperos/cps1/sf2.zip.auto.state", "x");
	put("two2/Roms/cps2/avsp.zip", "x");
	put("two2/Roms/cps2/mshvsf.zip", "x");
	put("two2/Roms/cps2/xmcota.zip", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "cps2") && !game_of(&l, "SF2.zip"));
	CHECK(sibs.n == 2 && !strcmp(sibs.of[0].folder, "cps1") && game_of(&sibs.of[0].list, "sf2.zip"));
	shelf_free(&l, &sibs);

	/* The shelf's own folder with nothing but a copy of a game played from
	 * another: the shelf keeps every game, and its saved listing is taken
	 * back as it was */
	card_new("two3");
	put("two3/Roms/Arcade/sf2.zip", "x");
	put("two3/Roms/cps1/sf2.zip", "x");
	put("two3/Roms/cps1/ffight.zip", "x");
	put("two3/shared/.zyperos/cps1/sf2.zip.auto.state", "x");
	arcade_read("Arcade", own, sizeof own, &l, &sibs);
	CHECK(!strcmp(own, "Arcade") && l.count == 0 && sibs.n == 1);
	if (sibs.n == 1) {
		char path[400];
		game_list back = { 0 };
		sib_lists back_sibs = { 0 };
		savedlib_row rows[2] = {
			{ .folder = own, .exts = ARC_EXTS, .list = &l },
			{ .folder = "cps1", .exts = ARC_EXTS, .list = &sibs.of[0].list, .sib = sibs.of[0].sib },
		};
		saved_lib s;

		CHECK(sibs.of[0].list.count == 2);
		snprintf(path, sizeof path, "%s/two3/saved", root);
		was = shelf_digest(own, &l, &sibs);
		CHECK(savedlib_write(path, "v1", rows, 2) && savedlib_load(path, "v1", &s));
		CHECK(savedlib_take(&s, own, ARC_EXTS, &back));
		lib_sibs_saved(&s, ARC_ES, ARC_EXTS, own, &back_sibs);
		CHECK(back_sibs.n == 1 && savedlib_untaken(&s) == 0 && shelf_digest(own, &back, &back_sibs) == was);
		CHECK(back_sibs.n == 1 && lib_list_join(&back, &back_sibs.of[0].list) && back.count == 2 &&
		      game_of(&back, "sf2.zip") && game_of(&back, "sf2.zip")->sib == 4);
		lib_free(&back);
		sib_lists_free(&back_sibs);
		savedlib_free(&s);
	}
	shelf_free(&l, &sibs);
	lib_saves_at(NULL, NULL);
	snprintf(roms, sizeof roms, "%s", was_roms);
}

int main(void)
{
	char out[ES_PATH], dev[400], lib[400];
	game_meta m;
	bool fav;

	if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	snprintf(roms, sizeof roms, "%s/Roms", root);
	put("Roms/nds/Mario Kart DS (USA).nds", "rom");
	put("Roms/nds/Tetris DS (Europe).nds", "rom");
	put("Roms/nds/Picross DS (Europe).nds", "rom");
	put("Roms/nds/Disc Set/Disc Set.cue", "cue");
	put("Roms/nds/gamelist.xml", LIST);
	/* A game of the folder that the list names as Mario Kart's manual: never
	 * moved by its rename, which takes only what is in ES's media folders */
	put("Roms/nds/Mario Kart DS (USA) Bonus.nds", "rom");
	put("Roms/nds/images/Mario Kart DS (USA)-image.png", "png");
	put("Roms/nds/images/Mario Kart DS (USA)-thumb.png", "png");
	put("Roms/nds/images/Mario Kart DS (USA)-marquee.png", "png");
	put("Roms/nds/videos/Mario Kart DS (USA)-video.mp4", "mp4");
	put("Roms/nds/images/Tetris DS (Europe)-image.png", "png");
	put("Roms/nds/images/Picross DS (Europe)-image.jpg", "jpg");
	put("Roms/nds/images/Disc Set-image.png", "png");
	put("Roms/psx/Crash (USA).chd", "chd");
	put("Roms/psx/media/images/Crash (USA).png", "png");
	put("Roms/psx/media/videos/Crash (USA).mp4", "mp4");
	put("Roms/sfc/Zelda (USA).sfc", "rom");
	put("Roms/sfc/images/Zelda (USA).png", "png");
	put("Roms/GB/Tetris (World).gb", "rom");
	put("shared/.zyperos/.keep", "");
	put("userdata/.keep", "");

	printf("the frame's ask:\n");
	CHECK(!es_ready(roms, "nds"));
	CHECK(!es_media(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", ES_COVER, false,
	                out, sizeof out));
	es_build(roms, "nds");
	CHECK(es_ready(roms, "nds"));
	CHECK(es_media(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", ES_COVER, false,
	               out, sizeof out));

	printf("covers, in order:\n");
	CHECK(es_media(roms, "nds", "mario kart ds (usa).NDS", "x", ES_COVER, true, out, sizeof out) &&
	      ends(out, "/nds/images/Mario Kart DS (USA)-thumb.png"));
	{
		char p[1200];

		snprintf(p, sizeof p, "%s/nds/images/Mario Kart DS (USA)-thumb.png", roms);
		unlink(p);
		CHECK(es_media(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", ES_COVER, true,
		               out, sizeof out) && ends(out, "/nds/images/Mario Kart DS (USA)-image.png"));
		snprintf(p, sizeof p, "%s/nds/images/Mario Kart DS (USA)-image.png", roms);
		unlink(p);
		CHECK(es_media(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", ES_COVER, true,
		               out, sizeof out) && ends(out, "/nds/images/Mario Kart DS (USA)-marquee.png"));
		put("Roms/nds/images/Mario Kart DS (USA)-image.png", "png");
		put("Roms/nds/images/Mario Kart DS (USA)-thumb.png", "png");
	}
	CHECK(es_media(roms, "nds", "Tetris DS (Europe).nds", "Tetris DS (Europe)", ES_COVER, true,
	               out, sizeof out) && ends(out, "/nds/images/Tetris DS (Europe)-image.png"));
	CHECK(es_media(roms, "nds", "Picross DS (Europe).nds", "Picross DS (Europe)", ES_COVER, true,
	               out, sizeof out) && ends(out, "/nds/images/Picross DS (Europe)-image.jpg"));
	CHECK(es_media(roms, "nds", "Disc Set/Disc Set.cue", "Disc Set", ES_COVER, true, out, sizeof out) &&
	      ends(out, "/nds/images/Disc Set-image.png"));
	CHECK(es_media(roms, "psx", "Crash (USA).chd", "Crash (USA)", ES_COVER, true, out, sizeof out) &&
	      ends(out, "/psx/media/images/Crash (USA).png"));
	CHECK(es_media(roms, "sfc", "Zelda (USA).sfc", "Zelda (USA)", ES_COVER, true, out, sizeof out) &&
	      ends(out, "/sfc/images/Zelda (USA).png"));
	CHECK(!es_media(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, true, out, sizeof out));
	CHECK(!es_media(roms, "nds", "../../etc/passwd", "passwd", ES_COVER, true, out, sizeof out));

	printf("videos:\n");
	CHECK(es_media(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", ES_VIDEO, true,
	               out, sizeof out) && ends(out, "/nds/videos/Mario Kart DS (USA)-video.mp4"));
	CHECK(es_media(roms, "psx", "Crash (USA).chd", "Crash (USA)", ES_VIDEO, true, out, sizeof out) &&
	      ends(out, "/psx/media/videos/Crash (USA).mp4"));
	CHECK(!es_media(roms, "nds", "Tetris DS (Europe).nds", "Tetris DS (Europe)", ES_VIDEO, true,
	                out, sizeof out));
	CHECK(es_has_video(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)"));
	CHECK(es_has_video(roms, "psx", "Crash (USA).chd", "crash (usa)"));
	CHECK(!es_has_video(roms, "nds", "Tetris DS (Europe).nds", "Tetris DS (Europe)"));
	CHECK(!es_has_video(roms, "GB", "Tetris (World).gb", "Tetris (World)"));

	/* The same from the index alone, a game es_media finds a cover for and
	 * no other (the screensaver's games, 2026-11-23): by gamelist.xml, by
	 * images/'s names, by media/images/, and none for a game with none */
	printf("covers from the index alone (es_has_cover, game_media_listed):\n");
	CHECK(es_has_cover(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)"));
	CHECK(es_has_cover(roms, "nds", "Picross DS (Europe).nds", "Picross DS (Europe)"));
	CHECK(es_has_cover(roms, "nds", "Disc Set/Disc Set.cue", "Disc Set"));
	CHECK(es_has_cover(roms, "psx", "Crash (USA).chd", "Crash (USA)"));
	CHECK(es_has_cover(roms, "sfc", "Zelda (USA).sfc", "Zelda (USA)"));
	CHECK(!es_has_cover(roms, "GB", "Tetris (World).gb", "Tetris (World)"));
	{
		char *own[] = { "Tetris (World)" };

		CHECK(game_media_listed(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, own, 1));
		CHECK(!game_media_listed(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, NULL, 0));
		CHECK(game_media_listed(roms, "sfc", "Zelda (USA).sfc", "Zelda (USA)", ES_COVER, NULL, 0));
		CHECK(game_media_listed(roms, "psx", "Crash (USA).chd", "Crash (USA)", ES_VIDEO, NULL, 0));
		CHECK(!game_media_listed(roms, "sfc", "Zelda (USA).sfc", "Zelda (USA)", ES_VIDEO, NULL, 0));
	}

	printf("the game's own first, then ES's (game_media):\n");
	{
		char snap[ES_PATH], want[ES_PATH];

		CHECK(game_media_own(roms, "nds", "Picross DS (Europe)", ES_COVER, out, sizeof out) &&
		      ends(out, "/Roms/nds/.media/Picross DS (Europe).png"));
		CHECK(game_media_own(roms, "nds", "Picross DS (Europe)", ES_VIDEO, out, sizeof out) &&
		      snaps_path(roms, "nds", "Picross DS (Europe)", snap, sizeof snap) && !strcmp(out, snap));
		CHECK(!game_media_own(roms, "nds", "Picross DS (Europe)", ES_COVER, out, 10) && !out[0]);
		/* none of its own: ES's */
		CHECK(game_media(roms, "nds", "Picross DS (Europe).nds", "Picross DS (Europe)", ES_COVER, true,
		                 out, sizeof out) && ends(out, "/nds/images/Picross DS (Europe)-image.jpg"));
		put("Roms/nds/.media/Picross DS (Europe).png", "png");
		snprintf(want, sizeof want, "%s/nds/.media/Picross DS (Europe).png", roms);
		CHECK(game_media(roms, "nds", "Picross DS (Europe).nds", "Picross DS (Europe)", ES_COVER, true,
		                 out, sizeof out) && !strcmp(out, want));
		/* an empty one is none */
		put("Roms/nds/.media/Tetris DS (Europe).png", "");
		CHECK(game_media(roms, "nds", "Tetris DS (Europe).nds", "Tetris DS (Europe)", ES_COVER, true,
		                 out, sizeof out) && ends(out, "/nds/images/Tetris DS (Europe)-image.png"));
		CHECK(game_media(roms, "psx", "Crash (USA).chd", "Crash (USA)", ES_VIDEO, true, out, sizeof out) &&
		      ends(out, "/psx/media/videos/Crash (USA).mp4"));
		put("Roms/psx/.media/Crash (USA).mp4", "mp4");
		snprintf(want, sizeof want, "%s/psx/.media/Crash (USA).mp4", roms);
		CHECK(game_media(roms, "psx", "Crash (USA).chd", "Crash (USA)", ES_VIDEO, true, out, sizeof out) &&
		      !strcmp(out, want));
		/* neither */
		CHECK(!game_media(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, true, out, sizeof out) &&
		      !out[0]);
		CHECK(!game_media(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_VIDEO, true, out, sizeof out) &&
		      !out[0]);
		/* A PICO-8 cart is its own cover, after the others (src/cartlabel.h) */
		put("Roms/PICO-8/carts/celeste.p8.png", "png");
		snprintf(want, sizeof want, "%s/PICO-8/carts/celeste.p8.png", roms);
		CHECK(game_media(roms, "PICO-8", "carts/celeste.p8.png", "celeste.p8", ES_COVER, true,
		                 out, sizeof out) && !strcmp(out, want));
		CHECK(!game_media(roms, "PICO-8", "carts/celeste.p8.png", "celeste.p8", ES_VIDEO, true,
		                  out, sizeof out) && !out[0]);
		put("Roms/PICO-8/.media/celeste.p8.png", "png");
		snprintf(want, sizeof want, "%s/PICO-8/.media/celeste.p8.png", roms);
		CHECK(game_media(roms, "PICO-8", "carts/celeste.p8.png", "celeste.p8", ES_COVER, true,
		                 out, sizeof out) && !strcmp(out, want));
		unlink(want);
		/* only a cart: a .p8 text cart, or a plain .png, is no cover */
		put("Roms/PICO-8/jelpi.p8", "pico-8 cartridge");
		put("Roms/PICO-8/shot.png", "png");
		CHECK(!game_media(roms, "PICO-8", "jelpi.p8", "jelpi", ES_COVER, true, out, sizeof out) && !out[0]);
		CHECK(!game_media(roms, "PICO-8", "shot.png", "shot", ES_COVER, true, out, sizeof out) && !out[0]);
		CHECK(!game_media_cart(roms, "PICO-8", "gone.p8.png", out, sizeof out) && !out[0]);
		snprintf(want, sizeof want, "%s/psx/.media/Crash (USA).mp4", roms);
		unlink(want);
		snprintf(want, sizeof want, "%s/nds/.media/Picross DS (Europe).png", roms);
		unlink(want);
		snprintf(want, sizeof want, "%s/nds/.media/Tetris DS (Europe).png", roms);
		unlink(want);
	}

	printf("one folder read again:\n");
	/* GB's index has no media folder; pictures copied in later are found
	 * once it is forgotten (the File Transfer page's writes, src/hare.c) */
	CHECK(es_ready(roms, "GB"));
	put("Roms/GB/images/Tetris (World).png", "png");
	CHECK(!es_media(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, true, out, sizeof out));
	es_forget_folder(roms, "GB");
	CHECK(!es_ready(roms, "GB") && es_ready(roms, "nds"));
	CHECK(es_media(roms, "GB", "Tetris (World).gb", "Tetris (World)", ES_COVER, true, out, sizeof out) &&
	      ends(out, "/GB/images/Tetris (World).png"));
	es_forget_folder(roms, "no such folder");
	es_forget_folder(roms, NULL);

	printf("details:\n");
	CHECK(es_details(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", &m, &fav));
	CHECK(!strcmp(m.title, "Mario Kart DS"));
	CHECK(!strcmp(m.synopsis, "Race & battle, caf\xc3\xa9 <8> players"));
	CHECK(!strcmp(m.year, "2005") && !strcmp(m.genres, "Racing") && !strcmp(m.players, "1-8"));
	CHECK(!strcmp(m.note, "17") && !strcmp(m.developer, "Nintendo") && fav);
	CHECK(es_details(roms, "nds", "Tetris DS (Europe).nds", "Tetris DS (Europe)", &m, &fav));
	CHECK(!m.title[0] && !fav);                   /* ES's own name for an unscraped file */
	CHECK(es_details(roms, "nds", "Disc Set/Disc Set.cue", "Disc Set", &m, NULL) &&
	      !strcmp(m.title, "Disc <Set>"));
	CHECK(!es_details(roms, "nds", "Picross DS (Europe).nds", "Picross DS (Europe)", &m, NULL));

	printf("into the library:\n");
	snprintf(dev, sizeof dev, "%s/userdata/zyperos.db", root);
	snprintf(lib, sizeof lib, "%s/shared/.zyperos/library.db", root);
	CHECK(db_init(dev, lib, NULL));
	{
		game_list l = { 0 };
		es_import_list got = { 0 };
		game_meta have = { 0 };
		char t[256];

		/* cue too: since folders of games (1.0.5), a folder is one game's
		 * only on a shelf that takes its disc, and Disc Set/ is one */
		CHECK(lib_scan_listing(roms, "nds", "nds,zip,cue", &l));
		CHECK(l.count == 5);
		CHECK(l.skipped == 0);                    /* not images/, videos/ or gamelist.xml */
		snprintf(have.title, sizeof have.title, "%s", "Scraped Name");
		CHECK(db_game_set(db_lib(), "nds", "Disc Set/Disc Set.cue", &have));
		CHECK(es_import(roms, "nds", &l, &got, NULL, NULL) == 1);
		CHECK(got.n == 1 && !strcmp(got.got[0].file, "Mario Kart DS (USA).nds") &&
		      !strcmp(got.got[0].title, "Mario Kart DS") && got.got[0].favorite);
		CHECK(db_game_title(db_lib(), "nds", "Mario Kart DS (USA).nds", t, sizeof t) &&
		      !strcmp(t, "Mario Kart DS"));
		CHECK(db_game_get(db_lib(), "nds", "Mario Kart DS (USA).nds", &have) && !strcmp(have.year, "2005"));
		CHECK(db_game_title(db_lib(), "nds", "Disc Set/Disc Set.cue", t, sizeof t) &&
		      !strcmp(t, "Scraped Name"));         /* a scrape's row stays */
		CHECK(!db_game_get(db_lib(), "nds", "Tetris DS (Europe).nds", &have));
		es_import_free(&got);
		CHECK(es_import(roms, "nds", &l, &got, NULL, NULL) == 0);   /* once */
		es_import_free(&got);
		CHECK(db_game_move(db_lib(), "nds", "Mario Kart DS (USA).nds", "MKDS.nds"));
		CHECK(!db_game_title(db_lib(), "nds", "MKDS.nds", t, sizeof t));
		CHECK(db_game_get(db_lib(), "nds", "MKDS.nds", &have) && !strcmp(have.year, "2005"));
		CHECK(db_game_move(db_lib(), "nds", "MKDS.nds", "Mario Kart DS (USA).nds"));
		lib_free(&l);
	}

	/* The list edited with the card in a computer (Snowero, 2026-12-01): a
	 * row whose title is still the list's follows it, a scrape's or a
	 * renamed one does not, and an unchanged list writes nothing */
	printf("a list that changed:\n");
	{
		static const char before[] =
			"<gameList>\n"
			"<game><path>./Dragoon.nds</path><name>Legend of the Dragoon, The</name><desc>Old words</desc></game>\n"
			"<game><path>./Scraped.nds</path><name>Gamelist Name</name></game>\n"
			"<game><path>./Moved.nds</path><name>Moved Name</name></game>\n"
			"</gameList>\n";
		static const char after[] =
			"<gameList>\n"
			"<game><path>./Dragoon.nds</path><name>The Legend of the Dragoon</name><desc>New words</desc></game>\n"
			"<game><path>./Scraped.nds</path><name>Gamelist Name 2</name></game>\n"
			"<game><path>./Moved.nds</path><name>Moved Name 2</name></game>\n"
			"</gameList>\n";
		game_list l = { 0 };
		game_meta have = { 0 };
		char t[256];

		put("Roms/chg/Dragoon.nds", "rom");
		put("Roms/chg/Scraped.nds", "rom");
		put("Roms/chg/Moved.nds", "rom");
		put("Roms/chg/gamelist.xml", before);
		CHECK(lib_scan_listing(roms, "chg", "nds", &l) && l.count == 3);
		CHECK(es_import(roms, "chg", &l, NULL, NULL, NULL) == 3);
		snprintf(have.title, sizeof have.title, "%s", "Scraped Title");
		CHECK(db_game_set(db_lib(), "chg", "Scraped.nds", &have));            /* a scrape */
		CHECK(db_game_move(db_lib(), "chg", "Moved.nds", "Moved2.nds"));      /* a Rename, */
		CHECK(db_game_move(db_lib(), "chg", "Moved2.nds", "Moved.nds"));      /* and back */
		es_forget_folder(roms, "chg");
		CHECK(es_import(roms, "chg", &l, NULL, NULL, NULL) == 0);             /* unchanged */
		put("Roms/chg/gamelist.xml", after);
		es_forget_folder(roms, "chg");                                            /* a new start */
		CHECK(es_import(roms, "chg", &l, NULL, NULL, NULL) == 1);
		CHECK(db_game_title(db_lib(), "chg", "Dragoon.nds", t, sizeof t) &&
		      !strcmp(t, "The Legend of the Dragoon"));
		CHECK(db_game_get(db_lib(), "chg", "Dragoon.nds", &have) && !strcmp(have.synopsis, "New words"));
		CHECK(db_game_title(db_lib(), "chg", "Scraped.nds", t, sizeof t) && !strcmp(t, "Scraped Title"));
		CHECK(!db_game_title(db_lib(), "chg", "Moved.nds", t, sizeof t));    /* renamed: stays empty */
		es_forget_folder(roms, "chg");
		CHECK(es_import(roms, "chg", &l, NULL, NULL, NULL) == 0);             /* once */
		lib_free(&l);
	}

	printf("rename's half:\n");
	{
		char rel[16][ES_PATH], to[16][ES_PATH], *before, *after;
		int n = es_files(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", "MKDS",
		                 rel, to, 16), i;
		bool image = false, video = false, marquee = false;

		CHECK(n == 4);
		for (i = 0; i < n; i++) {
			if (!strcmp(rel[i], "images/Mario Kart DS (USA)-image.png") &&
			    !strcmp(to[i], "images/MKDS-image.png")) image = true;
			if (!strcmp(rel[i], "videos/Mario Kart DS (USA)-video.mp4") &&
			    !strcmp(to[i], "videos/MKDS-video.mp4")) video = true;
			if (!strcmp(rel[i], "images/Mario Kart DS (USA)-marquee.png")) marquee = true;
		}
		CHECK(image && video && marquee);
		for (i = 0; i < n; i++) CHECK(strstr(rel[i], "Bonus") == NULL);
		before = slurp("Roms/nds/gamelist.xml");
		CHECK(es_list_rename(roms, "nds", "Mario Kart DS (USA).nds", "Mario Kart DS (USA)", "MKDS.nds",
		                     rel, to, n));
		after = slurp("Roms/nds/gamelist.xml");
		CHECK(after && strstr(after, "<path>./MKDS.nds</path>") &&
		      strstr(after, "<image>./images/MKDS-image.png</image>") &&
		      strstr(after, "<video>./videos/MKDS-video.mp4</video>") &&
		      strstr(after, "<marquee>./images/MKDS-marquee.png</marquee>") &&
		      !strstr(after, "Mario Kart DS (USA).nds") && !strstr(after, "Mario Kart DS (USA)-"));
		/* the rest as it was: the Tetris entry, byte for byte */
		CHECK(before && after && strstr(before, "<path>/userdata/roms/nds/Tetris DS (Europe).nds</path>") &&
		      strstr(after, "<path>/userdata/roms/nds/Tetris DS (Europe).nds</path>") &&
		      strlen(after) == strlen(before) - 5 * (strlen("Mario Kart DS (USA)") - strlen("MKDS")));
		for (i = 0; i < n; i++) {
			char a[1200], b[1200];

			snprintf(a, sizeof a, "%s/nds/%s", roms, rel[i]);
			snprintf(b, sizeof b, "%s/nds/%s", roms, to[i]);
			CHECK(rename(a, b) == 0);
		}
		CHECK(es_media(roms, "nds", "MKDS.nds", "MKDS", ES_VIDEO, true, out, sizeof out) &&
		      ends(out, "/nds/videos/MKDS-video.mp4"));
		CHECK(es_details(roms, "nds", "MKDS.nds", "MKDS", &m, NULL) && !strcmp(m.title, "Mario Kart DS"));
		CHECK(after && strstr(after, "<manual>./Mario Kart DS (USA) Bonus.nds</manual>"));
		CHECK(there_rom("Mario Kart DS (USA) Bonus.nds"));
		free(before);
		free(after);
	}

	printf("a list made to mislead:\n");
	{
		/* A path through ".", an empty part or a link out of the media
		 * folder: no file of the game's for Rename */
		char rel[8][ES_PATH], to[8][ES_PATH], p[1200], q[1200];

		put("Roms/lnk/Tetris.nds", "rom");
		put("Roms/lnk/Tetris Bonus.nds", "rom");
		snprintf(p, sizeof p, "%s/lnk", roms);
		snprintf(q, sizeof q, "%s/lnk/images", roms);
		CHECK(symlink(p, q) == 0);             /* images/ is the folder itself */
		put("Roms/lnk/gamelist.xml",
		    "<gameList><game><path>./Tetris.nds</path><name>Tetris DS</name>"
		    "<image>./images/Tetris Bonus.nds</image><thumbnail>./images/./Tetris Bonus.nds</thumbnail>"
		    "<marquee>./images//Tetris Bonus.nds</marquee></game></gameList>\n");
		CHECK(es_files(roms, "lnk", "Tetris.nds", "Tetris", "Tet", rel, to, 8) == 0);
	}
	{
		/* A path too long for ES_PATH, cut, would name another file: no game */
		char *big = malloc(ES_PATH + 400), *list = malloc(ES_PATH + 800);

		memset(big, 'a', ES_PATH + 100);
		big[ES_PATH + 100] = '\0';
		memcpy(big, "./Zelda", 7);
		snprintf(list, ES_PATH + 800, "<gameList><game><path>%s.nds</path><name>Cut</name>"
		         "<image>./images/Zelda-image.png</image></game></gameList>\n", big);
		put("Roms/cut/Zelda.nds", "rom");
		put("Roms/cut/images/Zelda-image.png", "png");
		put("Roms/cut/gamelist.xml", list);
		CHECK(!es_details(roms, "cut", "Zelda.nds", "Zelda", &m, NULL));
		CHECK(es_media(roms, "cut", "Zelda.nds", "Zelda", ES_COVER, true, out, sizeof out) &&
		      ends(out, "/cut/images/Zelda-image.png"));   /* by ES's names still */
		free(big);
		free(list);
	}
	{
		/* A <path> in a comment or a CDATA section ahead of the real one is
		 * no path */
		put("Roms/cdata/Real.nds", "rom");
		put("Roms/cdata/gamelist.xml",
		    "<gameList><game><!-- <path>./Fake.nds</path> --><desc><![CDATA[<path>./Fake.nds</path>]]></desc>"
		    "<path>./Real.nds</path><name>Real Name</name></game></gameList>\n");
		CHECK(es_details(roms, "cdata", "Real.nds", "Real", &m, NULL) && !strcmp(m.title, "Real Name"));
		CHECK(!strcmp(m.synopsis, "<path>./Fake.nds</path>"));
		CHECK(!es_details(roms, "cdata", "Fake.nds", "Fake", &m, NULL));
	}
	{
		/* An arcade set's <name> that is its set name in other letters is a
		 * name (2026-11-30, moroboshi69 on the Discord): "Airwolf" of
		 * airwolf.zip, "Ajax" of ajax.zip. Only the stem as it is, letter for
		 * letter, is ES's own name for an unscraped file. */
		game_list l = { 0 };
		char t[256];

		put("Roms/arc/airwolf.zip", "rom");
		put("Roms/arc/ajax.zip", "rom");
		put("Roms/arc/dkong.zip", "rom");
		put("Roms/arc/gamelist.xml",
		    "<gameList><game><path>./airwolf.zip</path><name>Airwolf</name><desc>A helicopter.</desc></game>"
		    "<game><path>./ajax.zip</path><name>AJAX</name></game>"
		    "<game><path>./dkong.zip</path><name>dkong</name><desc>A gorilla.</desc></game></gameList>\n");
		CHECK(es_details(roms, "arc", "airwolf.zip", "airwolf", &m, NULL) && !strcmp(m.title, "Airwolf"));
		CHECK(!strcmp(m.synopsis, "A helicopter."));
		CHECK(es_details(roms, "arc", "ajax.zip", "ajax", &m, NULL) && !strcmp(m.title, "AJAX"));
		CHECK(es_details(roms, "arc", "dkong.zip", "dkong", &m, NULL) && !m.title[0]);
		CHECK(lib_scan_listing(roms, "arc", "zip", &l) && l.count == 3);
		CHECK(es_import(roms, "arc", &l, NULL, NULL, NULL) == 3);
		lib_scan_finish("arc", &l);
		for (int i = 0; i < l.count; i++) {
			const char *want = !strcmp(l.items[i].file, "airwolf.zip") ? "Airwolf"
			                 : !strcmp(l.items[i].file, "ajax.zip") ? "AJAX" : "dkong";
			CHECK(!strcmp(l.items[i].title, want));
		}
		CHECK(db_game_title(db_lib(), "arc", "airwolf.zip", t, sizeof t) && !strcmp(t, "Airwolf"));
		lib_free(&l);
	}
	{
		/* The same names on a card an earlier import read: its rows without
		 * a title get the name now, and no row a Rename emptied does */
		game_list l = { 0 };
		es_import_list got = { 0 };
		game_meta row = { 0 };
		sqlite3 *raw = NULL;
		char t[256];
		static const char *const FILES[] = {
			"airwolf.zip", "bublbobl.zip", "dkong.zip", "galaga.zip", "KANGAROO.zip", "tetris.gb", NULL
		};

		for (int i = 0; FILES[i]; i++) {
			char rel[64];

			snprintf(rel, sizeof rel, "Roms/old/%s", FILES[i]);
			put(rel, "rom");
		}
		put("Roms/old/gamelist.xml",
		    "<gameList><game><path>./airwolf.zip</path><name>Airwolf</name><desc>A helicopter.</desc></game>"
		    "<game><path>./bublbobl.zip</path><name>BublBobl</name><desc>Bubbles.</desc></game>"
		    "<game><path>./dkong.zip</path><name>dkong</name><desc>A gorilla.</desc></game>"
		    "<game><path>./galaga.zip</path><name>Galaga</name><desc>Bugs.</desc></game>"
		    "<game><path>./KANGAROO.zip</path><name>Kangaroo</name><desc>A boxer.</desc></game>"
		    "<game><path>./tetris.gb</path><name>Tetris</name><desc>Blocks.</desc></game></gameList>\n");
		/* What the import before this one wrote: every row with its prose
		 * and no title */
		snprintf(row.synopsis, sizeof row.synopsis, "%s", "Old import");
		for (int i = 0; FILES[i]; i++)
			if (strcmp(FILES[i], "KANGAROO.zip")) CHECK(db_game_set(db_lib(), "old", FILES[i], &row));
		/* Rename, on a card that has the mark: kangaroo.zip to KANGAROO */
		CHECK(db_game_set(db_lib(), "old", "kangaroo.zip", &row));
		CHECK(db_game_move(db_lib(), "old", "kangaroo.zip", "KANGAROO.zip"));
		/* A scrape with no name over it later: still the player's name */
		CHECK(db_game_set(db_lib(), "old", "KANGAROO.zip", &row));
		/* Rows from before the mark, all but galaga's (a scrape's prose,
		 * written since) */
		CHECK(sqlite3_open(lib, &raw) == SQLITE_OK);
		CHECK(sqlite3_exec(raw, "UPDATE games SET renamed=NULL WHERE folder='old'"
		                   " AND file NOT IN ('galaga.zip','KANGAROO.zip');", NULL, NULL, NULL) == SQLITE_OK);
		sqlite3_close(raw);
		CHECK(db_user_title_set(db_lib(), "old", "bublbobl.zip", "My Bobble"));
		CHECK(lib_scan_listing(roms, "old", "zip,gb", &l) && l.count == 6);
		/* tetris.gb is a game Rename could have moved, the .zip sets not */
		CHECK(es_import(roms, "old", &l, &got, keeps_zip, NULL) == 3);
		/* the shelf takes airwolf's and galaga's at once; bublbobl shows
		 * the player's name, so its new title is not put on the shelf */
		CHECK(got.n == 2);
		for (int i = 0; i < got.n; i++)
			CHECK((!strcmp(got.got[i].file, "airwolf.zip") && !strcmp(got.got[i].title, "Airwolf")) ||
			      (!strcmp(got.got[i].file, "galaga.zip") && !strcmp(got.got[i].title, "Galaga")));
		CHECK(!got.got[0].favorite && !got.got[1].favorite);
		es_import_free(&got);
		CHECK(db_game_title(db_lib(), "old", "airwolf.zip", t, sizeof t) && !strcmp(t, "Airwolf"));
		CHECK(db_game_get(db_lib(), "old", "airwolf.zip", &row) && !strcmp(row.synopsis, "Old import"));
		CHECK(db_game_title(db_lib(), "old", "bublbobl.zip", t, sizeof t) && !strcmp(t, "BublBobl"));
		CHECK(db_game_title(db_lib(), "old", "galaga.zip", t, sizeof t) && !strcmp(t, "Galaga"));
		CHECK(!db_game_title(db_lib(), "old", "dkong.zip", t, sizeof t));        /* the stem as it is */
		CHECK(!db_game_title(db_lib(), "old", "KANGAROO.zip", t, sizeof t));     /* renamed */
		CHECK(!db_game_title(db_lib(), "old", "tetris.gb", t, sizeof t));        /* may be */
		lib_scan_finish("old", &l);
		for (int i = 0; i < l.count; i++) {
			const char *f = l.items[i].file;
			const char *want = !strcmp(f, "airwolf.zip") ? "Airwolf" : !strcmp(f, "bublbobl.zip") ? "My Bobble"
			                 : !strcmp(f, "dkong.zip") ? "dkong" : !strcmp(f, "galaga.zip") ? "Galaga"
			                 : !strcmp(f, "KANGAROO.zip") ? "KANGAROO" : "tetris";
			CHECK(!strcmp(l.items[i].title, want));
		}
		CHECK(es_import(roms, "old", &l, &got, keeps_zip, NULL) == 0);   /* once */
		es_import_free(&got);
		lib_free(&l);
	}

	printf("the shelf's folder:\n");
	{
		int none[2] = { 0, 0 }, some[3] = { 3, 9, 9 }, one[1] = { 5 };
		char f[256];

		CHECK(lib_folder_pick(2, one, 1) == -1);  /* its own has games */
		CHECK(lib_folder_pick(0, one, 1) == 0);
		CHECK(lib_folder_pick(0, some, 3) == 1);  /* the most, the first on a tie */
		CHECK(lib_folder_pick(0, none, 2) == -1);
		CHECK(lib_es_media_dir("Images") && lib_es_media_dir("downloaded_images") &&
		      !lib_es_media_dir("Disc Set"));
		lib_folder_set("Nintendo DS", "nds");
		CHECK(!strcmp(lib_folder_get("Nintendo DS", f, sizeof f), "nds"));
		CHECK(!strcmp(lib_folder_home("nds", f, sizeof f), "Nintendo DS"));
		CHECK(!strcmp(lib_folder_home("SNES", f, sizeof f), "SNES"));
		CHECK(!strcmp(lib_folder_get("SNES", f, sizeof f), "SNES"));
		lib_folder_set("Nintendo DS", "Nintendo DS");
		CHECK(!strcmp(lib_folder_get("Nintendo DS", f, sizeof f), "Nintendo DS"));
		CHECK(!strcmp(lib_folder_home("nds", f, sizeof f), "nds"));
	}
	many_folders();
	the_copy_with_the_save();

	es_forget();
	CHECK(!es_ready(roms, "nds"));
	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("esmedia: %d FAILED\n", failures); return 1; }
	printf("esmedia: ok\n");
	return 0;
}
