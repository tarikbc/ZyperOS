/* Rename, on a card made of small files (src/gamern.h).
 *
 *   make check-gamern
 *
 * Each rename lists the card before and after: what moved must be exactly
 * the game's (its file or folder, its saves, states, Auto's language, cover,
 * video, Before's cover, achievement set, and the EmulationStation pictures
 * and video named after it), each under the new name; what another game
 * shares is copied, so that game keeps its own; and the library rows follow
 * (details with the title emptied, favorite, play sessions, Pak, where the
 * covers came from). Refused with nothing moved: a name no card takes, the
 * name it has, another game's name on the shelf, a path that would land on
 * another file, an arcade set, a BIOS set and a port. A change of case is a
 * rename even where the file system ignores case.
 *
 * On those last three only the name shown changes (gr_shown_set): their
 * files stay, a download of names keeps the player's name, a rescan shows
 * it, an empty name (or the name it had, typed) gives the one before back,
 * and it goes with the game deleted, or with a file renamed.
 *
 * In a folder of games (game_entry.dir): the folder stays and only the
 * game's own part takes the name, its file or its disc folder; what its
 * format keeps beside it is looked for in that folder of games; a name
 * another game has in any folder of the shelf is taken.
 *
 * Links src/gamern.c, src/gamedel.c, src/esmedia.c, src/library.c,
 * src/db.c, src/favorites.c, src/stats.c and src/portinfo.c, and not SDL.
 */
#include "../src/card2io.h"
#include "../src/db.h"
#include "../src/favorites.h"
#include "../src/gamern.h"
#include "../src/library.h"
#include "../src/stats.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/zyperos-gamern-check-XXXXXX";
static char roms[300], saves[300], states[300], cheats[300];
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
	if (!(f = fopen(p, "wb"))) { perror(p); exit(1); }
	fputs(text, f);
	fclose(f);
}

/* Two names on one data as a cut leaves them: one text, one time */
static void twin(const char *rel, const char *copy, const char *text)
{
	char a[1200], b[1200];
	struct stat st;

	put(rel, text);
	put(copy, text);
	snprintf(a, sizeof a, "%s/%s", root, rel);
	snprintf(b, sizeof b, "%s/%s", root, copy);
	CHECK(!stat(a, &st));
	struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };
	CHECK(!utimensat(AT_FDCWD, a, t, 0) && !utimensat(AT_FDCWD, b, t, 0));
}

static bool there(const char *rel)
{
	char p[1200];

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return access(p, F_OK) == 0;
}

static bool reads(const char *rel, const char *text)
{
	char p[1200], got[64];
	FILE *f;
	size_t n;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	if (!(f = fopen(p, "rb"))) return false;
	n = fread(got, 1, sizeof got - 1, f);
	got[n] = '\0';
	fclose(f);
	return !strcmp(got, text);
}

/* The name a directory lists for `rel`'s last part, exactly (a card that
 * ignores case finds either spelling) */
static bool listed(const char *dir, const char *name)
{
	char cmd[1500], line[600];
	FILE *f;
	bool found = false;

	snprintf(cmd, sizeof cmd, "ls '%s/%s'", root, dir);
	if (!(f = popen(cmd, "r"))) return false;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = '\0';
		if (!strcmp(line, name)) found = true;
	}
	pclose(f);
	return found;
}

typedef struct { const char *folder, *tag, *core, *exts; } shelf;
static const shelf GB = { "Game Boy", "GB", "mgba", "gb,dmg,zip" };
static const shelf GBC = { "Game Boy Color", "GBC", "mgba", "gbc,cgb,zip" };
static const shelf PS1 = { "PlayStation", "PS1", "pcsx_rearmed", "cue,chd,pbp,m3u,ccd,toc,iso" };
static const shelf ARC = { "Arcade", "ARCADE", "fbneo", "zip,7z" };
static const shelf SCUMM = { "ScummVM", "SCUMMVM", "scummvm", "scummvm" };
static const shelf NDS = { "nds", "NDS", "dsperate", "nds,zip" };
static const shelf PRT = { "Ports", "PRT", "port", "sh" };
static const shelf PSP = { "PSP", "PSP", "ppsspp", "iso,cso,chd,pbp" };

static const shelf *ALL[] = { &GB, &GBC, &PS1, &ARC, &SCUMM, &NDS, &PRT, &PSP };
#define NSHELVES ((int)(sizeof ALL / sizeof ALL[0]))

/* Rename game `file` of `s` to `to`, against every other game on the card's
 * shelves as lib_scan_listing lists them; `p` holds the plan after */
static gr_plan P;
/* The rename stops where the file whose path ends so was to be moved, NULL for
 * nowhere: the plan's steps before it are done, and no other */
static const char *g_stop;

static const char *g_lose;                  /* gone between the plan and the run */

/* A full system card: the list of renames, and it alone, cannot be flushed.
 * The Makefile builds this check with -Dfsync=check_fsync */
static const char *g_full;   /* the list, while its card is full */
#undef fsync
int fsync(int fd);
int check_fsync(int fd);
int check_fsync(int fd)
{
	struct stat a, b;

	if (g_full && !fstat(fd, &a) && !stat(g_full, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino) {
		errno = ENOSPC;
		return -1;
	}
	return fsync(fd);
}

static bool rename_game(const shelf *s, const char *file, const char *to, gr_why *why, gr_done *done)
{
	static game_list lists[NSHELVES];
	static gd_other others[512];
	int no = 0, i, k;
	gd_card card = { roms, saves, states, cheats, false, true };
	const game_entry *me = NULL;

	for (i = 0; i < NSHELVES; i++) {
		lib_free(&lists[i]);
		lib_scan_listing(roms, ALL[i]->folder, ALL[i]->exts, &lists[i]);
		for (k = 0; k < lists[i].count; k++) {
			const game_entry *e = &lists[i].items[k];

			if (ALL[i] == s && !strcmp(e->file, file)) { me = e; continue; }
			others[no++] = (gd_other){ ALL[i]->folder, e->file, e->name,
			                           lib_shelf_hooked(ALL[i]->exts), e->dir };
		}
	}
	if (!me) { printf("  (no %s on %s)\n", file, s->folder); *why = GR_GONE; return false; }
	{
		gd_game g = { s->folder, s->tag, s->core, s->exts, me->file, me->name, me->dir };
		char old_file[LIB_PATH], old_name[LIB_NAME];

		snprintf(old_file, sizeof old_file, "%s", me->file);
		snprintf(old_name, sizeof old_name, "%s", me->name);
		if (!gr_plan_make(&card, &g, others, no, to, &P)) { *why = P.why; return false; }
		*why = GR_OK;
		for (i = 0; g_stop && i < P.n; i++) {
			size_t l = strlen(P.from[i]), c = strlen(g_stop);

			if (l >= c && !strcmp(P.from[i] + l - c, g_stop)) P.n = i;
		}
		if (g_lose) {
			char p[1200];

			snprintf(p, sizeof p, "%s/%s", root, g_lose);
			CHECK(!unlink(p));
		}
		gr_plan_run(&P, done);
		gr_follow(s->folder, s->tag, old_file, old_name, P.new_file, P.new_name);
	}
	return done->game_moved;
}

static void session(const char *tag, const char *file, int t)
{
	char key[600];

	snprintf(key, sizeof key, "sess.%d.%d.%s\t%s", t, t, tag, file);
	db_set_str(db_lib(), key, "60\texit");
}

int main(void)
{
	char dev[400], lib[400], t[256];
	gr_why why;
	gr_done done;
	game_meta m = { 0 };

	if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(saves, sizeof saves, "%s/Saves", root);
	snprintf(states, sizeof states, "%s/shared/.zyperos", root);
	snprintf(cheats, sizeof cheats, "%s/Cheats", root);
	put("userdata/.keep", "");
	put("shared/.zyperos/.keep", "");
	snprintf(dev, sizeof dev, "%s/userdata/zyperos.db", root);
	snprintf(lib, sizeof lib, "%s/library.db", states);
	CHECK(db_init(dev, lib, NULL));
	fav_load();

	/* A cartridge with everything, beside a .gbc of its stem on another
	 * shelf, which shares its save */
	put("Roms/Game Boy/Tetris (World).gb", "rom");
	put("Roms/Game Boy/Tetris (World) (Rev 1).gb", "rom");
	put("Roms/Game Boy/.media/Tetris (World).png", "png");
	put("Roms/Game Boy/.media/Tetris (World).mp4", "mp4");
	put("Roms/Game Boy/.media/.before/Tetris (World).png", "png");
	put("Roms/Game Boy/.cheevos/Tetris (World).set", "set");
	/* Its cheats (src/cheats.h), and the Rev 1's, which stay */
	put("Cheats/Game Boy/Tetris (World).cht", "cht");
	put("Cheats/Game Boy/Tetris (World).gb.cht", "cht");
	put("Cheats/Game Boy/.libretro/Tetris (World)/Tetris (World) (Game Genie).cht", "cht");
	put("Cheats/Game Boy/Tetris (World) (Rev 1).cht", "cht");
	put("Roms/Game Boy Color/Tetris (World).gbc", "rom");
	put("Saves/Tetris (World).srm", "save");
	put("Saves/Tetris (World) (Rev 1).srm", "rev1");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.auto.state", "st");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.auto.bmp", "bmp");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.3.state", "st");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.undo.state", "st");   /* Undo Load's */
	put("shared/.zyperos/Game Boy/Tetris (World) (Rev 1).gb.auto.state", "st");
	snprintf(m.title, sizeof m.title, "Tetris");
	snprintf(m.year, sizeof m.year, "1989");
	CHECK(db_game_set(db_lib(), "Game Boy", "Tetris (World).gb", &m));
	fav_toggle("GB", "Tetris (World).gb");
	fav_save();
	session("GB", "Tetris (World).gb", 100);
	session("GB", "Tetris (World).gb", 200);
	session("GBC", "Tetris (World).gbc", 300);
	db_set_str(db_lib(), "pak.GB.Tetris (World).gb", "memory");
	db_set_str(db_lib(), "artsrc.Game Boy/Tetris (World)", "lr");
	db_set_str(db_lib(), "map.GB.Tetris (World).gb", "a:b,b:a");
	db_set_str(db_lib(), "stick.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "lstick.GB.Tetris (World).gb", "off");
	db_set_str(db_lib(), "cheats.GB.Tetris (World).gb", "0badf00d");
	db_set_str(db_lib(), "cheats-asked.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "map.GB.Tetris (World) (Rev 1).gb", "x:y");

	printf("names:\n");
	{
		char o[256];

		CHECK(gr_name_ok("  Tetris DX  ", o, sizeof o) && !strcmp(o, "Tetris DX"));
		CHECK(gr_name_ok("Pok\xc3\xa9mon Red", o, sizeof o));
		CHECK(!gr_name_ok("", o, sizeof o) && !gr_name_ok("   ", o, sizeof o));
		CHECK(!gr_name_ok(".hidden", o, sizeof o) && !gr_name_ok("dots.", o, sizeof o));
		CHECK(!gr_name_ok("a/b", o, sizeof o) && !gr_name_ok("a\\b", o, sizeof o) &&
		      !gr_name_ok("a:b", o, sizeof o) && !gr_name_ok("a*b", o, sizeof o) &&
		      !gr_name_ok("a?b", o, sizeof o) && !gr_name_ok("a\"b", o, sizeof o) &&
		      !gr_name_ok("a<b", o, sizeof o) && !gr_name_ok("a|b", o, sizeof o) &&
		      !gr_name_ok("a\tb", o, sizeof o));
		CHECK(!gr_name_ok("bad \xc3", o, sizeof o));
		CHECK(gr_renames("mgba", "Tetris (World).gb", 0) && !gr_renames("fbneo", "mslug.zip", 0) &&
		      !gr_renames("mame2003_plus", "galaga.zip", 0) && !gr_renames("port", "Celeste.sh", 0) &&
		      !gr_renames("flycast2021", "ikaruga.zip", 0) && gr_renames("flycast2021", "Crazy Taxi.chd", 0) &&
		      !gr_renames("mgba", "neogeo.zip", 0));
		/* Past the folders of games it is kept in */
		CHECK(gr_renames("mgba", "Rom Hacks/Pokemon Brown.gb", 9) &&
		      !gr_renames("flycast2021", "NAOMI/ikaruga.zip", 5) &&
		      gr_renames("flycast2021", "Crazy Taxi/ct.zip", 0) &&
		      !gr_renames("mgba", "BIOS/neogeo.zip", 4) &&
		      !gr_renames("mgba", "../x.gb", 2) && !gr_renames("mgba", "a//x.gb", 2) &&
		      !gr_renames("mgba", "x.gb", 4) && !gr_renames("mgba", "Rom Hacks", 9));
		CHECK(!strcmp(gd_state_base("Tekken 6/EBOOT.PBP", "Tekken 6", false), "Tekken 6") &&
		      !strcmp(gd_state_base("Rom Hacks/x.gb", "x", false), "x.gb") &&
		      !strcmp(gd_state_base("x.gb", "x", true), "x.gb"));
	}

	printf("a cartridge:\n");
	CHECK(rename_game(&GB, "Tetris (World).gb", "Tetris DX Test", &why, &done) && why == GR_OK);
	CHECK(!done.failed && done.copied == 1);
	CHECK(!there("Roms/Game Boy/Tetris (World).gb") && there("Roms/Game Boy/Tetris DX Test.gb"));
	CHECK(there("Roms/Game Boy/Tetris (World) (Rev 1).gb"));                 /* the neighbour */
	CHECK(there("Saves/Tetris (World).srm") && there("Saves/Tetris DX Test.srm"));   /* copied */
	CHECK(there("Saves/Tetris (World) (Rev 1).srm"));
	CHECK(there("Roms/Game Boy/.media/Tetris DX Test.png") && !there("Roms/Game Boy/.media/Tetris (World).png"));
	CHECK(there("Roms/Game Boy/.media/Tetris DX Test.mp4"));
	CHECK(there("Roms/Game Boy/.media/.before/Tetris DX Test.png"));
	CHECK(there("Roms/Game Boy/.cheevos/Tetris DX Test.set"));
	/* its cheats follow it; the Rev 1's stay */
	CHECK(there("Cheats/Game Boy/Tetris DX Test.cht") && !there("Cheats/Game Boy/Tetris (World).cht"));
	CHECK(there("Cheats/Game Boy/Tetris DX Test.gb.cht") && !there("Cheats/Game Boy/Tetris (World).gb.cht"));
	CHECK(there("Cheats/Game Boy/.libretro/Tetris DX Test/Tetris (World) (Game Genie).cht") &&
	      !there("Cheats/Game Boy/.libretro/Tetris (World)"));
	CHECK(there("Cheats/Game Boy/Tetris (World) (Rev 1).cht"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris DX Test.gb.auto.state") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.auto.bmp") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.3.state") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.auto.state"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris DX Test.gb.undo.state") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.undo.state"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris (World) (Rev 1).gb.auto.state"));
	CHECK(!db_game_title(db_lib(), "Game Boy", "Tetris DX Test.gb", t, sizeof t));   /* emptied */
	CHECK(db_game_get(db_lib(), "Game Boy", "Tetris DX Test.gb", &m) && !strcmp(m.year, "1989"));
	CHECK(!db_game_get(db_lib(), "Game Boy", "Tetris (World).gb", &m));
	CHECK(fav_is("GB", "Tetris DX Test.gb") && !fav_is("GB", "Tetris (World).gb"));
	fav_load();
	CHECK(fav_is("GB", "Tetris DX Test.gb") && !fav_is("GB", "Tetris (World).gb"));
	CHECK(db_get_str(db_lib(), "pak.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "memory"));
	CHECK(!db_has(db_lib(), "pak.GB.Tetris (World).gb"));
	/* rename_moves_map_and_stick */
	CHECK(db_get_str(db_lib(), "map.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "a:b,b:a"));
	CHECK(db_get_str(db_lib(), "stick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "1"));
	CHECK(!db_has(db_lib(), "map.GB.Tetris (World).gb") && !db_has(db_lib(), "stick.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "map.GB.Tetris (World) (Rev 1).gb"));            /* the neighbour's */
	/* and its own Left Stick as D-pad (src/lstick.h) */
	CHECK(db_get_str(db_lib(), "lstick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "off"));
	CHECK(!db_has(db_lib(), "lstick.GB.Tetris (World).gb"));
	/* Its cheats that are on, and its first cheat's question, follow it */
	CHECK(db_get_str(db_lib(), "cheats.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "0badf00d"));
	CHECK(db_has(db_lib(), "cheats-asked.GB.Tetris DX Test.gb"));
	CHECK(!db_has(db_lib(), "cheats.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "artsrc.Game Boy/Tetris DX Test") && !db_has(db_lib(), "artsrc.Game Boy/Tetris (World)"));
	CHECK(db_has(db_lib(), "sess.100.100.GB\tTetris DX Test.gb") && db_has(db_lib(), "sess.200.200.GB\tTetris DX Test.gb"));
	CHECK(!db_has(db_lib(), "sess.100.100.GB\tTetris (World).gb"));
	CHECK(db_has(db_lib(), "sess.300.300.GBC\tTetris (World).gbc"));       /* the other's */

	printf("its saves in the console's folder, its clock and the installer's backups:\n");
	put("Roms/Game Boy/Pokemon Gold.gb", "rom");
	put("Saves/Game Boy/Pokemon Gold.srm", "save");
	put("Saves/Game Boy/Pokemon Gold.rtc", "clock");
	put("Saves/Game Boy/Pokemon Gold.srm.bak", "older");
	put("Saves/Game Boy/Pokemon Gold.srm.bak3", "oldest");                    /* .bak2 restored */
	put("Saves/Pokemon Gold.rtc", "flat clock");
	put("Saves/Pokemon Gold.srm.bak", "flat older");
	put("shared/.zyperos/Game Boy/Pokemon Gold.gb.1.state.bak", "state older");
	put("shared/.zyperos/Game Boy/Pokemon Gold.gb.1.bmp.bak", "picture older");
	/* not its backups: another game's, and names that only start like one */
	put("Saves/Game Boy/Pokemon Gold (Rev 1).srm.bak", "the other's");
	put("Saves/Game Boy/Pokemon Gold.srm.bak1", "not a backup");
	put("Saves/Game Boy/Pokemon Gold.srm.bakup", "not a backup");
	put("Saves/Game Boy/Pokemon Gold.srm.bak02", "not a backup");
	CHECK(rename_game(&GB, "Pokemon Gold.gb", "Pokemon Gold Test", &why, &done) && why == GR_OK);
	CHECK(!done.failed && !done.copied);
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm") && !there("Saves/Game Boy/Pokemon Gold.srm"));
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.rtc") && !there("Saves/Game Boy/Pokemon Gold.rtc"));
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm.bak") && there("Saves/Game Boy/Pokemon Gold Test.srm.bak3"));
	CHECK(!there("Saves/Game Boy/Pokemon Gold.srm.bak") && !there("Saves/Game Boy/Pokemon Gold.srm.bak3"));
	CHECK(there("Saves/Pokemon Gold Test.rtc") && !there("Saves/Pokemon Gold.rtc"));
	CHECK(there("Saves/Pokemon Gold Test.srm.bak") && !there("Saves/Pokemon Gold.srm.bak"));
	CHECK(there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.state.bak") &&
	      there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.bmp.bak"));
	CHECK(there("Saves/Game Boy/Pokemon Gold (Rev 1).srm.bak") && there("Saves/Game Boy/Pokemon Gold.srm.bak1") &&
	      there("Saves/Game Boy/Pokemon Gold.srm.bakup") && there("Saves/Game Boy/Pokemon Gold.srm.bak02"));
	/* a backup under the new name already there: refused, nothing moved */
	put("Saves/Game Boy/Lone Test.srm.bak", "someone else's");
	CHECK(!rename_game(&GB, "Pokemon Gold Test.gb", "Lone Test", &why, &done) && why == GR_TAKEN);
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm.bak") && there("Roms/Game Boy/Pokemon Gold Test.gb"));

	/* A game played before Sync was on has two saves: the old one at the top of
	 * Saves/, and the one played since in the console's folder, which is read
	 * first. Both take the new name, or the game starts from the old one */
	printf("a save from before Sync, and the one played since:\n");
	put("Roms/Game Boy/Kirby (USA).gb", "rom");
	put("Saves/Kirby (USA).srm", "before Sync");
	put("Saves/Game Boy/Kirby (USA).srm", "played since");
	put("Saves/Game Boy/Kirby (USA).srm.unread", "old");
	put("Saves/Game Boy/Kirby (USA).srm.tmp", "no name yet");
	put("Saves/Game Boy/.Kirby (USA).srm.unread-newer", "newer");
	put("Saves/Game Boy/.Kirby (USA).srm.zyperos-kept", "half");
	CHECK(rename_game(&GB, "Kirby (USA).gb", "Kirby", &why, &done) && !done.failed && !done.copied);
	CHECK(reads("Saves/Game Boy/Kirby.srm", "played since") && reads("Saves/Kirby.srm", "before Sync"));
	CHECK(!there("Saves/Game Boy/Kirby (USA).srm") && !there("Saves/Kirby (USA).srm"));
	CHECK(there("Saves/Game Boy/Kirby.srm.unread") && there("Saves/Game Boy/Kirby.srm.tmp") &&
	      there("Saves/Game Boy/.Kirby.srm.unread-newer") && there("Saves/Game Boy/.Kirby.srm.zyperos-kept"));
	CHECK(!there("Saves/Game Boy/Kirby (USA).srm.unread") && !there("Saves/Game Boy/Kirby (USA).srm.tmp") &&
	      !there("Saves/Game Boy/.Kirby (USA).srm.unread-newer") &&
	      !there("Saves/Game Boy/.Kirby (USA).srm.zyperos-kept"));
	/* Stopped before either save: the new name has none, and never the old one
	 * alone. Between the two: it has the one played since */
	g_stop = "Saves/Game Boy/Kirby.srm";
	CHECK(rename_game(&GB, "Kirby.gb", "Kirby A", &why, &done));
	CHECK(!there("Saves/Kirby A.srm") && !there("Saves/Game Boy/Kirby A.srm"));
	CHECK(reads("Saves/Game Boy/Kirby.srm", "played since") && reads("Saves/Kirby.srm", "before Sync"));
	put("Roms/Game Boy/Kirby.gb", "rom");
	g_stop = "Saves/Kirby.srm";
	CHECK(rename_game(&GB, "Kirby.gb", "Kirby B", &why, &done));
	CHECK(reads("Saves/Game Boy/Kirby B.srm", "played since") && !there("Saves/Kirby B.srm"));
	CHECK(reads("Saves/Kirby.srm", "before Sync"));
	g_stop = NULL;
	/* The card refuses the console's folder: the one at the top stays too, or
	 * the new name would start from it. The same when the console's is one with
	 * no name yet. Said as files that stayed */
	if (geteuid()) {
		static const char *const HAS[] = { "Saves/Game Boy/Metroid.srm", "Saves/Game Boy/Metroid.srm.tmp" };
		char dir[1200], at[1200];

		snprintf(dir, sizeof dir, "%s/Game Boy", saves);
		for (int k = 0; k < 2; k++) {
			put("Roms/Game Boy/Metroid.gb", "rom");
			put(HAS[k], "played since");
			put("Saves/Metroid.srm", "before Sync");
			put("Saves/Metroid.rtc", "its clock");
			put("Saves/Metroid.srm.unread", "old");
			chmod(dir, 0555);
			CHECK(rename_game(&GB, "Metroid.gb", k ? "Metroid B" : "Metroid A", &why, &done) && done.failed == 4);
			chmod(dir, 0755);
			CHECK(reads(HAS[k], "played since") && reads("Saves/Metroid.srm", "before Sync"));
			CHECK(there("Saves/Metroid.rtc") && there("Saves/Metroid.srm.unread"));
			CHECK(!there("Saves/Metroid A.srm") && !there("Saves/Metroid B.srm") &&
			      !there("Saves/Metroid A.rtc") && !there("Saves/Metroid B.rtc"));
			snprintf(at, sizeof at, "%s/%s", root, HAS[k]);
			unlink(at);
		}
	}
	/* A save in the console's folder under the new name is another game's, or
	 * one a deleted game left there: refused, both as they were */
	put("Saves/Game Boy/Kirby C.srm", "another's");
	CHECK(!rename_game(&GB, "Kirby B.gb", "Kirby C", &why, &done) && why == GR_TAKEN);
	CHECK(reads("Saves/Game Boy/Kirby C.srm", "another's") && reads("Saves/Game Boy/Kirby B.srm", "played since"));
	/* A game of the same stem on another shelf has its own in its folder: this
	 * one's moves, the one at the top is both's and is copied */
	put("Roms/Game Boy/Zelda.gb", "rom");
	put("Roms/Game Boy Color/Zelda.gbc", "rom");
	put("Saves/Zelda.srm", "both's");
	put("Saves/Game Boy/Zelda.srm", "this one's");
	put("Saves/Game Boy Color/Zelda.srm", "the other's");
	CHECK(rename_game(&GB, "Zelda.gb", "Link", &why, &done) && !done.failed && done.copied == 1);
	CHECK(reads("Saves/Game Boy/Link.srm", "this one's") && !there("Saves/Game Boy/Zelda.srm"));
	CHECK(reads("Saves/Link.srm", "both's") && reads("Saves/Zelda.srm", "both's"));
	CHECK(reads("Saves/Game Boy Color/Zelda.srm", "the other's") && !there("Saves/Game Boy Color/Link.srm"));

	printf("refused, nothing moved:\n");
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "a/b", &why, &done) && why == GR_BAD_NAME);
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "Tetris DX Test", &why, &done) && why == GR_SAME);
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "tetris (world) (rev 1)", &why, &done) && why == GR_TAKEN);
	put("Saves/Lone.srm", "someone else's");
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "Lone", &why, &done) && why == GR_TAKEN);
	CHECK(there("Roms/Game Boy/Tetris DX Test.gb") && !there("Roms/Game Boy/Lone.gb"));
	put("Roms/Arcade/mslug.zip", "set");
	put("Roms/Arcade/neogeo.zip", "bios");
	CHECK(!rename_game(&ARC, "mslug.zip", "Metal Slug", &why, &done) && why == GR_KEEPS_NAME);
	put("Roms/Ports/Celeste.sh", "#!/bin/sh");
	CHECK(!rename_game(&PRT, "Celeste.sh", "Celeste 2", &why, &done) && why == GR_KEEPS_NAME);
	CHECK(there("Roms/Arcade/mslug.zip") && there("Roms/Ports/Celeste.sh"));

	printf("the name shown, for a game whose file keeps its name:\n");
	{
		char o[256], shown[LIB_NAME];
		game_meta dl = { 0 }, got;
		game_list l = { 0 };
		int k;

		/* The rule: which games rename their file, which only the name */
		CHECK(gr_shown_only("fbneo", "mslug.zip", 0) && gr_shown_only("mame2003_plus", "galaga.zip", 0) &&
		      gr_shown_only("port", "Celeste.sh", 0) && gr_shown_only("flycast2021", "ikaruga.zip", 0) &&
		      gr_shown_only("flycast2021", "NAOMI/ikaruga.zip", 5) && gr_shown_only("mgba", "neogeo.zip", 0));
		CHECK(!gr_shown_only("mgba", "Tetris (World).gb", 0) && !gr_shown_only("flycast2021", "Crazy Taxi.chd", 0) &&
		      !gr_shown_only("flycast2021", "Crazy Taxi/ct.zip", 0) && !gr_shown_only("pcsx_rearmed", "Crash (USA).cue", 0));
		for (k = 0; k < 2; k++) {        /* every game is one or the other */
			const char *f = k ? "galaga.zip" : "Tetris (World).gb", *c = k ? "mame" : "mgba";

			CHECK(gr_renames(c, f, 0) != gr_shown_only(c, f, 0));
		}
		CHECK(!gr_shown_only("fbneo", "../x.zip", 2) && !gr_shown_only("fbneo", "", 0) &&
		      !gr_shown_only(NULL, "mslug.zip", 0));
		/* A shown name is a title: what a file's name cannot hold is fine */
		CHECK(gr_shown_ok("  Metal Slug:  Super Vehicle-001/2 ", o, sizeof o) &&
		      !strcmp(o, "Metal Slug: Super Vehicle-001/2"));
		CHECK(gr_shown_ok("", o, sizeof o) && !o[0] && gr_shown_ok("   ", o, sizeof o) && !o[0]);
		CHECK(!gr_shown_ok("bad \xc3", o, sizeof o));

		/* Named: the file and everything by its name stay; no games row */
		put("Saves/mslug.srm", "save");
		put("Roms/Arcade/.media/mslug.png", "png");
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "Metal Slug") == GR_OK);
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug"));
		CHECK(there("Roms/Arcade/mslug.zip") && !there("Roms/Arcade/Metal Slug.zip") &&
		      there("Saves/mslug.srm") && there("Roms/Arcade/.media/mslug.png"));
		CHECK(!db_game_get(db_lib(), "Arcade", "mslug.zip", &got) &&
		      !db_game_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", " Metal  Slug ") == GR_SAME);
		/* The shelf, read again: the scan's names are the player's first */
		lib_scan(roms, "Arcade", ARC.exts, &l);
		for (k = 0; k < l.count; k++)
			if (!strcmp(l.items[k].file, "mslug.zip")) CHECK(!strcmp(l.items[k].title, "Metal Slug"));
			else if (!strcmp(l.items[k].file, "neogeo.zip")) CHECK(!strcmp(l.items[k].title, "neogeo"));
		CHECK(l.count == 2);
		lib_free(&l);

		/* A download of names (db_game_set) writes the title, not the
		 * player's name: the player's is still the one shown */
		snprintf(dl.title, sizeof dl.title, "Metal Slug - Super Vehicle-001");
		snprintf(dl.year, sizeof dl.year, "1996");
		CHECK(db_game_set(db_lib(), "Arcade", "mslug.zip", &dl));
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug"));
		CHECK(db_game_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o) &&
		      !strcmp(o, "Metal Slug - Super Vehicle-001"));
		lib_scan(roms, "Arcade", ARC.exts, &l);
		for (k = 0; k < l.count; k++)
			if (!strcmp(l.items[k].file, "mslug.zip")) CHECK(!strcmp(l.items[k].title, "Metal Slug"));
		lib_free(&l);

		/* Back: an empty name, the downloaded title shown again */
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "") == GR_OK);
		CHECK(!db_user_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug - Super Vehicle-001"));
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "") == GR_SAME);
		/* ...or that name typed: nothing of the player's kept */
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "MS") == GR_OK);
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "Metal Slug - Super Vehicle-001") == GR_OK);
		CHECK(!db_user_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));

		/* A port: its script keeps its name; back is the file's name */
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste Classic") == GR_OK);
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste Classic") && there("Roms/Ports/Celeste.sh"));
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste") == GR_OK);
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste") && !db_user_title(db_lib(), "Ports", "Celeste.sh", o, sizeof o));

		/* Deleted (Delete Game's library rows, gd_forget): the name goes */
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste Classic") == GR_OK);
		gd_forget("Ports", "PRT", "Celeste.sh");
		CHECK(!db_user_title(db_lib(), "Ports", "Celeste.sh", o, sizeof o));
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste"));
		/* A file renamed shows its new name, whatever name was kept */
		CHECK(db_user_title_set(db_lib(), "Game Boy", "Tetris DX Test.gb", "Kept"));
		CHECK(db_user_title_set(db_lib(), "Game Boy", "Tetris DX Redux.gb", "Stale"));
		CHECK(rename_game(&GB, "Tetris DX Test.gb", "Tetris DX Redux", &why, &done) && why == GR_OK);
		CHECK(!db_user_title(db_lib(), "Game Boy", "Tetris DX Test.gb", o, sizeof o) &&
		      !db_user_title(db_lib(), "Game Boy", "Tetris DX Redux.gb", o, sizeof o));
		lib_display_title(db_lib(), "Game Boy", "Tetris DX Redux.gb", "Tetris DX Redux", shown, sizeof shown);
		CHECK(!strcmp(shown, "Tetris DX Redux"));
		CHECK(rename_game(&GB, "Tetris DX Redux.gb", "Tetris DX Test", &why, &done) && why == GR_OK);
	}

	printf("a change of case:\n");
	CHECK(rename_game(&GB, "Tetris DX Test.gb", "TETRIS DX TEST", &why, &done) && why == GR_OK && !done.failed);
	CHECK(listed("Roms/Game Boy", "TETRIS DX TEST.gb") && !listed("Roms/Game Boy", "Tetris DX Test.gb"));
	CHECK(listed("Saves", "TETRIS DX TEST.srm"));

	printf("a disc sheet and a disc folder:\n");
	put("Roms/PlayStation/Crash (USA).cue", "FILE \"Crash (USA).bin\" BINARY");
	put("Roms/PlayStation/Crash (USA).bin", "bin");
	put("Roms/PlayStation/Crash (USA).sbi", "sbi");
	put("Saves/Crash (USA).srm", "card");
	/* files Diatom moved aside */
	put("Saves/Crash (USA).srm.unread", "old");
	put("Saves/Crash (USA).srm.unread2", "older");
	put("Saves/Crash (USA).srm.tmp", "no name yet");
	put("Saves/.Crash (USA).srm.unread-newer", "newer");
	/* and kept as maybe its own data: named by it, so they go along, past one
	 * that a game of the new name left */
	put("Saves/.Crash (USA).srm.zyperos-kept", "half");
	put("Saves/.Crash (USA).srm.zyperos-kept2", "half 2");
	put("Saves/.Crash Bandicoot.srm.zyperos-kept", "another game's");
	put("Roms/PlayStation/Final Fantasy VII/Final Fantasy VII.m3u", "FF7 (Disc 1).chd");
	put("Roms/PlayStation/Final Fantasy VII/FF7 (Disc 1).chd", "chd");
	put("shared/.zyperos/PlayStation/Final Fantasy VII.m3u.auto.state", "st");
	put("Roms/PlayStation/.media/Final Fantasy VII.png", "png");
	CHECK(rename_game(&PS1, "Crash (USA).cue", "Crash Bandicoot", &why, &done) && !done.failed);
	CHECK(there("Roms/PlayStation/Crash Bandicoot.cue") && there("Roms/PlayStation/Crash Bandicoot.sbi"));
	CHECK(there("Roms/PlayStation/Crash (USA).bin") && !there("Roms/PlayStation/Crash Bandicoot.bin"));
	CHECK(there("Saves/Crash Bandicoot.srm") && !there("Saves/Crash (USA).srm"));
	CHECK(there("Saves/Crash Bandicoot.srm.unread") && there("Saves/Crash Bandicoot.srm.unread2") &&
	      there("Saves/.Crash Bandicoot.srm.unread-newer") && !there("Saves/.Crash (USA).srm.unread-newer") &&
	      there("Saves/Crash Bandicoot.srm.tmp") && !there("Saves/Crash (USA).srm.tmp") &&
	      !there("Saves/Crash (USA).srm.unread") && !there("Saves/Crash (USA).srm.unread2"));
	CHECK(there("Saves/.Crash Bandicoot.srm.zyperos-kept") && there("Saves/.Crash Bandicoot.srm.zyperos-kept2") &&
	      there("Saves/.Crash Bandicoot.srm.zyperos-kept3") && !there("Saves/.Crash (USA).srm.zyperos-kept") &&
	      !there("Saves/.Crash (USA).srm.zyperos-kept2"));
	CHECK(rename_game(&PS1, "Final Fantasy VII/Final Fantasy VII.m3u", "FF VII", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "FF VII/Final Fantasy VII.m3u"));
	CHECK(there("Roms/PlayStation/FF VII/FF7 (Disc 1).chd") && !there("Roms/PlayStation/Final Fantasy VII"));
	CHECK(there("shared/.zyperos/PlayStation/Final Fantasy VII.m3u.auto.state"));   /* the disc's */
	CHECK(there("Roms/PlayStation/.media/FF VII.png"));

	printf("a hooked folder:\n");
	put("Roms/ScummVM/Sky/sky.scummvm", "sky");
	put("shared/.zyperos/ScummVM/Sky.auto.state", "st");
	CHECK(rename_game(&SCUMM, "Sky/sky.scummvm", "Beneath a Steel Sky", &why, &done) && !done.failed);
	CHECK(there("Roms/ScummVM/Beneath a Steel Sky/sky.scummvm"));
	CHECK(there("shared/.zyperos/ScummVM/Beneath a Steel Sky.auto.state"));

	printf("in a folder of games:\n");
	put("Roms/Game Boy/Rom Hacks/Pokemon Brown.gb", "rom");
	put("Roms/Game Boy/Rom Hacks/Pokemon Crystal Clear.gb", "rom");
	put("Roms/Game Boy/Rom Hacks/Gen 2/Pokemon Prism.gb", "rom");
	put("Roms/Game Boy/.media/Pokemon Brown.png", "png");
	put("Saves/Pokemon Brown.srm", "save");
	put("shared/.zyperos/Game Boy/Pokemon Brown.gb.auto.state", "st");
	put("shared/.zyperos/Game Boy/Pokemon Prism.gb.auto.state", "st");
	fav_toggle("GB", "Rom Hacks/Pokemon Brown.gb");
	fav_save();
	session("GB", "Rom Hacks/Pokemon Brown.gb", 400);
	CHECK(rename_game(&GB, "Rom Hacks/Pokemon Brown.gb", "Brown Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Rom Hacks/Brown Remix.gb"));
	CHECK(there("Roms/Game Boy/Rom Hacks/Brown Remix.gb") && !there("Roms/Game Boy/Rom Hacks/Pokemon Brown.gb"));
	CHECK(there("Roms/Game Boy/Rom Hacks/Pokemon Crystal Clear.gb") &&      /* the folder stays */
	      there("Roms/Game Boy/Rom Hacks/Gen 2/Pokemon Prism.gb"));
	CHECK(!there("Roms/Game Boy/Brown Remix") && !there("Roms/Game Boy/Brown Remix.gb"));
	CHECK(there("Saves/Brown Remix.srm") && !there("Saves/Pokemon Brown.srm"));
	CHECK(there("shared/.zyperos/Game Boy/Brown Remix.gb.auto.state") &&
	      !there("shared/.zyperos/Game Boy/Pokemon Brown.gb.auto.state"));
	CHECK(there("Roms/Game Boy/.media/Brown Remix.png") && !there("Roms/Game Boy/.media/Pokemon Brown.png"));
	CHECK(fav_is("GB", "Rom Hacks/Brown Remix.gb") && !fav_is("GB", "Rom Hacks/Pokemon Brown.gb"));
	CHECK(db_has(db_lib(), "sess.400.400.GB\tRom Hacks/Brown Remix.gb") &&
	      !db_has(db_lib(), "sess.400.400.GB\tRom Hacks/Pokemon Brown.gb"));
	/* Two folders deep */
	CHECK(rename_game(&GB, "Rom Hacks/Gen 2/Pokemon Prism.gb", "Prism", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Rom Hacks/Gen 2/Prism.gb") && there("Roms/Game Boy/Rom Hacks/Gen 2/Prism.gb"));
	CHECK(there("shared/.zyperos/Game Boy/Prism.gb.auto.state") && !there("Roms/Game Boy/Prism.gb"));
	/* A name another game has in any folder of the shelf: one .media for all */
	CHECK(!rename_game(&GB, "TETRIS DX TEST.gb", "pokemon crystal clear", &why, &done) && why == GR_TAKEN);
	CHECK(!rename_game(&GB, "Rom Hacks/Brown Remix.gb", "Tetris (World) (Rev 1)", &why, &done) &&
	      why == GR_TAKEN);
	CHECK(there("Roms/Game Boy/TETRIS DX TEST.gb") && there("Roms/Game Boy/Rom Hacks/Brown Remix.gb"));

	printf("a disc sheet and a disc folder in a folder of games:\n");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.cue", "FILE \"Spyro Hack.bin\" BINARY");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.bin", "bin");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.sbi", "sbi");
	put("Roms/PlayStation/PS1 Hacks/Crash Hack.chd", "chd");    /* two games: a folder of them */
	put("Roms/PlayStation/Spyro Hack.sbi", "another's");
	put("Roms/PlayStation/PS1 Hacks/FF7 Hack/FF7 Hack.m3u", "FF7 Hack (Disc 1).chd");
	put("Roms/PlayStation/PS1 Hacks/FF7 Hack/FF7 Hack (Disc 1).chd", "chd");
	put("Roms/PlayStation/.media/FF7 Hack.png", "png");
	CHECK(rename_game(&PS1, "PS1 Hacks/Spyro Hack.cue", "Spyro Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "PS1 Hacks/Spyro Remix.cue"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Remix.cue") && there("Roms/PlayStation/PS1 Hacks/Spyro Remix.sbi"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Hack.bin"));             /* named in the sheet */
	CHECK(there("Roms/PlayStation/Spyro Hack.sbi") && !there("Roms/PlayStation/Spyro Remix.sbi"));
	CHECK(rename_game(&PS1, "PS1 Hacks/FF7 Hack/FF7 Hack.m3u", "FF7 Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "PS1 Hacks/FF7 Remix/FF7 Hack.m3u"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/FF7 Remix/FF7 Hack (Disc 1).chd") &&
	      !there("Roms/PlayStation/PS1 Hacks/FF7 Hack"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Remix.cue") && there("Roms/PlayStation/PS1 Hacks/Crash Hack.chd") &&
	      !there("Roms/PlayStation/FF7 Remix"));
	CHECK(there("Roms/PlayStation/.media/FF7 Remix.png"));

	printf("a PSP game's EBOOT.PBP:\n");
	put("Roms/PSP/Tekken 6/EBOOT.PBP", "pbp");
	put("shared/.zyperos/PSP/Tekken 6.auto.state", "st");
	CHECK(rename_game(&PSP, "Tekken 6/EBOOT.PBP", "Tekken Six", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Tekken Six/EBOOT.PBP") && there("Roms/PSP/Tekken Six/EBOOT.PBP"));
	CHECK(there("shared/.zyperos/PSP/Tekken Six.auto.state") && !there("shared/.zyperos/PSP/Tekken 6.auto.state"));

	printf("EmulationStation's:\n");
	put("Roms/nds/Mario Kart DS (USA).nds", "rom");
	put("Roms/nds/images/Mario Kart DS (USA)-image.png", "png");
	put("Roms/nds/videos/Mario Kart DS (USA)-video.mp4", "mp4");
	put("Roms/nds/gamelist.xml",
	    "<gameList>\n<game>\n<path>./Mario Kart DS (USA).nds</path>\n<name>Mario Kart DS</name>\n"
	    "<image>./images/Mario Kart DS (USA)-image.png</image>\n</game>\n</gameList>\n");
	CHECK(rename_game(&NDS, "Mario Kart DS (USA).nds", "MKDS", &why, &done) && !done.failed && done.es_list);
	CHECK(there("Roms/nds/MKDS.nds") && there("Roms/nds/images/MKDS-image.png") &&
	      there("Roms/nds/videos/MKDS-video.mp4") && !there("Roms/nds/images/Mario Kart DS (USA)-image.png"));
	{
		char p[1200], buf[400] = "";
		FILE *f;

		snprintf(p, sizeof p, "%s/nds/gamelist.xml", roms);
		if ((f = fopen(p, "r"))) { size_t r = fread(buf, 1, sizeof buf - 1, f); buf[r] = '\0'; fclose(f); }
		CHECK(strstr(buf, "<path>./MKDS.nds</path>") && strstr(buf, "<image>./images/MKDS-image.png</image>"));
	}
	/* Its entry for a game in a folder of games: "./Hacks/..." */
	put("Roms/nds/Hacks/Mario Kart Plus.nds", "rom");
	put("Roms/nds/images/Mario Kart Plus-image.png", "png");
	put("Roms/nds/gamelist.xml",
	    "<gameList>\n<game>\n<path>./MKDS.nds</path>\n<name>Mario Kart DS</name>\n"
	    "<image>./images/MKDS-image.png</image>\n</game>\n"
	    "<game>\n<path>./Hacks/Mario Kart Plus.nds</path>\n<name>Mario Kart Plus</name>\n"
	    "<image>./images/Mario Kart Plus-image.png</image>\n</game>\n</gameList>\n");
	es_forget();
	CHECK(rename_game(&NDS, "Hacks/Mario Kart Plus.nds", "MK Plus", &why, &done) && !done.failed && done.es_list);
	CHECK(!strcmp(P.new_file, "Hacks/MK Plus.nds") && there("Roms/nds/Hacks/MK Plus.nds") &&
	      there("Roms/nds/images/MK Plus-image.png") && !there("Roms/nds/images/Mario Kart Plus-image.png"));
	{
		char p[1200], buf[1200] = "";
		FILE *f;

		snprintf(p, sizeof p, "%s/nds/gamelist.xml", roms);
		if ((f = fopen(p, "r"))) { size_t r = fread(buf, 1, sizeof buf - 1, f); buf[r] = '\0'; fclose(f); }
		CHECK(strstr(buf, "<path>./Hacks/MK Plus.nds</path>") &&
		      strstr(buf, "<image>./images/MK Plus-image.png</image>") &&
		      strstr(buf, "<path>./MKDS.nds</path>"));
	}

	printf("on a second card, files kept beside a save:\n");
	{
		char mount[300];

		snprintf(mount, sizeof mount, "%s/card2", root);
		snprintf(roms, sizeof roms, "%s/Roms", mount);
		snprintf(saves, sizeof saves, "%s/Saves", mount);
		snprintf(states, sizeof states, "%s/shared/.zyperos", mount);
		snprintf(cheats, sizeof cheats, "%s/Cheats", mount);
		put("card2/Roms/Game Boy/Wario (USA).gb", "rom");
		put("card2/Saves/.Wario (USA).srm.zyperos-kept", "an older and longer save");
		/* Two the rename of the save takes along by itself (src/card2io.h):
		 * a kept one and the .tmp on the save's own data */
		twin("card2/Saves/Wario (USA).srm", "card2/Saves/.Wario (USA).srm.zyperos-kept2", "card");
		twin("card2/Saves/Wario (USA).srm", "card2/Saves/Wario (USA).srm.tmp", "card");
		card2io_mount(mount);
		char list[300];

		snprintf(list, sizeof list, "%s/list", root);
		card2io_recase_list(list);
		CHECK(rename_game(&GB, "Wario (USA).gb", "Wario", &why, &done) && !done.failed);
		/* and no line of the list is left behind */
		CHECK(!there("list"));
		card2io_recase_list(NULL);
		CHECK(reads("card2/Saves/Wario.srm", "card"));
		CHECK(!there("card2/Saves/.Wario (USA).srm.zyperos-kept") && !there("card2/Saves/.Wario (USA).srm.zyperos-kept2") &&
		      !there("card2/Saves/Wario (USA).srm.tmp"));
		CHECK(there("card2/Saves/.Wario.srm.zyperos-kept") && there("card2/Saves/.Wario.srm.zyperos-kept2") &&
		      there("card2/Saves/.Wario.srm.zyperos-kept3"));

		/* A file that is under neither name is still said, also where another
		 * of its size sits under the new one */
		put("card2/Roms/Game Boy/Yoshi (USA).gb", "rom");
		put("card2/Saves/Yoshi (USA).srm", "card");
		put("card2/Saves/.Yoshi (USA).srm.zyperos-kept", "half");
		put("card2/Saves/.Yoshi.srm.zyperos-kept", "more");
		g_lose = "card2/Saves/.Yoshi (USA).srm.zyperos-kept";
		CHECK(rename_game(&GB, "Yoshi (USA).gb", "Yoshi", &why, &done) && done.failed == 1);
		put("card2/Roms/Game Boy/Toad (USA).gb", "rom");
		put("card2/Saves/Toad (USA).srm", "card");
		put("card2/Saves/Toad (USA).srm.tmp", "no name yet");
		g_lose = "card2/Saves/Toad (USA).srm.tmp";
		CHECK(rename_game(&GB, "Toad (USA).gb", "Toad", &why, &done) && done.failed == 1);
		g_lose = NULL;

		/* A full system card: refused and told why, the files as they were.
		 * Delete works, and then the rename does */
		put("card2/Roms/Game Boy/Daisy (USA).gb", "rom");
		put("card2/Saves/Daisy (USA).srm", "card");
		put("card2/Saves/goes", "goes");
		card2io_recase_list(list);
		g_full = list;
		CHECK(!rename_game(&GB, "Daisy (USA).gb", "Daisy", &why, &done) && why == GR_OK && done.full &&
		      !done.game_moved);
		CHECK(there("card2/Roms/Game Boy/Daisy (USA).gb") && reads("card2/Saves/Daisy (USA).srm", "card") &&
		      !there("card2/Roms/Game Boy/Daisy.gb"));
		{
			char goes[400];

			snprintf(goes, sizeof goes, "%s/card2/Saves/goes", root);
			CHECK(!card2io_unlink(goes) && !there("card2/Saves/goes"));
		}
		g_full = NULL;
		CHECK(rename_game(&GB, "Daisy (USA).gb", "Daisy", &why, &done) && done.game_moved && !done.full &&
		      reads("card2/Saves/Daisy.srm", "card"));
		card2io_recase_list(NULL);
		card2io_mount(NULL);
	}

	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("gamern: %d FAILED\n", failures); return 1; }
	printf("gamern: ok\n");
	return 0;
}
