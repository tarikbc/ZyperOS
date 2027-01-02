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
 * With Sync on (sync_on): the saves and states stay under the old name, byte
 * for byte and with their times, since another device takes a file renamed
 * for one deleted; the new name has copies of them. A rename back takes the
 * place of the save it left there, which goes to the older copies; one that
 * was played since stays; and any other save under the new name refuses the
 * rename. A power cut at every step, and a card that fails at every step: both
 * names have their saves whole.
 *
 * Links src/gamern.c, src/gamedel.c, src/esmedia.c, src/library.c,
 * src/db.c, src/favorites.c, src/stats.c, src/portinfo.c and
 * src/syncconfl.c, and not SDL.
 */
#include "../src/synclists.h"
#include "../src/card2io.h"
#include "../src/collect.h"
#include "../src/db.h"
#include "../src/favorites.h"
#include "../src/gamern.h"
#include "../src/gamern_ask.h"
#include "../src/library.h"
#include "../src/stats.h"
#include "../src/syncconfl.h"
#include "../src/synchold.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utime.h>

static char root[64] = "/tmp/zyperos-gamern-check-XXXXXX";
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
static const shelf MD = { "megadrive", "MD", "genesis_plus_gx", "md,bin" };   /* one shelf, two folders */
static const shelf MD2 = { "md", "MD", "genesis_plus_gx", "md,bin" };
static const shelf PSP = { "PSP", "PSP", "ppsspp", "iso,cso,chd,pbp" };

static const shelf BOR = { "OpenBOR", "OPENBOR", "OpenBOR", "pak" };

static const shelf *ALL[] = { &GB, &GBC, &PS1, &ARC, &SCUMM, &NDS, &PRT, &PSP, &MD, &MD2, &BOR };
#define NSHELVES ((int)(sizeof ALL / sizeof ALL[0]))

/* Rename game `file` of `s` to `to`, against every other game on the card's
 * shelves as lib_scan_listing lists them; `p` holds the plan after */
static gr_plan P;
/* The rename stops where the file whose path ends so was to be moved, NULL for
 * nowhere: the plan's steps before it are done, and no other */
static const char *g_stop;
/* What Sync shares (gd_card.keep_saves) */
static unsigned g_sync;
/* A power cut: the process ends at this call of fsync. A card that fails: it
 * answers with an error from this one on */
static int g_cut, g_fail, g_fail_as = EIO, g_synced;
static const char *g_list;       /* the start's list, looked at for an older copy's line */
static bool g_older_line;

static const char *g_lose;                  /* gone between the plan and the run */

/* A full system card: the list of renames, and it alone, cannot be flushed.
 * The Makefile builds this check with -Dfsync=check_fsync */
static const char *g_full;   /* the list, while its card is full */
static const char *g_unwritten;   /* a folder that cannot be flushed */
#undef fsync
int fsync(int fd);
int check_fsync(int fd);
int check_fsync(int fd)
{
	struct stat a, b;

	g_synced++;
	if (g_cut && g_synced == g_cut) kill(getpid(), SIGKILL);
	if (g_fail && g_synced == g_fail) { errno = g_fail_as; return -1; }
	if (g_list) {
		char b[4096];
		FILE *f = fopen(g_list, "r");

		while (f && fgets(b, sizeof b, f)) g_older_line |= strstr(b, "/.stversions/") != NULL;
		if (f) fclose(f);
	}
	if (g_full && !fstat(fd, &a) && !stat(g_full, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino) {
		errno = ENOSPC;
		return -1;
	}
	if (g_unwritten && !fstat(fd, &a) && !stat(g_unwritten, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino) {
		errno = EIO;
		return -1;
	}
	return fsync(fd);
}

static bool rename_game(const shelf *s, const char *file, const char *to, gr_why *why, gr_done *done)
{
	static game_list lists[NSHELVES];
	static gd_other others[512];
	int no = 0, i, k;
	gd_card card = { roms, saves, states, cheats, g_sync, true };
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
		gr_follow(s->folder, s->tag, old_file, old_name, P.new_file, P.new_name, P.shared);
	}
	return done->game_moved;
}

static void session(const char *tag, const char *file, int t)
{
	char key[600];

	snprintf(key, sizeof key, "sess.%d.%d.%s\t%s", t, t, tag, file);
	db_set_str(db_lib(), key, "60\texit");
}

/* A folder the card spells in other capitals than systems.cfg's, as a card's
 * one name in both spellings: a link where the host tells capitals apart */
static void spelled(const char *card_name, const char *cfg_name)
{
	char at[1200];

	snprintf(at, sizeof at, "%s/%s", root, cfg_name);
	if (symlink(card_name, at) && errno != EEXIST) CHECK(!"the other spelling was not made");
}

/* A rename asked by its path (src/gamern_ask.h), as the File Transfer page's
 * is: the systems are the check's shelves */
static system_cfg g_cfg[NSHELVES];
static gr_system g_sys[NSHELVES];
static gr_places g_at;

static gr_asked ask_rename(const char *rel, const char *to)
{
	static gr_asked got;
	char from[1200];

	snprintf(from, sizeof from, "%s/%s", root, rel);
	gr_ask(&g_at, g_sys, NSHELVES, from, to, &got);
	return got;
}

static void asked_rows(void)
{
	static char playing[400], roms2[400], saves2[1200];
	gr_asked got;

	for (int i = 0; i < NSHELVES; i++) {
		snprintf(g_cfg[i].folder, sizeof g_cfg[i].folder, "%s", ALL[i]->folder);
		snprintf(g_cfg[i].tag, sizeof g_cfg[i].tag, "%s", ALL[i]->tag);
		snprintf(g_cfg[i].core, sizeof g_cfg[i].core, "%s", ALL[i]->core);
		snprintf(g_cfg[i].exts, sizeof g_cfg[i].exts, "%s", ALL[i]->exts);
		g_sys[i] = (gr_system){ &g_cfg[i], ALL[i]->folder, NULL };
	}
	snprintf(playing, sizeof playing, "%s/.playing", root);
	snprintf(roms2, sizeof roms2, "%s/card2/Roms", root);
	g_at = (gr_places){ roms, NULL, saves, states, cheats, playing, NULL, 0 };

	printf("a rename asked by its path:\n");
	put("Roms/Game Boy/Page (USA).gb", "rom");
	put("Saves/Page (USA).srm", "save");
	put("shared/.zyperos/Game Boy/Page (USA).gb.auto.state", "st");
	put("Roms/Game Boy/.media/Page (USA).png", "png");
	fav_toggle("GB", "Page (USA).gb");
	got = ask_rename("Roms/Game Boy/Page (USA).gb", "Page.gb");
	CHECK(got.how == GR_ASK_DONE && !got.partly && !strcmp(got.new_file, "Page.gb"));
	CHECK(there("Roms/Game Boy/Page.gb") && !there("Roms/Game Boy/Page (USA).gb"));
	CHECK(reads("Saves/Page.srm", "save") && !there("Saves/Page (USA).srm"));
	CHECK(there("shared/.zyperos/Game Boy/Page.gb.auto.state"));
	CHECK(there("Roms/Game Boy/.media/Page.png"));
	CHECK(fav_is("GB", "Page.gb") && !fav_is("GB", "Page (USA).gb"));

	/* Other capitals alone */
	got = ask_rename("Roms/Game Boy/Page.gb", "PAGE.gb");
	CHECK(got.how == GR_ASK_DONE && reads("Saves/PAGE.srm", "save"));
	/* Another extension: a rename does not change what the file is */
	got = ask_rename("Roms/Game Boy/PAGE.gb", "PAGE.gbc");
	CHECK(got.how == GR_ASK_ENDING && there("Roms/Game Boy/PAGE.gb"));
	/* The extension's capitals alone: the favorite and the library's rows go
	 * by the exact name, so it is not renamed past them */
	got = ask_rename("Roms/Game Boy/PAGE.gb", "PAGE.GB");
	CHECK(got.how == GR_ASK_ENDING && fav_is("GB", "PAGE.gb"));

	/* A save two systems share is copied, so the other game keeps its own */
	put("Roms/Game Boy/Both.gb", "rom");
	put("Roms/Game Boy Color/Both.gbc", "rom");
	put("Saves/Both.srm", "shared");
	got = ask_rename("Roms/Game Boy/Both.gb", "Alone.gb");
	CHECK(got.how == GR_ASK_DONE && reads("Saves/Alone.srm", "shared") && reads("Saves/Both.srm", "shared"));

	/* A name another game has */
	put("Roms/Game Boy/Gold.gb", "rom");
	got = ask_rename("Roms/Game Boy/Alone.gb", "Gold.gb");
	CHECK(got.how == GR_ASK_REFUSED && got.why == GR_TAKEN && there("Roms/Game Boy/Alone.gb"));

	/* The game .playing names */
	put(".playing", "GB\nAlone.gb\n");
	got = ask_rename("Roms/Game Boy/Alone.gb", "Later.gb");
	CHECK(got.how == GR_ASK_OPEN && there("Roms/Game Boy/Alone.gb"));
	{
		char p[1200];

		snprintf(p, sizeof p, "%s/.playing", root);
		CHECK(!unlink(p));
	}

	/* An arcade set keeps its name */
	put("Roms/Arcade/dino.zip", "set");
	got = ask_rename("Roms/Arcade/dino.zip", "Dinosaurs.zip");
	CHECK(got.how == GR_ASK_REFUSED && got.why == GR_KEEPS_NAME && there("Roms/Arcade/dino.zip"));

	/* No game: a save, and a folder games are kept in */
	put("Roms/Game Boy/Hacks/In.gb", "rom");
	CHECK(ask_rename("Saves/Alone.srm", "x.srm").how == GR_ASK_NOT_A_GAME);
	CHECK(ask_rename("Roms/Game Boy/Hacks", "Mods").how == GR_ASK_NOT_A_GAME);

	/* A folder that is the game takes the name; the file in it does not */
	put("Roms/PlayStation/Set One/Set One.m3u", "a.chd\n");
	put("Roms/PlayStation/Set One/a.chd", "chd");
	got = ask_rename("Roms/PlayStation/Set One/Set One.m3u", "Other.m3u");
	CHECK(got.how == GR_ASK_IN_FOLDER);
	got = ask_rename("Roms/PlayStation/Set One", "Set Two");
	CHECK(got.how == GR_ASK_DONE && !strcmp(got.new_file, "Set Two/Set One.m3u"));

	/* A file a sheet or an .m3u names, or keeps beside itself, is not renamed
	 * alone: the sheet is the one to rename. The .m3u where there is one */
	put("Roms/PlayStation/Cut.cue", "FILE \"Cut (Track 1).bin\" BINARY\n");
	put("Roms/PlayStation/Cut (Track 1).bin", "bin");
	got = ask_rename("Roms/PlayStation/Cut (Track 1).bin", "Other.bin");
	CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Cut.cue") &&
	      there("Roms/PlayStation/Cut (Track 1).bin"));
	put("Roms/PlayStation/Pair.m3u", "Pair (Disc 1).cue\n");
	put("Roms/PlayStation/Pair (Disc 1).cue", "FILE \"Pair (Disc 1).bin\" BINARY\n");
	put("Roms/PlayStation/Pair (Disc 1).bin", "bin");
	got = ask_rename("Roms/PlayStation/Pair (Disc 1).cue", "One.cue");
	CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Pair.m3u"));
	got = ask_rename("Roms/PlayStation/Pair (Disc 1).bin", "One.bin");
	CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Pair.m3u"));
	put("Roms/PlayStation/Copy.ccd", "ccd");
	put("Roms/PlayStation/Copy.img", "img");
	got = ask_rename("Roms/PlayStation/Copy.img", "Else.img");
	CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Copy.ccd"));
	/* Discs in a folder of their own that an .m3u beside it names */
	put("Roms/PlayStation/Wide.m3u", "discs/a.chd\n");
	put("Roms/PlayStation/discs/a.chd", "chd");
	got = ask_rename("Roms/PlayStation/discs", "cds");
	CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Wide.m3u"));
	/* One no sheet names is any file */
	put("Roms/PlayStation/Loose.bin", "bin");
	CHECK(ask_rename("Roms/PlayStation/Loose.bin", "Looser.bin").how == GR_ASK_NOT_A_GAME);
	/* In a folder that is the game, the folder is the one to rename */
	got = ask_rename("Roms/PlayStation/Set Two/a.chd", "b.chd");
	CHECK(got.how == GR_ASK_IN_FOLDER && there("Roms/PlayStation/Set Two/a.chd"));

	/* With a shelf not known nothing is renamed. Root reads any folder */
	if (geteuid()) {
		char shut[1200];

		put("Roms/Game Boy/Shut.gb", "rom");
		put("Roms/Game Boy Color/Shut.gbc", "rom");
		put("Saves/Shut.srm", "both");
		snprintf(shut, sizeof shut, "%s/Roms/Game Boy Color", root);
		CHECK(!chmod(shut, 0));
		got = ask_rename("Roms/Game Boy/Shut.gb", "Open.gb");
		CHECK(!chmod(shut, 0755));
		CHECK(got.how == GR_ASK_REFUSED && got.why == GR_OK && there("Roms/Game Boy/Shut.gb") &&
		      reads("Saves/Shut.srm", "both") && !there("Saves/Open.srm"));
	}

	/* The page sends a folder as the card spells it, which need not be
	 * systems.cfg's spelling: the game is found all the same, on either card */
	{
		static system_cfg gba;
		gr_system one = { &gba, NULL, NULL };
		char from[1200];

		snprintf(gba.folder, sizeof gba.folder, "Advance");
		snprintf(gba.tag, sizeof gba.tag, "GBA");
		snprintf(gba.core, sizeof gba.core, "mgba");
		snprintf(gba.exts, sizeof gba.exts, "gba,cue");
		one.folder2 = "Advance";
		put("Roms/advance/Caps (USA).gba", "rom");
		put("Saves/Caps (USA).srm", "caps");
		spelled("advance", "Roms/Advance");
		snprintf(from, sizeof from, "%s/Roms/advance/Caps (USA).gba", root);
		gr_ask(&g_at, &one, 1, from, "Caps.gba", &got);
		CHECK(got.how == GR_ASK_DONE && reads("Saves/Caps.srm", "caps") &&
		      there("Roms/advance/Caps.gba"));
		put("Roms/advance/Disc.cue", "FILE \"Disc.bin\" BINARY\n");
		put("Roms/advance/Disc.bin", "bin");
		snprintf(from, sizeof from, "%s/Roms/advance/Disc.bin", root);
		gr_ask(&g_at, &one, 1, from, "Other.bin", &got);
		CHECK(got.how == GR_ASK_NAMED && !strcmp(got.file, "Disc.cue"));

		put("card2/Roms/advance/Far (USA).gba", "rom");
		put("Saves/Far (USA).srm", "far");
		spelled("advance", "card2/Roms/Advance");
		snprintf(from, sizeof from, "%s/card2/Roms/advance/Far (USA).gba", root);
		g_at.roms2 = roms2;
		gr_ask(&g_at, &one, 1, from, "Far.gba", &got);
		g_at.roms2 = NULL;
		CHECK(got.how == GR_ASK_DONE && reads("Saves/Far.srm", "far") &&
		      there("card2/Roms/advance/Far.gba"));
	}

	/* Some of its files would not be written out: said, not "done" alone */
	put("Roms/Game Boy/Half.gb", "rom");
	put("Saves/Half.srm", "save");
	snprintf(saves2, sizeof saves2, "%s", saves);
	g_unwritten = saves2;
	got = ask_rename("Roms/Game Boy/Half.gb", "Halved.gb");
	g_unwritten = NULL;
	CHECK(got.how == GR_ASK_DONE && got.partly);

	/* A game of the second card: its save is on the system card */
	put("card2/Roms/Game Boy/Two.gb", "rom");
	put("Saves/Two.srm", "two");
	g_at.roms2 = roms2;
	got = ask_rename("card2/Roms/Game Boy/Two.gb", "Three.gb");
	CHECK(got.how == GR_ASK_DONE && !got.hidden && there("card2/Roms/Game Boy/Three.gb") &&
	      reads("Saves/Three.srm", "two"));

	/* ...and the copy spelled in other capitals is the same copy */
	put("Roms/Game Boy/Cased.gb", "rom");
	put("card2/Roms/Game Boy/CASED.gb", "rom");
	got = ask_rename("card2/Roms/Game Boy/CASED.gb", "Upper.gb");
	CHECK(got.how == GR_ASK_DONE && got.hidden);

	/* The second card's copy of a game the system card has: the shelves show
	 * the system card's, which keeps its favorite and its save */
	put("Roms/Game Boy/Twice.gb", "rom");
	put("card2/Roms/Game Boy/Twice.gb", "rom");
	put("Saves/Twice.srm", "twice");
	fav_toggle("GB", "Twice.gb");
	got = ask_rename("card2/Roms/Game Boy/Twice.gb", "Copy.gb");
	g_at.roms2 = NULL;
	CHECK(got.how == GR_ASK_DONE && got.hidden && there("card2/Roms/Game Boy/Copy.gb"));
	CHECK(fav_is("GB", "Twice.gb") && !fav_is("GB", "Copy.gb"));
	CHECK(reads("Saves/Twice.srm", "twice") && reads("Saves/Copy.srm", "twice"));
}

#define CARD "AAAA-1111"


/* The rows a game under a folder of games has, by its launch path */
static void rows_for(const char *file)
{
	game_meta m = { 0 };
	char key[800];

	snprintf(m.year, sizeof m.year, "1991");
	CHECK(db_game_set(db_lib(), "Game Boy", file, &m));
	CHECK(db_user_title_set(db_lib(), "Game Boy", file, "Mine"));
	CHECK(fav_toggle("GB", file));    /* on: a name no earlier row left a favorite */
	CHECK(fav_save());                 /* as the launcher does */
	snprintf(key, sizeof key, "pak.GB.%s", file);
	db_set_str(db_lib(), key, "own");
	snprintf(key, sizeof key, "sess.7.7.GB\t%s", file);
	db_set_str(db_lib(), key, "60\texit");
	snprintf(key, sizeof key, "core.GB.%s", file);
	db_set_str(db_dev(), key, "gambatte");
}

/* ...all of them under `file`, and none left under `was` */
static bool rows_at(const char *file, const char *was)
{
	game_meta m = { 0 };
	char key[800], v[64];
	int c = coll_find("Kept");

	if (!db_game_get(db_lib(), "Game Boy", file, &m) || db_game_get(db_lib(), "Game Boy", was, &m)) return false;
	if (!db_user_title(db_lib(), "Game Boy", file, v, sizeof v) || strcmp(v, "Mine")) return false;
	if (!fav_is("GB", file) || fav_is("GB", was)) return false;
	snprintf(key, sizeof key, "pak.GB.%s", file);
	if (!db_get_str(db_lib(), key, v, sizeof v, NULL)) return false;
	snprintf(key, sizeof key, "sess.7.7.GB\t%s", file);
	if (!db_get_str(db_lib(), key, v, sizeof v, NULL)) return false;
	snprintf(key, sizeof key, "core.GB.%s", was);
	if (db_get_str(db_dev(), key, v, sizeof v, NULL)) return false;
	snprintf(key, sizeof key, "core.GB.%s", file);
	if (!db_get_str(db_dev(), key, v, sizeof v, NULL)) return false;
	return c >= 0 && coll_has(c, "Game Boy", file) && !coll_has(c, "Game Boy", was);
}

static void moved_dir(const char *from, const char *to)
{
	char a[1200], b[1200];

	snprintf(a, sizeof a, "%s/%s", root, from);
	snprintf(b, sizeof b, "%s/%s", root, to);
	CHECK(!rename(a, b));
}

/* A shelf that reads two folders (src/library.h, "The folders of one shelf"):
 * the page's rename and move see both, as the game menu's do */
static void shelf_folder_rows(void)
{
	static gr_system sys[NSHELVES + 1];
	gr_asked got;
	char from[1200], to[1200];
	int gb = 0;

	printf("a shelf with two folders:\n");
	for (int i = 0; i < NSHELVES; i++) {
		sys[i] = g_sys[i];
		if (!strcmp(g_cfg[i].folder, "Game Boy")) gb = i;
	}
	sys[NSHELVES] = (gr_system){ &g_cfg[gb], NULL, "GB" };
	put("Roms/Game Boy/Shelf Twin.gb", "rom");
	put("Roms/GB/Shelf Other.gb", "rom");
	put("Saves/Shelf Other.srm", "other");

	/* A name the other folder has: the shelf would list one of the two.
	 * No save at it, which would refuse it by itself */
	put("Roms/GB/Shelf Taken.gb", "rom");
	snprintf(from, sizeof from, "%s/Roms/Game Boy/Shelf Twin.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Shelf Taken.gb", &got);
	CHECK(got.how == GR_ASK_REFUSED && got.why == GR_TAKEN && there("Roms/Game Boy/Shelf Twin.gb"));

	/* Both have the name: the other keeps the save too, and it is to come
	 * onto the shelf */
	put("Roms/Game Boy/Shelf Same.gb", "a");
	put("Roms/GB/Shelf Same.gb", "b");
	put("Saves/Shelf Same.srm", "kept");
	fav_toggle("GB", "Shelf Same.gb");
	snprintf(from, sizeof from, "%s/Roms/Game Boy/Shelf Same.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Shelf New.gb", &got);
	CHECK(got.how == GR_ASK_DONE && got.twice);
	CHECK(reads("Saves/Shelf New.srm", "kept") && reads("Saves/Shelf Same.srm", "kept"));
	CHECK(fav_is("GB", "Shelf New.gb"));

	/* One folder alone had it */
	snprintf(from, sizeof from, "%s/Roms/Game Boy/Shelf New.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Shelf Newer.gb", &got);
	CHECK(got.how == GR_ASK_DONE && !got.twice && !there("Saves/Shelf New.srm"));

	/* A game in the second folder is a game of the shelf */
	fav_toggle("GB", "Shelf Other.gb");
	snprintf(from, sizeof from, "%s/Roms/GB/Shelf Other.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Shelf Else.gb", &got);
	CHECK(got.how == GR_ASK_DONE && there("Roms/GB/Shelf Else.gb"));
	CHECK(reads("Saves/Shelf Else.srm", "other") && fav_is("GB", "Shelf Else.gb"));

	/* ...and its move is noted as any other's */
	put("Roms/GB/Shelf Deep/D.gb", "rom");
	fav_toggle("GB", "Shelf Deep/D.gb");
	CHECK(fav_save());
	snprintf(from, sizeof from, "%s/Roms/GB/Shelf Deep", root);
	snprintf(to, sizeof to, "%s/Roms/GB/Shelf Deeper", root);
	CHECK(gr_move_note(&g_at, sys, NSHELVES + 1, from, to) == GR_MOVE_FOLLOWS);
	moved_dir("Roms/GB/Shelf Deep", "Roms/GB/Shelf Deeper");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 1);
	CHECK(fav_is("GB", "Shelf Deeper/D.gb") && !fav_is("GB", "Shelf Deep/D.gb"));
}

static bool a_noted(const char *key, const char *value, void *ctx)
{
	(void)key;
	(void)value;
	++*(int *)ctx;
	return true;
}

/* How many moves wait */
static int noted(void)
{
	int n = 0;

	db_each_prefix(db_lib(), "moving.", a_noted, &n);
	return n;
}

static gr_move_how ask_move(const char *from, const char *to)
{
	char a[1200], b[1200];

	snprintf(a, sizeof a, "%s/%s", root, from);
	snprintf(b, sizeof b, "%s/%s", root, to);
	return gr_move_note(&g_at, g_sys, NSHELVES, a, b);
}

/* A folder of games renamed or moved (src/gamern_ask.h): the library follows,
 * the games keep their names, saves and states go by those and stay */
static void folder_rows(void)
{
	char t[64];

	printf("a folder of games renamed or moved:\n");
	coll_load(root);
	put("Roms/Game Boy/Packs/One.gb", "rom");
	rows_for("Packs/One.gb");
	CHECK(coll_create("Kept", "Game Boy", "Packs/One.gb") >= 0);

	CHECK(!gr_moves_waiting());
	CHECK(ask_move("Roms/Game Boy/Packs", "Roms/Game Boy/Sets") == GR_MOVE_FOLLOWS);
	CHECK(gr_moves_waiting());         /* all that a start asks (main.c) */
	moved_dir("Roms/Game Boy/Packs", "Roms/Game Boy/Sets");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 1);
	CHECK(!gr_moves_waiting());
	CHECK(rows_at("Sets/One.gb", "Packs/One.gb"));
	CHECK(gr_moves_finish(NULL, CARD, 0) == 0);

	/* Into a folder in another: the same */
	put("Roms/Game Boy/Kept/.keep", "");
	CHECK(ask_move("Roms/Game Boy/Sets", "Roms/Game Boy/Kept/Sets") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Sets", "Roms/Game Boy/Kept/Sets");
	/* A power cut between the two: the rows are still the old ones, all of
	 * them, and the next start finishes */
	CHECK(rows_at("Sets/One.gb", "Kept/Sets/One.gb"));
	coll_free();                       /* as at a start: none read yet */
	CHECK(gr_moves_finish(root, CARD, 0) == 1);
	CHECK(rows_at("Kept/Sets/One.gb", "Sets/One.gb"));

	/* A cut before the folder moved: nothing follows, and the note goes */
	CHECK(ask_move("Roms/Game Boy/Kept/Sets", "Roms/Game Boy/Never") == GR_MOVE_FOLLOWS);
	CHECK(gr_moves_finish(NULL, CARD, 0) == 0);
	moved_dir("Roms/Game Boy/Kept/Sets", "Roms/Game Boy/Never");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 0 && rows_at("Kept/Sets/One.gb", "Never/One.gb"));
	moved_dir("Roms/Game Boy/Never", "Roms/Game Boy/Kept/Sets");

	/* The game .playing names is under it */
	put(".playing", "GB\nKept/Sets/One.gb\n");
	CHECK(ask_move("Roms/Game Boy/Kept", "Roms/Game Boy/Held") == GR_MOVE_OPEN);
	snprintf(t, sizeof t, "GB\n%s\n", "Elsewhere.gb");
	put(".playing", t);

	/* Out of the console's folder: not followed */
	CHECK(ask_move("Roms/Game Boy/Kept", "Roms/Game Boy Color/Kept") == GR_MOVE_PLAIN);

	/* The second card's folder, holding a copy of a system card's game: that
	 * game's rows stay with it */
	put("Roms/Game Boy/Dup/Same.gb", "rom");
	put("card2/Roms/Game Boy/Dup/Same.gb", "rom");
	put("card2/Roms/Game Boy/Dup/Only.gb", "rom");
	rows_for("Dup/Same.gb");
	rows_for("Dup/Only.gb");
	g_at.roms2 = NULL;
	{
		static char roms2[400];

		snprintf(roms2, sizeof roms2, "%s/card2/Roms", root);
		g_at.roms2 = roms2;
		g_at.card2 = CARD;
	}
	CHECK(ask_move("card2/Roms/Game Boy/Dup", "card2/Roms/Game Boy/Dup2") == GR_MOVE_FOLLOWS);
	moved_dir("card2/Roms/Game Boy/Dup", "card2/Roms/Game Boy/Dup2");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 1);
	g_at.roms2 = NULL;
	g_at.card2 = NULL;
	CHECK(fav_is("GB", "Dup/Same.gb") && !fav_is("GB", "Dup2/Same.gb"));
	CHECK(fav_is("GB", "Dup2/Only.gb") && !fav_is("GB", "Dup/Only.gb"));

	/* One game's file moved into a folder of its console's: the same */
	put("Roms/Game Boy/Solo.gb", "rom");
	rows_for("Solo.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Solo.gb"));
	CHECK(ask_move("Roms/Game Boy/Solo.gb", "Roms/Game Boy/Kept/Solo.gb") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Solo.gb", "Roms/Game Boy/Kept/Solo.gb");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 1);
	CHECK(rows_at("Kept/Solo.gb", "Solo.gb"));
	/* ...and into another console's folder it is another game */
	CHECK(ask_move("Roms/Game Boy/Kept/Solo.gb", "Roms/Game Boy Color/Solo.gb") == GR_MOVE_PLAIN);
	put(".playing", "GB\nKept/Solo.gb\n");
	CHECK(ask_move("Roms/Game Boy/Kept/Solo.gb", "Roms/Game Boy/Solo.gb") == GR_MOVE_OPEN);
	put(".playing", "GB\nElsewhere.gb\n");

	/* The second card is out at the start after a cut: the rows are set aside,
	 * and a new game under the old name, on either card, gets none of them */
	{
		static char roms2[400];
		char a[1200], b[1200], t2[64];

		snprintf(roms2, sizeof roms2, "%s/card2/Roms", root);
		g_at.roms2 = roms2;
		g_at.card2 = CARD;
		snprintf(a, sizeof a, "%s/card2", root);
		snprintf(b, sizeof b, "%s/card2.out", root);
		put("card2/Roms/Game Boy/Away/Gone.gb", "the moved game");
		rows_for("Away/Gone.gb");
		CHECK(coll_add(coll_find("Kept"), "Game Boy", "Away/Gone.gb"));
		CHECK(ask_move("card2/Roms/Game Boy/Away", "card2/Roms/Game Boy/Away2") == GR_MOVE_FOLLOWS);
		moved_dir("card2/Roms/Game Boy/Away", "card2/Roms/Game Boy/Away2");
		CHECK(!rename(a, b));
		CHECK(gr_moves_finish(root, NULL, 0) == 0);
		CHECK(!fav_is("GB", "Away/Gone.gb") && !coll_has(coll_find("Kept"), "Game Boy", "Away/Gone.gb"));
		CHECK(!db_user_title(db_lib(), "Game Boy", "Away/Gone.gb", t2, sizeof t2));
		/* Still out at the next starts: the same */
		CHECK(gr_moves_finish(root, NULL, 0) == 0 && gr_moves_finish(root, "0000-0000", 0) == 0);
		CHECK(gr_moves_waiting() && !fav_is("GB", "Away/Gone.gb"));
		put("Roms/Game Boy/Away/Gone.gb", "another game, under the old name");
		db_set_str(db_lib(), "pak.GB.Away/Gone.gb", "new");
		CHECK(!rename(b, a));
		put("card2/Roms/Game Boy/Away/Gone.gb", "a third, on the second card");
		CHECK(gr_moves_finish(root, CARD, 0) == 1);
		CHECK(rows_at("Away2/Gone.gb", "Away/Gone.gb"));
		CHECK(db_get_str(db_lib(), "pak.GB.Away/Gone.gb", t2, sizeof t2, NULL) && !strcmp(t2, "new"));

		/* A game that is never found again: its note goes at the thirtieth
		 * start that looked for it */
		put("card2/Roms/Game Boy/Never/N.gb", "rom");
		rows_for("Never/N.gb");
		CHECK(ask_move("card2/Roms/Game Boy/Never", "card2/Roms/Game Boy/Never2") == GR_MOVE_FOLLOWS);
		snprintf(a, sizeof a, "%s/card2/Roms/Game Boy/Never/N.gb", root);
		CHECK(!unlink(a));
		for (int i = 0; i < GR_NOTE_STARTS - 1; i++) CHECK(gr_moves_finish(root, CARD, 0) == 0);
		CHECK(noted() == 1);
		CHECK(gr_moves_finish(root, CARD, 0) == 0 && noted() == 0);
		CHECK(fav_is("GB", "Never/N.gb"));
		g_at.roms2 = NULL;
		g_at.card2 = NULL;
	}
}

/* A time as another read of a FAT card may give it */
static void set_time(const char *rel, long long mtime)
{
	char p[1200];
	struct utimbuf t = { (time_t)mtime, (time_t)mtime };

	snprintf(p, sizeof p, "%s/%s", root, rel);
	CHECK(!utime(p, &t));
}

static long long time_of(const char *rel)
{
	char p[1200];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return stat(p, &st) ? 0 : (long long)st.st_mtime;
}

typedef struct { const char *gone; int told; } told_ctx;

static bool a_row_of(const char *key, const char *value, void *ctx)
{
	told_ctx *t = ctx;

	(void)value;
	if (strstr(key, t->gone) || strstr(key, "moved")) t->told++;
	return true;
}

/* Rows of `gone` under the keys every reader goes by */
static int live_rows(const char *gone)
{
	static const char *const P[] = { "fav.", "sess.", "pak." };
	told_ctx t = { gone, 0 };

	for (size_t i = 0; i < sizeof P / sizeof P[0]; i++) db_each_prefix(db_lib(), P[i], a_row_of, &t);
	db_each_prefix(db_dev(), "core.", a_row_of, &t);
	return t.told;
}

/* How many lines of this handheld's lists file name `what` */
static int told_lines(const char *what)
{
	char p[1200], line[1024];
	int n = 0;
	FILE *f;

	snprintf(p, sizeof p, "%s/lists/AAAAAAA.txt", root);
	if (!(f = fopen(p, "r"))) return -1;
	while (fgets(line, sizeof line, f))
		if (strstr(line, what)) n++;
	fclose(f);
	return n;
}

static bool sync_lists(long long now)
{
	char dir[1200];
	synclists_result r;

	snprintf(dir, sizeof dir, "%s/lists", root);
	return synclists_merge(db_lib(), dir, "AAAAAAA", "This one", now, &r);
}

/* What a later start finishes */
/* How many rows are set aside, in both databases */
static int aside_rows(void)
{
	int n = 0;

	db_each_prefix(db_lib(), "aside.", a_noted, &n);
	db_each_prefix(db_dev(), "aside.", a_noted, &n);
	return n;
}

static void cut_rows(void)
{
	static char roms2[400];
	char a[1200], b[1200], v[64], line[1024];
	FILE *f;

	printf("a move finished at a later start:\n");
	coll_load(root);

	/* FAT keeps a time in steps of two seconds: the same game */
	put("lists/.keep", "");
	put("Roms/Game Boy/Odd.gb", "rom");
	set_time("Roms/Game Boy/Odd.gb", 1700000001);
	rows_for("Odd.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Odd.gb"));
	CHECK(ask_move("Roms/Game Boy/Odd.gb", "Roms/Game Boy/Kept/Odd.gb") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Odd.gb", "Roms/Game Boy/Kept/Odd.gb");
	set_time("Roms/Game Boy/Kept/Odd.gb", 1700000000);
	CHECK(gr_moves_finish(root, NULL, 0) == 1);
	CHECK(rows_at("Kept/Odd.gb", "Odd.gb"));
	/* ...and one cut before it moved is still where it was */
	set_time("Roms/Game Boy/Kept/Odd.gb", 1700000001);
	CHECK(ask_move("Roms/Game Boy/Kept/Odd.gb", "Roms/Game Boy/Odd.gb") == GR_MOVE_FOLLOWS);
	set_time("Roms/Game Boy/Kept/Odd.gb", 1700000002);
	CHECK(gr_moves_finish(root, NULL, 0) == 0 && noted() == 0);
	CHECK(rows_at("Kept/Odd.gb", "Odd.gb"));
	CHECK(time_of("Roms/Game Boy/Kept/Odd.gb") == 1700000002);

	/* A collection the card does not take (a folder stands where its new
	 * copy is written): the note stays, and the next finish writes it */
	{
		char tmp[1200];

		snprintf(tmp, sizeof tmp, "%s/Collections/Kept.txt.new", root);
		put("Roms/Game Boy/Full.gb", "rom");
		CHECK(coll_add(coll_find("Kept"), "Game Boy", "Full.gb"));
		CHECK(ask_move("Roms/Game Boy/Full.gb", "Roms/Game Boy/Kept/Full.gb") == GR_MOVE_FOLLOWS);
		moved_dir("Roms/Game Boy/Full.gb", "Roms/Game Boy/Kept/Full.gb");
		CHECK(!mkdir(tmp, 0755));
		gr_moves_finish(root, NULL, 0);
		CHECK(noted() == 1 && coll_has(coll_find("Kept"), "Game Boy", "Full.gb"));
		CHECK(!rmdir(tmp) && gr_moves_finish(root, NULL, 0) == 1 && noted() == 0);
		CHECK(coll_has(coll_find("Kept"), "Game Boy", "Kept/Full.gb"));
	}

	/* A card that will not read says nothing about a game: nothing set
	 * aside, no start counted */
	put("Roms/Game Boy/Err/E.gb", "rom");
	rows_for("Err/E.gb");
	CHECK(ask_move("Roms/Game Boy/Err", "Roms/Game Boy/Err2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Err", "Roms/Game Boy/Err2");
	snprintf(a, sizeof a, "%s/Roms/Game Boy/Err2", root);
	snprintf(b, sizeof b, "%s/Roms/Game Boy/Err2.held", root);
	CHECK(!rename(a, b) && !symlink("Err2", a));      /* a folder that cannot be opened */
	for (int i = 0; i <= GR_NOTE_STARTS; i++) CHECK(gr_moves_finish(root, NULL, 0) == 0);
	CHECK(noted() == 1 && fav_is("GB", "Err/E.gb"));
	CHECK(!unlink(a) && !rename(b, a));
	CHECK(gr_moves_finish(root, NULL, 0) == 1);
	CHECK(fav_is("GB", "Err2/E.gb") && !fav_is("GB", "Err/E.gb"));

	/* The second card left out for more starts than a note has: it waits */
	snprintf(roms2, sizeof roms2, "%s/card2/Roms", root);
	g_at.roms2 = roms2;
	g_at.card2 = CARD;
	snprintf(a, sizeof a, "%s/card2", root);
	snprintf(b, sizeof b, "%s/card2.out", root);
	put("card2/Roms/Game Boy/Drawer/D.gb", "in a drawer");
	rows_for("Drawer/D.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Drawer/D.gb"));
	CHECK(sync_lists(1797000000) && told_lines("fav\tGB\tDrawer/D.gb\t1") == 1);
	CHECK(ask_move("card2/Roms/Game Boy/Drawer", "card2/Roms/Game Boy/Shelf") == GR_MOVE_FOLLOWS);
	moved_dir("card2/Roms/Game Boy/Drawer", "card2/Roms/Game Boy/Shelf");
	CHECK(!rename(a, b));
	for (int i = 0; i < GR_NOTE_STARTS / 2; i++) CHECK(gr_moves_finish(root, NULL, 0) == 0);
	/* ...also with another card in its place */
	for (int i = 0; i <= GR_NOTE_STARTS / 2; i++) CHECK(gr_moves_finish(root, "0000-0000", 0) == 0);
	CHECK(noted() == 1);

	/* Nothing that reads the library is told of what waits */
	CHECK(live_rows("Drawer/") == 0);
	CHECK(!db_game_get(db_lib(), "Game Boy", "Drawer/D.gb", &(game_meta){ 0 }));
	CHECK(!coll_has(coll_find("Kept"), "Game Boy", "Drawer/D.gb"));
	snprintf(line, sizeof line, "%s/Collections/Kept.txt", root);
	CHECK((f = fopen(line, "r")) != NULL);
	while (f && fgets(line, sizeof line, f)) CHECK(!strstr(line, "moved") && !strstr(line, "Drawer/"));
	if (f) fclose(f);
	/* ...the other handhelds neither: the favorite is not told as taken off,
	 * and what another's list still says of the old name is not taken */
	CHECK(sync_lists(1797000100));
	CHECK(told_lines("fav\tGB\tDrawer/D.gb\t1") == 1 && told_lines("moved") == 0);
	CHECK(told_lines("fav\tGB\tDrawer/D.gb\t0") == 0);
	put("lists/BBBBBBB.txt", "zyperos-lists\t1\nname\tOther\n"
	    "fav\tGB\tDrawer/D.gb\t1\t1797000200\n"
	    "sess\t7.7.GB\tDrawer/D.gb\t60\texit\n");
	CHECK(sync_lists(1797000300));
	CHECK(live_rows("Drawer/") == 0);

	CHECK(!rename(b, a));
	CHECK(gr_moves_finish(root, CARD, 0) == 1 && noted() == 0);
	CHECK(rows_at("Shelf/D.gb", "Drawer/D.gb"));
	CHECK(!db_get_str(db_lib(), "sess.7.7.GB\tDrawer/D.gb", v, sizeof v, NULL));
	g_at.roms2 = NULL;
	g_at.card2 = NULL;

	/* The last start of a note: nothing of it stays aside. The rows take
	 * their old name back, where no newer one has it */
	put("Roms/Game Boy/Given/G.gb", "rom");
	rows_for("Given/G.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Given/G.gb"));
	CHECK(ask_move("Roms/Game Boy/Given", "Roms/Game Boy/Given2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Given", "Roms/Game Boy/Elsewhere");
	for (int i = 1; i < GR_NOTE_STARTS; i++) CHECK(gr_moves_finish(root, CARD, 0) == 0);
	CHECK(noted() == 1 && !fav_is("GB", "Given/G.gb"));
	CHECK(db_user_title_set(db_lib(), "Game Boy", "Given/G.gb", "Newer"));
	CHECK(gr_moves_finish(root, CARD, 0) == 0);
	CHECK(noted() == 0 && aside_rows() == 0);
	CHECK(db_user_title(db_lib(), "Game Boy", "Given/G.gb", v, sizeof v) && !strcmp(v, "Newer"));
	CHECK(db_game_get(db_lib(), "Game Boy", "Given/G.gb", &(game_meta){ 0 }));
	CHECK(fav_is("GB", "Given/G.gb") && coll_has(coll_find("Kept"), "Game Boy", "Given/G.gb"));
	CHECK(db_get_str(db_lib(), "sess.7.7.GB\tGiven/G.gb", v, sizeof v, NULL));
	CHECK(db_get_str(db_lib(), "pak.GB.Given/G.gb", v, sizeof v, NULL));
	CHECK(db_get_str(db_dev(), "core.GB.Given/G.gb", v, sizeof v, NULL));
	/* ...and another handheld's word on that name is taken again */
	put("lists/BBBBBBB.txt", "zyperos-lists\t1\nname\tOther\n"
	    "sess\t9.9.GB\tGiven/G.gb\t60\texit\n");
	CHECK(sync_lists(1797000400));
	CHECK(db_get_str(db_lib(), "sess.9.9.GB\tGiven/G.gb", v, sizeof v, NULL));

	/* A full collection gives up its own line, and nothing else waits for it */
	snprintf(line, sizeof line, "%s/Collections/Full.txt", root);
	CHECK((f = fopen(line, "w")) != NULL);
	if (f) {
		for (int i = 0; i < COLL_LINES - 1; i++) fprintf(f, "/Roms/Game Boy/filler%d.gb\n", i);
		fprintf(f, "/Roms/Game Boy/Big/B.gb\n");
		fclose(f);
	}
	coll_load(root);
	put("Roms/Game Boy/Big/B.gb", "rom");
	rows_for("Big/B.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Big/B.gb"));
	CHECK(ask_move("Roms/Game Boy/Big", "Roms/Game Boy/Big2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Big", "Roms/Game Boy/Big.away");
	CHECK(gr_moves_finish(root, CARD, 0) == 0 && noted() == 1);
	CHECK(coll_add(coll_find("Full"), "Game Boy", "taken its place.gb"));
	moved_dir("Roms/Game Boy/Big.away", "Roms/Game Boy/Big2");
	CHECK(gr_moves_finish(root, CARD, 0) == 1 && noted() == 0 && aside_rows() == 0);
	CHECK(fav_is("GB", "Big2/B.gb") && coll_has(coll_find("Kept"), "Game Boy", "Big2/B.gb"));
	CHECK(!coll_has(coll_find("Full"), "Game Boy", "Big2/B.gb"));

	/* A game on the second card with no serial to know the card by: no note,
	 * since no start could ever finish it */
	g_at.roms2 = roms2;
	g_at.card2 = NULL;
	put("card2/Roms/Game Boy/NoCard/N.gb", "rom");
	rows_for("NoCard/N.gb");
	CHECK(ask_move("card2/Roms/Game Boy/NoCard", "card2/Roms/Game Boy/NoCard2") == GR_MOVE_NOT_NOTED);
	CHECK(noted() == 0 && aside_rows() == 0);
	g_at.roms2 = NULL;

	/* A move the launcher could not finish, and the game moved again */
	put("Roms/Game Boy/Twice1/T.gb", "rom");
	rows_for("Twice1/T.gb");
	CHECK(ask_move("Roms/Game Boy/Twice1", "Roms/Game Boy/Twice2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Twice1", "Roms/Game Boy/Twice2");
	CHECK(ask_move("Roms/Game Boy/Twice2", "Roms/Game Boy/Twice3") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Twice2", "Roms/Game Boy/Twice3");
	CHECK(gr_moves_finish(NULL, NULL, 0) == 1 && noted() == 0);
	CHECK(fav_is("GB", "Twice3/T.gb") && !fav_is("GB", "Twice1/T.gb"));

	/* Another writer's transaction is open: no note, and that one is not
	 * ended for it */
	put("Roms/Game Boy/Held/H.gb", "rom");
	rows_for("Held/H.gb");
	CHECK(db_begin(db_lib()));
	CHECK(db_set_str(db_lib(), "other.writer", "1"));
	CHECK(ask_move("Roms/Game Boy/Held", "Roms/Game Boy/Held2") == GR_MOVE_NOT_NOTED);
	CHECK(db_commit(db_lib()));
	CHECK(db_get_str(db_lib(), "other.writer", v, sizeof v, NULL) && noted() == 0);
}

/* What Sync shares of a game's settings: which cheats are on, its Core choice
 * and the favorite. `was` NULL: all under `file`; else under both, or with
 * `stays` false under `file` alone */
static bool shared_at(const char *file, const char *was, bool stays)
{
	const char *at[2] = { file, was };
	bool ok = true;

	fav_load();
	for (int i = 0; i < 2 && at[i]; i++) {
		const bool want = !i || stays;
		char key[800], v[64];

		snprintf(key, sizeof key, "cheats.GB.%s", at[i]);
		if ((db_get_str(db_lib(), key, v, sizeof v, NULL) && !strcmp(v, "0badf00d")) != want) { printf("  %s\n", key); ok = false; }
		snprintf(key, sizeof key, "core.GB.%s", at[i]);
		if ((db_get_str(db_dev(), key, v, sizeof v, NULL) && !strcmp(v, "gambatte")) != want) { printf("  %s\n", key); ok = false; }
		if (fav_is("GB", at[i]) != want) { printf("  fav %s\n", at[i]); ok = false; }
		/* its own to this handheld: never in two places */
		snprintf(key, sizeof key, "cheats-asked.GB.%s", at[i]);
		if (db_has(db_lib(), key) != !i) { printf("  %s\n", key); ok = false; }
		snprintf(key, sizeof key, "pak.GB.%s", at[i]);
		if (db_has(db_lib(), key) != !i) { printf("  %s\n", key); ok = false; }
	}
	return ok;
}

static void shared_rows(const char *file)
{
	char key[800];

	rows_for(file);
	snprintf(key, sizeof key, "cheats.GB.%s", file);
	db_set_str(db_lib(), key, "0badf00d");
	snprintf(key, sizeof key, "cheats-asked.GB.%s", file);
	db_set_str(db_lib(), key, "1");
}

/* The player takes all three off again */
static void shared_off(const char *file)
{
	char key[800];

	snprintf(key, sizeof key, "cheats.GB.%s", file);
	db_del(db_lib(), key);
	snprintf(key, sizeof key, "core.GB.%s", file);
	db_del(db_dev(), key);
	CHECK(!fav_toggle("GB", file) && fav_save());
}

static bool none_on(const char *file)
{
	char c[800], k[800];

	fav_load();
	snprintf(c, sizeof c, "cheats.GB.%s", file);
	snprintf(k, sizeof k, "core.GB.%s", file);
	return !db_has(db_lib(), c) && !db_has(db_dev(), k) && !fav_is("GB", file);
}

/* With Sync on they stay under the old name too: another handheld has the game
 * by it, and one that goes here is sent as taken away */
static void settings_stay(void)
{
	const unsigned all = gr_synced(true, ~0u);
	gr_why why;
	gr_done done;

	printf("with Sync on, the settings it shares stay under the old name too:\n");
	g_sync = all;
	put("Roms/Game Boy/Zinc.gb", "rom");
	shared_rows("Zinc.gb");
	CHECK(sync_lists(1797001000) && told_lines("fav\tGB\tZinc.gb\t1") == 1);
	CHECK(rename_game(&GB, "Zinc.gb", "Zinc Two", &why, &done) && !done.failed);
	CHECK(shared_at("Zinc Two.gb", "Zinc.gb", true));
	CHECK(sync_lists(1797001001) && told_lines("fav\tGB\tZinc.gb\t1") == 1 && told_lines("fav\tGB\tZinc Two.gb\t1") == 1);
	/* and back */
	CHECK(rename_game(&GB, "Zinc Two.gb", "Zinc", &why, &done) && !done.failed);
	CHECK(shared_at("Zinc.gb", "Zinc Two.gb", true));

	/* A part of it shared: only that part */
	g_sync = all & ~GD_SYNC_LISTS;
	put("Roms/Game Boy/Zeal.gb", "rom");
	shared_rows("Zeal.gb");
	CHECK(rename_game(&GB, "Zeal.gb", "Zeal Two", &why, &done) && !done.failed);
	fav_load();
	CHECK(db_has(db_lib(), "cheats.GB.Zeal.gb") && db_has(db_dev(), "core.GB.Zeal.gb") && !fav_is("GB", "Zeal.gb"));
	g_sync = all & ~GD_SYNC_CHEATS;
	put("Roms/Game Boy/Zest.gb", "rom");
	shared_rows("Zest.gb");
	CHECK(rename_game(&GB, "Zest.gb", "Zest Two", &why, &done) && !done.failed);
	fav_load();
	CHECK(!db_has(db_lib(), "cheats.GB.Zest.gb") && !db_has(db_dev(), "core.GB.Zest.gb") && fav_is("GB", "Zest.gb"));

	/* Sync off: they follow, and nothing stays */
	g_sync = 0;
	put("Roms/Game Boy/Zone.gb", "rom");
	shared_rows("Zone.gb");
	CHECK(rename_game(&GB, "Zone.gb", "Zone Two", &why, &done) && !done.failed);
	CHECK(shared_at("Zone Two.gb", "Zone.gb", false));

	/* From a name to the same one: all of it stays, with Sync on and off */
	for (int k = 0; k < 2; k++) {
		const gr_keyed same = { "GB", "Zero.gb", "Zero.gb", NULL, k ? all : 0 };

		shared_rows("Zero.gb");
		gr_follow_many(&same, 1);
		CHECK(shared_at("Zero.gb", NULL, true));
		gd_forget("Game Boy", "GB", "Zero.gb");
	}

	/* A move the page noted */
	put("Roms/Game Boy/Stay/S.gb", "rom");
	shared_rows("Stay/S.gb");
	CHECK(ask_move("Roms/Game Boy/Stay", "Roms/Game Boy/Stay2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Stay", "Roms/Game Boy/Stay2");
	CHECK(gr_moves_finish(NULL, NULL, all) == 1);
	CHECK(shared_at("Stay2/S.gb", "Stay/S.gb", true));

	/* ...and one found only at a later start, its rows aside until then */
	put("Roms/Game Boy/Lost/L.gb", "rom");
	shared_rows("Lost/L.gb");
	CHECK(ask_move("Roms/Game Boy/Lost", "Roms/Game Boy/Lost2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Lost", "Roms/Game Boy/Lost.away");
	CHECK(gr_moves_finish(root, NULL, all) == 0 && noted() == 1);
	CHECK(!db_has(db_lib(), "cheats.GB.Lost/L.gb") && db_aside_has(db_lib(), "cheats.GB.Lost/L.gb"));
	CHECK(!db_has(db_dev(), "core.GB.Lost/L.gb") && db_aside_has(db_dev(), "core.GB.Lost/L.gb"));
	moved_dir("Roms/Game Boy/Lost.away", "Roms/Game Boy/Lost2");
	CHECK(gr_moves_finish(root, NULL, all) == 1 && noted() == 0);
	CHECK(shared_at("Lost2/L.gb", "Lost/L.gb", true));
	CHECK(aside_rows() == 0);

	printf("...and what the player took off under the new name is off after a rename back:\n");
	g_sync = all;
	put("Roms/Game Boy/Zebu.gb", "rom");
	shared_rows("Zebu.gb");
	CHECK(rename_game(&GB, "Zebu.gb", "Zebu Two", &why, &done) && !done.failed);
	shared_off("Zebu Two.gb");
	CHECK(rename_game(&GB, "Zebu Two.gb", "Zebu", &why, &done) && !done.failed);
	CHECK(none_on("Zebu.gb") && none_on("Zebu Two.gb"));
	/* A move the page noted, back */
	shared_off("Stay2/S.gb");
	CHECK(ask_move("Roms/Game Boy/Stay2", "Roms/Game Boy/Stay") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Stay2", "Roms/Game Boy/Stay");
	CHECK(gr_moves_finish(NULL, NULL, all) == 1);
	CHECK(none_on("Stay/S.gb"));
	/* ...one found at a later start: off is off, and another choice goes over the old one */
	for (int k = 0; k < 2; k++) {
		const char *from = k ? "Roms/Game Boy/Lost" : "Roms/Game Boy/Lost2", *to = k ? "Roms/Game Boy/Lost2" : "Roms/Game Boy/Lost";
		const char *file = k ? "Lost/L.gb" : "Lost2/L.gb", *then = k ? "Lost2/L.gb" : "Lost/L.gb";
		char key[800], v[64] = "";

		if (k) {
			snprintf(key, sizeof key, "cheats.GB.%s", then);
			db_set_str(db_lib(), key, "older");
			snprintf(key, sizeof key, "core.GB.%s", then);
			db_set_str(db_dev(), key, "older");
			snprintf(key, sizeof key, "cheats.GB.%s", file);
			db_set_str(db_lib(), key, "newer");
			snprintf(key, sizeof key, "core.GB.%s", file);
			db_set_str(db_dev(), key, "newer");
		} else shared_off(file);
		CHECK(ask_move(from, to) == GR_MOVE_FOLLOWS);
		moved_dir(from, "Roms/Game Boy/Lost.away");
		CHECK(gr_moves_finish(root, NULL, all) == 0 && noted() == 1);
		moved_dir("Roms/Game Boy/Lost.away", to);
		CHECK(gr_moves_finish(root, NULL, all) == 1 && noted() == 0 && aside_rows() == 0);
		if (!k) {
			CHECK(none_on(then));
			continue;
		}
		snprintf(key, sizeof key, "cheats.GB.%s", then);
		CHECK(db_get_str(db_lib(), key, v, sizeof v, NULL) && !strcmp(v, "newer"));
		snprintf(key, sizeof key, "core.GB.%s", then);
		CHECK(db_get_str(db_dev(), key, v, sizeof v, NULL) && !strcmp(v, "newer"));
	}
	/* A game with nothing of its own left is noted for it too */
	put("Roms/Game Boy/Bare/N.gb", "rom");
	db_set_str(db_lib(), "cheats.GB.Bare/N.gb", "0badf00d");
	CHECK(ask_move("Roms/Game Boy/Bare", "Roms/Game Boy/Bare2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Bare", "Roms/Game Boy/Bare2");
	CHECK(gr_moves_finish(NULL, NULL, all) == 1 && db_has(db_lib(), "cheats.GB.Bare/N.gb"));
	db_del(db_lib(), "cheats.GB.Bare2/N.gb");
	CHECK(ask_move("Roms/Game Boy/Bare2", "Roms/Game Boy/Bare") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Bare2", "Roms/Game Boy/Bare");
	gr_moves_finish(NULL, NULL, all);
	CHECK(!db_has(db_lib(), "cheats.GB.Bare/N.gb"));

	/* The other device renamed its game first, and what the player chose there
	 * came with Sync: this one's game takes the name and has none of its own */
	printf("...and what came with Sync for the new name stays when this one's game takes it:\n");
	put("Roms/Game Boy/Yak.gb", "rom");
	shared_rows("Yak Two.gb");
	CHECK(rename_game(&GB, "Yak.gb", "Yak Two", &why, &done) && !done.failed);
	CHECK(shared_at("Yak Two.gb", NULL, true));
	put("Roms/Game Boy/Ox/O.gb", "rom");
	db_set_str(db_lib(), "pak.GB.Ox/O.gb", "own");       /* something to note */
	shared_rows("Ox2/O.gb");
	CHECK(ask_move("Roms/Game Boy/Ox", "Roms/Game Boy/Ox2") == GR_MOVE_FOLLOWS);
	moved_dir("Roms/Game Boy/Ox", "Roms/Game Boy/Ox.away");
	CHECK(gr_moves_finish(root, NULL, all) == 0 && noted() == 1);
	moved_dir("Roms/Game Boy/Ox.away", "Roms/Game Boy/Ox2");
	CHECK(gr_moves_finish(root, NULL, all) == 1 && noted() == 0);
	CHECK(shared_at("Ox2/O.gb", NULL, true));
	/* ...and once it has them, they are the game's own: the name before is left clean */
	CHECK(rename_game(&GB, "Yak Two.gb", "Yak", &why, &done) && !done.failed);
	CHECK(shared_at("Yak.gb", "Yak Two.gb", true));
	gd_forget("Game Boy", "GB", "Yak Two.gb");
	{
		int left = 0;

		db_each_prefix(db_lib(), "stayed.cheats.GB.Yak", a_noted, &left);
		db_each_prefix(db_lib(), "stayed.fav.GB\tYak", a_noted, &left);
		CHECK(!left);
	}

	/* What a rename left under the old name is another device's to take off,
	 * and what that one chooses there later is its own: a game that takes the
	 * name does not take it away */
	printf("...and what another device chose for the old name since then stays:\n");
	put("Roms/Game Boy/Ibex.gb", "rom");
	put("Roms/Game Boy/Plain.gb", "rom");
	shared_rows("Ibex.gb");
	CHECK(rename_game(&GB, "Ibex.gb", "Ibex Two", &why, &done) && !done.failed);
	CHECK(shared_at("Ibex Two.gb", "Ibex.gb", true) && sync_lists(1797002000));
	for (int on = 0; on < 2; on++) {
		char word[200];

		/* Its favorite by its own file, as Sync brings it; the other two as
		 * syncgroups_merge writes and deletes them */
		snprintf(word, sizeof word, "zyperos-lists\t1\nname\tThe other\nfav\tGB\tIbex.gb\t%d\t%d\n", on, 1797002001 + 2 * on);
		put("lists/BBBBBBB.txt", word);
		CHECK(sync_lists(1797002002 + 2 * on));
		if (on) {
			db_set_str(db_lib(), "cheats.GB.Ibex.gb", "0badf00d");
			db_set_str(db_dev(), "core.GB.Ibex.gb", "gambatte");
		} else {
			db_del(db_lib(), "cheats.GB.Ibex.gb");
			db_del(db_dev(), "core.GB.Ibex.gb");
		}
		fav_load();
		CHECK(on ? fav_is("GB", "Ibex.gb") : none_on("Ibex.gb"));
	}
	CHECK(rename_game(&GB, "Plain.gb", "Ibex", &why, &done) && !done.failed);
	fav_load();
	CHECK(fav_is("GB", "Ibex.gb"));
	CHECK(db_has(db_lib(), "cheats.GB.Ibex.gb"));
	CHECK(db_has(db_dev(), "core.GB.Ibex.gb"));
	g_sync = 0;
}

/* Two folders of a shelf with the same launch path: the shelf shows the first
 * (src/folderpick.h), and what goes by system and launch path is that game's.
 * A rename or a move of the other one takes none of it */
static void twin_rows(void)
{
	static gr_system sys[NSHELVES + 1];
	static char roms2[400];
	gr_asked got;
	char from[1200], to[1200];
	int gb = 0;

	printf("a game in two folders of one shelf:\n");
	for (int i = 0; i < NSHELVES; i++) {
		sys[i] = g_sys[i];
		if (!strcmp(g_cfg[i].folder, "Game Boy")) gb = i;
	}
	sys[NSHELVES] = (gr_system){ &g_cfg[gb], NULL, "GB" };

	put("Roms/Game Boy/Twin.gb", "shown");
	put("Roms/GB/Twin.gb", "behind");
	put("Saves/Twin.srm", "twin");
	rows_for("Twin.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Twin.gb"));
	snprintf(from, sizeof from, "%s/Roms/GB/Twin.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Twin Behind.gb", &got);
	CHECK(got.how == GR_ASK_DONE && got.hidden && there("Roms/GB/Twin Behind.gb"));
	CHECK(rows_at("Twin.gb", "Twin Behind.gb"));
	CHECK(reads("Saves/Twin.srm", "twin") && reads("Saves/Twin Behind.srm", "twin"));

	put("Roms/Game Boy/Twins/T.gb", "shown");
	put("Roms/GB/Twins/T.gb", "behind");
	rows_for("Twins/T.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Twins/T.gb"));
	snprintf(from, sizeof from, "%s/Roms/GB/Twins", root);
	snprintf(to, sizeof to, "%s/Roms/GB/Twins2", root);
	CHECK(gr_move_note(&g_at, sys, NSHELVES + 1, from, to) == GR_MOVE_PLAIN);
	moved_dir("Roms/GB/Twins", "Roms/GB/Twins2");
	CHECK(gr_moves_finish(NULL, CARD, 0) == 0 && noted() == 0);
	CHECK(rows_at("Twins/T.gb", "Twins2/T.gb"));

	/* A move that would bring a game to a path the other folder already has
	 * a game at is refused: one of the two would take the other's rows */
	for (int k = 0; k < 2; k++) {
		const char *stays = k ? "GB" : "Game Boy", *goes = k ? "Game Boy" : "GB";
		char rel[200], rel2[200];
		gr_move_how how;

		snprintf(rel, sizeof rel, "Roms/%s/Aim%d/A.gb", stays, k);
		put(rel, "stays");
		snprintf(rel, sizeof rel, "Roms/%s/Src%d/A.gb", goes, k);
		put(rel, "moves");
		snprintf(rel, sizeof rel, "Aim%d/A.gb", k);
		rows_for(rel);
		snprintf(from, sizeof from, "%s/Roms/%s/Src%d", root, goes, k);
		snprintf(rel2, sizeof rel2, "%s/Roms/%s/Aim%d", root, goes, k);
		how = gr_move_note(&g_at, sys, NSHELVES + 1, from, rel2);
		CHECK(how != GR_MOVE_PLAIN && how != GR_MOVE_FOLLOWS);
		CHECK(noted() == 0 && fav_is("GB", rel));
	}

	/* The second card's two folders, the same way */
	sys[gb].folder2 = "Game Boy";
	sys[NSHELVES].folder2 = "GB";
	sys[NSHELVES].folder = "";
	snprintf(roms2, sizeof roms2, "%s/card2/Roms", root);
	g_at.roms2 = roms2;
	g_at.card2 = CARD;
	/* A name the other card's other folder has is taken too */
	put("Roms/Game Boy/Zed.gb", "system");
	put("card2/Roms/GB/Em.gb", "card");
	snprintf(from, sizeof from, "%s/Roms/Game Boy/Zed.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Em.gb", &got);
	CHECK(got.how == GR_ASK_REFUSED && got.why == GR_TAKEN && there("Roms/Game Boy/Zed.gb"));

	put("card2/Roms/Game Boy/Pair.gb", "shown");
	put("card2/Roms/GB/Pair.gb", "behind");
	rows_for("Pair.gb");
	CHECK(coll_add(coll_find("Kept"), "Game Boy", "Pair.gb"));
	snprintf(from, sizeof from, "%s/card2/Roms/GB/Pair.gb", root);
	gr_ask(&g_at, sys, NSHELVES + 1, from, "Pair Behind.gb", &got);
	CHECK(got.how == GR_ASK_DONE && got.hidden && there("card2/Roms/GB/Pair Behind.gb"));
	CHECK(rows_at("Pair.gb", "Pair Behind.gb"));
	g_at.roms2 = NULL;
	g_at.card2 = NULL;
}

/* ---- with Sync on --------------------------------------------------------- */

#define GBS "Saves/Game Boy/"
#define GBT "shared/.zyperos/Game Boy/"

/* `text` at `rel`, written `ago` seconds ago */
static void put_ago(const char *rel, const char *text, long ago)
{
	char p[1200];
	struct timeval tv[2];

	put(rel, text);
	snprintf(p, sizeof p, "%s/%s", root, rel);
	gettimeofday(&tv[0], NULL);
	tv[0].tv_sec -= ago;
	tv[0].tv_usec = 0;
	tv[1] = tv[0];
	utimes(p, tv);
}

static long age(const char *rel)
{
	char p[1200];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return stat(p, &st) ? -1 : (long)(time(NULL) - st.st_mtime);
}

/* How many files in the folder `dir` have `part` in their name, and whether
 * one of them reads `text` (NULL: any) */
static int with(const char *dir, const char *part, const char *text)
{
	char p[1200], rel[1500];
	struct dirent *e;
	int n = 0;
	DIR *d;

	snprintf(p, sizeof p, "%s/%s", root, dir);
	if (!(d = opendir(p))) return 0;
	while ((e = readdir(d))) {
		snprintf(rel, sizeof rel, "%s/%s", dir, e->d_name);
		if (strstr(e->d_name, part) && (!text || reads(rel, text))) n++;
	}
	closedir(d);
	return n;
}

/* How many older copies in `dir` are `base`~time.srm (n 1) or, with no other
 * version beside them to Syncthing, `base`~time~time.srm (n 2) */
static int older_times(const char *dir, const char *base, int n)
{
	static const char T[] = "~dddddddd-dddddd";
	const size_t b = strlen(base), t = sizeof T - 1;
	struct dirent *e;
	char p[1200];
	int found = 0;
	DIR *d;

	snprintf(p, sizeof p, "%s/%s", root, dir);
	if (!(d = opendir(p))) return 0;
	while ((e = readdir(d))) {
		const char *at = e->d_name + b;
		bool ok = strlen(e->d_name) == b + (size_t)n * t + 4 && !strncmp(e->d_name, base, b) && !strcmp(at + (size_t)n * t, ".srm");

		for (size_t i = 0; ok && i < (size_t)n * t; i++)
			ok = T[i % t] == 'd' ? at[i] >= '0' && at[i] <= '9' : at[i] == T[i % t];
		found += ok;
	}
	closedir(d);
	return found;
}

static void unlink_rel(const char *rel)
{
	char p[1200];

	snprintf(p, sizeof p, "%s/%s", root, rel);
	unlink(p);
}

/* Every file of the games `name` and "<name> Two", and what the library says */
static void sweep(const char *name)
{
	static const char *const IN[] = { "Roms/Game Boy", "Saves/Game Boy", "Saves/Game Boy/.stversions",
	                                  "shared/.zyperos/Game Boy", "shared/.zyperos/.stversions/Game Boy" };
	char p[1200], rel[1500];

	for (size_t i = 0; i < sizeof IN / sizeof IN[0]; i++) {
		struct dirent *e;
		DIR *d;

		snprintf(p, sizeof p, "%s/%s", root, IN[i]);
		if (!(d = opendir(p))) continue;
		while ((e = readdir(d))) {
			if (strncmp(e->d_name, name, strlen(name))) continue;
			snprintf(rel, sizeof rel, "%s/%s", IN[i], e->d_name);
			unlink_rel(rel);
		}
		closedir(d);
	}
}

/* A game `name` with a save, its clock, an Auto with its picture and slot 1,
 * each reading "<name> <what>" */
static void game(const char *name)
{
	static const struct { const char *in, *end, *what; } F[] = {
		{ GBS, ".srm", "save" }, { GBS, ".rtc", "clock" }, { GBT, ".gb.auto.state", "auto" },
		{ GBT, ".gb.auto.png", "picture" }, { GBT, ".gb.1.state", "slot" },
		{ GBT, ".gb.auto.rew", "rewind" }, { GBT, ".gb.1.rew", "slot rewind" },
	};
	char rel[400], text[200];

	snprintf(rel, sizeof rel, "Roms/Game Boy/%s.gb", name);
	put(rel, "rom");
	for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
		snprintf(rel, sizeof rel, "%s%s%s", F[i].in, name, F[i].end);
		snprintf(text, sizeof text, "%s %s", name, F[i].what);
		put_ago(rel, text, 7200);
	}
}

/* Whether the name `at` has all seven, as `of` had them */
static bool whole(const char *at, const char *of)
{
	char rel[7][400], text[7][200];
	static const char *const WHAT[] = { "save", "clock", "auto", "picture", "slot", "rewind", "slot rewind" };
	bool ok = true;

	snprintf(rel[0], sizeof rel[0], GBS "%s.srm", at);
	snprintf(rel[1], sizeof rel[1], GBS "%s.rtc", at);
	snprintf(rel[2], sizeof rel[2], GBT "%s.gb.auto.state", at);
	snprintf(rel[3], sizeof rel[3], GBT "%s.gb.auto.png", at);
	snprintf(rel[4], sizeof rel[4], GBT "%s.gb.1.state", at);
	snprintf(rel[5], sizeof rel[5], GBT "%s.gb.auto.rew", at);
	snprintf(rel[6], sizeof rel[6], GBT "%s.gb.1.rew", at);
	for (int i = 0; i < 7; i++) {
		snprintf(text[i], sizeof text[i], "%s %s", of, WHAT[i]);
		if (reads(rel[i], text[i])) continue;
		printf("  (%s is not \"%s\")\n", rel[i], text[i]);
		ok = false;
	}
	return ok;
}

/* The rename in a process of its own, to be cut off (SQLite is not for a forked
 * one): this program again, on the same card. Its status, as waitpid has it.
 * "cut" and "fail": at the `n`th fsync. "size" and "full": no file goes past
 * byte `n`, and the process dies there, or the write fails */
static const char *g_self;
static int apart(const char *how, int n, const char *file, const char *to)
{
	char num[16];
	pid_t pid;
	int st = 0;

	snprintf(num, sizeof num, "%d", n);
	fflush(stdout);
	if (!(pid = fork())) {
		execl(g_self, g_self, root, how, num, file, to, (char *)NULL);
		_exit(9);
	}
	return pid > 0 && waitpid(pid, &st, 0) == pid ? st : -1;
}

static const char *cut_list(void)
{
	static char p[1200];

	snprintf(p, sizeof p, "%s/userdata/recase", root);
	return p;
}

/* The other end of it: 0 refused or failed, 1 renamed, 3 never came to `n` */
static int apart_run(char **v)
{
	const int n = atoi(v[3]);
	gr_done done = { 0 };
	gr_why why;
	bool r;

	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
	if (!strcmp(v[2], "size") || !strcmp(v[2], "full")) {
		struct rlimit rl = { (rlim_t)n, (rlim_t)n };

		signal(SIGXFSZ, !strcmp(v[2], "size") ? SIG_DFL : SIG_IGN);
		setrlimit(RLIMIT_FSIZE, &rl);
		return rename_game(&GB, v[4], v[5], &why, &done) ? 1 : 0;
	}
	g_synced = 0;
	if (!strcmp(v[2], "cut")) g_cut = n;
	else g_fail = n;
	/* As the launcher has it: each rename in the start's list first */
	card2io_recase_list(cut_list());
	g_synced = 0;
	r = rename_game(&GB, v[4], v[5], &why, &done);
	return g_synced < n ? 3 : r ? 1 : 0;
}

/* ---- every case of one file, and of two -----------------------------------
 *
 * A file of the game "F", which is renamed to "T": what the old name has, what
 * the new one has, and what a rename before this one wrote down of each. */
enum { O_NONE, O_SAVE, O_EMPTY, O_CUT, OS };              /* O_CUT: its .tmp alone */
enum { N_NONE, N_SAME, N_OTHER, N_CUT, NS_ };             /* N_CUT: the same */
/* The new name's: this game left it; it did, with the bytes this one still has,
 * and that one was played since; with bytes neither has; another game left it */
enum { L_NO, L_THIS, L_BEHIND, L_PLAYED, L_ANOTHER, LS };
enum { B_NO, B_LEFT, BS };   /* the old name's, left by this game too: that alone tells nothing of the new one's */
typedef struct { int o, n, l, b; } cell;
enum { IS_TAKEN, IS_COPY, IS_OVER, IS_THERE, IS_NOTHING };

static bool g_page;          /* renamed by its path (src/gamern_ask.h) */

/* `name`.gb to `to`, by Rename Game or, with `page`, by its path */
static bool either(bool page, const char *from, const char *to)
{
	char rom[64], rel[120], name[64];
	gr_why why;
	gr_done done;
	gr_asked got;

	snprintf(rom, sizeof rom, "%s.gb", from);
	if (!page) return rename_game(&GB, rom, to, &why, &done) && !done.failed;
	snprintf(rel, sizeof rel, "Roms/Game Boy/%s", rom);
	snprintf(name, sizeof name, "%s.gb", to);
	g_at.keep_saves = g_sync;
	got = ask_rename(rel, name);
	g_at.keep_saves = 0;
	return got.how == GR_ASK_DONE && !got.partly;
}

/* A game on the second card with Sync on: its saves on that card too, as one
 * card with everything on it has them, or on the system's */
static void on_card2(void)
{
	char was[sizeof root], mount[sizeof root + 8], p[1200], q[1200];

	printf("a game on the second card, with Sync on:\n");
	snprintf(was, sizeof was, "%s", root);
	snprintf(mount, sizeof mount, "%s/card2", root);
	card2io_mount(mount);
	snprintf(root, sizeof root, "%s/card2", was);
	snprintf(roms, sizeof roms, "%s/Roms", root);
	for (int all = 1; all >= 0; all--) {
		snprintf(saves, sizeof saves, "%s/Saves", all ? root : was);
		snprintf(states, sizeof states, "%s/shared/.zyperos", all ? root : was);
		for (int page = 0; page < 2; page++) {
			char a[32], b[32], rel[80], old[48];

			snprintf(a, sizeof a, "Card %d%d", all, page);
			snprintf(b, sizeof b, "Card %d%d Two", all, page);
			snprintf(rel, sizeof rel, "Roms/Game Boy/%s.gb", b);
			snprintf(old, sizeof old, "%s~", a);
			if (!all) snprintf(root, sizeof root, "%s", was);
			game(a);
			snprintf(root, sizeof root, "%s/card2", was);
			if (!all) {
				snprintf(p, sizeof p, "Roms/Game Boy/%s.gb", a);
				put(p, "rom");
			}
			CHECK(either(page, a, b) && there(rel));
			if (!all) snprintf(root, sizeof root, "%s", was);
			CHECK(whole(b, a) && whole(a, a));
			/* played, and straight back */
			snprintf(p, sizeof p, GBS "%s.srm", b);
			put_ago(p, "played on card two", 9);
			snprintf(root, sizeof root, "%s/card2", was);
			CHECK(either(page, b, a) && !there(rel));
			if (!all) snprintf(root, sizeof root, "%s", was);
			snprintf(p, sizeof p, GBS "%s.srm", a);
			CHECK(reads(p, "played on card two"));
			snprintf(q, sizeof q, "%s save", a);
			CHECK(with(GBS ".stversions", old, q) == 1);
			snprintf(root, sizeof root, "%s/card2", was);
		}
	}
	/* A link under the new name leads elsewhere: nothing goes through it */
	snprintf(saves, sizeof saves, "%s/Saves", root);
	snprintf(states, sizeof states, "%s/shared/.zyperos", root);
	game("Card Link");
	put("elsewhere", "not a save");
	snprintf(p, sizeof p, "%s/elsewhere", root);
	snprintf(q, sizeof q, "%s/" GBS "Card Link Two.srm", root);
	CHECK(!symlink(p, q));
	CHECK(!either(false, "Card Link", "Card Link Two"));
	CHECK(reads("elsewhere", "not a save") && whole("Card Link", "Card Link") && there("Roms/Game Boy/Card Link.gb"));
	card2io_mount(NULL);
	snprintf(root, sizeof root, "%s", was);
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(saves, sizeof saves, "%s/Saves", root);
	snprintf(states, sizeof states, "%s/shared/.zyperos", root);
}

/* What a cell must come to */
static int cell_is(const cell *c)
{
	if (c->n == N_NONE) return c->o == O_SAVE ? IS_COPY : IS_NOTHING;
	if (c->n == N_CUT) return c->o == O_SAVE ? IS_COPY : IS_TAKEN;
	if (c->o == O_EMPTY || c->o == O_CUT) return IS_TAKEN;
	if (c->o == O_NONE) return c->l == L_THIS ? IS_THERE : IS_TAKEN;
	if (c->n == N_SAME) return IS_THERE;
	return c->l == L_THIS ? IS_OVER : c->l == L_BEHIND ? IS_THERE : IS_TAKEN;
}

static bool cell_real(const cell *c)
{
	if ((c->n == N_NONE || c->n == N_CUT) && c->l) return false;
	if (c->n == N_SAME && c->o != O_SAVE) return false;
	if (c->l == L_BEHIND && (c->o != O_SAVE || c->n != N_OTHER)) return false;
	return !(c->b && c->o != O_SAVE);
}

static const struct { const char *in, *end; } KIND[] = {
	{ GBS, ".srm" }, { GBT, ".gb.auto.state" }, { GBT, ".gb.3.state" },
};

static char *file_of(char out[400], const char *name, int kind, const char *more)
{
	snprintf(out, 400, "%s%s%s%s", KIND[kind].in, name, KIND[kind].end, more);
	return out;
}

/* A rename of `from` to `to` with the files `text` says, for what it writes
 * down; then none of the files is left */
static void left_by(const char *from, const char *to, int nk, const int *kinds, const char *const *text)
{
	char rel[400], rom[300];
	gr_done done;
	gr_why why;
	bool any = false;

	snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", from);
	put(rom, "rom");
	for (int i = 0; i < nk; i++) if (text[i]) { put_ago(file_of(rel, from, kinds[i], ""), text[i], 9000); any = true; }
	if (any) {
		snprintf(rom, sizeof rom, "%s.gb", from);
		CHECK(rename_game(&GB, rom, to, &why, &done) && !done.failed);
		for (int i = 0; i < nk; i++) {
			unlink_rel(file_of(rel, from, kinds[i], ""));
			unlink_rel(file_of(rel, to, kinds[i], ""));
		}
		snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", to);
		unlink_rel(rom);
	} else unlink_rel(rom);
}

/* The cells `c` of `nk` files, one game: false when one is wrong, and said */
static bool cells(int nk, const int *kinds, const cell *c)
{
	static int serial;
	char f[32], t[32], g[32], rel[400], rom[64], old[3][32], new[3][32];
	const char *text[3];
	gr_done done = { 0 };
	gr_why why = GR_OK;
	bool ok = true, went, whole_ = true;

	snprintf(f, sizeof f, "Cell %05d", ++serial);
	snprintf(t, sizeof t, "Cell %05d T", serial);
	snprintf(g, sizeof g, "Cell %05d G", serial);
	for (int i = 0; i < nk; i++) {
		snprintf(old[i], sizeof old[i], "%s", c[i].o == O_SAVE ? "the old one" : "");
		snprintf(new[i], sizeof new[i], "%s", c[i].n == N_SAME ? "the old one" : c[i].n == N_OTHER ? "the new one" : "");
	}
	/* What each earlier rename wrote down, by the renames themselves */
	for (int i = 0; i < nk; i++) text[i] = c[i].l == L_ANOTHER ? new[i] : NULL;
	left_by(t, g, nk, kinds, text);
	for (int i = 0; i < nk; i++) text[i] = c[i].b == B_LEFT ? old[i] : NULL;
	left_by(f, t, nk, kinds, text);
	for (int i = 0; i < nk; i++) text[i] = c[i].l == L_THIS ? new[i] : c[i].l == L_BEHIND ? old[i] : c[i].l == L_PLAYED ? "before" : NULL;
	left_by(t, f, nk, kinds, text);

	snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", f);
	put(rom, "rom");
	for (int i = 0; i < nk; i++) {
		if (c[i].o == O_SAVE || c[i].o == O_EMPTY) put_ago(file_of(rel, f, kinds[i], ""), old[i], 7200);
		if (c[i].o == O_CUT) put_ago(file_of(rel, f, kinds[i], ".tmp"), "cut off", 7100);
		if (c[i].n == N_CUT) put_ago(file_of(rel, t, kinds[i], ".tmp"), "cut off there", 3500);
		else if (c[i].n) put_ago(file_of(rel, t, kinds[i], ""), new[i], 3600);
	}
	snprintf(rom, sizeof rom, "%s.gb", f);
	if (g_page) {
		char rel2[80], new_[64];
		gr_asked got;

		snprintf(rel2, sizeof rel2, "Roms/Game Boy/%s", rom);
		snprintf(new_, sizeof new_, "%s.gb", t);
		g_at.keep_saves = g_sync;
		got = ask_rename(rel2, new_);
		g_at.keep_saves = 0;
		went = got.how == GR_ASK_DONE;
		if (!went) why = got.how == GR_ASK_REFUSED ? got.why : GR_OK;
		done.failed = got.partly;
	} else went = rename_game(&GB, rom, t, &why, &done);
	if (went ? done.failed : why != GR_TAKEN) ok = false;
	for (int i = 0; i < nk; i++) {
		const int is = cell_is(&c[i]);
		char base[64];
		const bool aside = (snprintf(base, sizeof base, "%s%s~", t, kinds[i] ? kinds[i] == 1 ? ".gb.auto" : ".gb.3" : ""),
		                    with(kinds[i] ? GBT "../.stversions/Game Boy" : GBS ".stversions", base, "the new one") == 1);

		/* The old name has what it had, always */
		if (c[i].o == O_SAVE) ok &= reads(file_of(rel, f, kinds[i], ""), old[i]);
		/* and nothing the new name had is gone */
		if (c[i].n == N_CUT) ok &= reads(file_of(rel, t, kinds[i], ".tmp"), "cut off there");
		if (c[i].n == N_OTHER) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]) || aside;
		if (!went) {
			if (c[i].n && c[i].n != N_CUT) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]);
			else ok &= !there(file_of(rel, t, kinds[i], ""));
			continue;
		}
		/* What the game plays on is its own */
		if (c[i].n && c[i].n != N_CUT && !reads(file_of(rel, t, kinds[i], ""), old[i])) {
			const bool own = c[i].l == L_THIS || c[i].l == L_BEHIND;

			ok &= own || (nk > 1 && c[0].n == N_SAME && c[i].o == O_NONE);
		}
		if (nk == 1) {
			whole_ &= is != IS_TAKEN;
			if (is == IS_COPY || is == IS_OVER) ok &= reads(file_of(rel, t, kinds[i], ""), old[i]);
			if (is == IS_THERE) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]);
			if (is == IS_NOTHING) ok &= !there(file_of(rel, t, kinds[i], ""));
			ok &= aside == (is == IS_OVER);
		}
	}
	for (int i = 0; went && i < nk; i++) ok &= c[i].n != N_CUT || c[i].o == O_SAVE;
	if (nk == 1) ok &= went == (cell_is(&c[0]) != IS_TAKEN) && whole_;
	/* The save and its Auto are of one time: not the one new and the other old */
	if (went && nk == 2 && kinds[1] == 1 && c[0].o == O_SAVE && c[1].o == O_SAVE && c[0].n == N_OTHER && c[1].n == N_OTHER) {
		char r2[400];

		ok &= reads(file_of(rel, t, 0, ""), "the old one") == reads(file_of(r2, t, 1, ""), "the old one");
	}
	if (!ok) {
		printf("  (%s:", went ? "renamed" : "refused");
		for (int i = 0; i < nk; i++) printf(" %s old %d new %d left %d/%d", KIND[kinds[i]].end, c[i].o, c[i].n, c[i].l, c[i].b);
		printf(")\n");
	}
	sweep(f);
	return ok;
}

static bool next_cell(cell *c)
{
	do {
		if (++c->b < BS) continue;
		c->b = 0;
		if (++c->l < LS) continue;
		c->l = 0;
		if (++c->n < NS_) continue;
		c->n = 0;
		if (++c->o < OS) continue;
		c->o = 0;
		return false;
	} while (!cell_real(c));
	return true;
}

static void every_case(void)
{
	int n = 0, bad = 0, pairs = 0;

	for (int k = 0; k < 3; k++) {
		cell c = { 0 };

		do {
			if (k && (c.o == O_CUT || c.n == N_CUT)) continue;             /* a save's alone (Diatom writes a state otherwise) */
			n++;
			bad += !cells(1, &k, &c);
		} while (next_cell(&c));
	}
	/* a save, with its Auto and with a slot */
	for (int k = 1; k < 3; k++) {
		const int kinds[2] = { 0, k };
		cell c[2] = { { 0 } };

		do {
			c[1] = (cell){ 0 };
			do {
				if (c[1].o == O_CUT || c[1].n == N_CUT) continue;
				/* The page's lists every game each time, and has the same plan */
				if (pairs++ % (g_page ? 10 : 1)) continue;
				n++;
				bad += !cells(2, kinds, c);
			} while (next_cell(&c[1]));
		} while (next_cell(&c[0]));
	}
	printf("  %d cases\n", n);
	CHECK(!bad);
}

static void with_sync_on(void)
{
	gr_why why;
	gr_done done;

	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;

	printf("with Sync on, the old name keeps its saves and states:\n");
	game("Moss");
	put(GBS "Moss.srm.unread", "old");
	put(GBS "Moss.srm.bak", "backup");
	put(GBT "Moss.gb.undo.state", "undo");
	put(GBT "Moss.gb.card.png", "played");
	put("Cheats/Game Boy/Moss.cht", "cht");
	put("Cheats/Game Boy/.libretro/Moss/a.cht", "cht");
	put("Roms/Game Boy/.media/Moss.png", "png");
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && why == GR_OK && !done.failed);
	CHECK(whole("Moss", "Moss") && whole("Moss Two", "Moss"));
	/* as old as they were: an Auto goes on only from the save of its time */
	CHECK(age(GBS "Moss Two.srm") > 7000 && age(GBT "Moss Two.gb.auto.state") > 7000 && age(GBS "Moss.srm") > 7000);
	CHECK(there(GBS "Moss.srm.unread") && there(GBS "Moss Two.srm.unread"));
	CHECK(there(GBS "Moss.srm.bak") && there(GBS "Moss Two.srm.bak"));
	CHECK(there("Cheats/Game Boy/Moss.cht") && there("Cheats/Game Boy/Moss Two.cht"));
	CHECK(there("Cheats/Game Boy/.libretro/Moss/a.cht"));
	/* what is this card's alone moves as it does with Sync off */
	CHECK(!there(GBT "Moss.gb.undo.state") && there(GBT "Moss Two.gb.undo.state"));
	/* the picture its card shows is under both, as its states are */
	CHECK(reads(GBT "Moss.gb.card.png", "played") && reads(GBT "Moss Two.gb.card.png", "played"));
	CHECK(!there("Roms/Game Boy/Moss.gb") && there("Roms/Game Boy/.media/Moss Two.png") &&
	      !there("Roms/Game Boy/.media/Moss.png"));
	CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));

	printf("back again, and to a name left before:\n");
	/* not played since: the same bytes are there */
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed && whole("Moss", "Moss"));
	CHECK(!there(GBS ".stversions"));
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && !done.failed);
	/* played under the new name: that one wins, the one before goes to the
	 * older copies, its slot 1 stays the same */
	put_ago(GBS "Moss Two.srm", "played as Two", 50);
	put_ago(GBT "Moss Two.gb.auto.state", "auto as Two", 49);
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss.srm", "played as Two") && reads(GBT "Moss.gb.auto.state", "auto as Two") &&
	      reads(GBT "Moss.gb.1.state", "Moss slot"));
	CHECK(with(GBS ".stversions", "Moss~", "Moss save") == 1);
	CHECK(with("shared/.zyperos/.stversions/Game Boy", "Moss.gb.auto~", "Moss auto") == 1);
	CHECK(reads(GBS "Moss Two.srm", "played as Two"));                    /* left there */
	/* and the same to the name left behind just now */
	put_ago(GBS "Moss.srm", "played as Moss", 20);
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss Two.srm", "played as Moss") && reads(GBS "Moss.srm", "played as Moss"));
	CHECK(with(GBS ".stversions", "Moss Two~", "played as Two") == 1);
	/* the other device played on under the old name, this one did not: that
	 * save is the later, and it stays */
	put_ago(GBS "Moss.srm", "played there", 5);
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss.srm", "played there") && reads(GBS "Moss Two.srm", "played as Moss"));
	CHECK(!with(GBS, "sync-conflict", NULL));

	printf("another save under the new name: taken, and nothing is touched:\n");
	/* both played, here and there */
	game("Fern");
	CHECK(rename_game(&GB, "Fern.gb", "Fern Two", &why, &done) && !done.failed);
	put_ago(GBS "Fern Two.srm", "played here", 40);
	put_ago(GBS "Fern.srm", "played there", 30);
	CHECK(!rename_game(&GB, "Fern Two.gb", "Fern", &why, &done) && why == GR_TAKEN);
	CHECK(reads(GBS "Fern.srm", "played there") && reads(GBS "Fern Two.srm", "played here") &&
	      there("Roms/Game Boy/Fern Two.gb"));
	/* a clock that is wrong: played under both names, in the same second and
	 * with the same size as before */
	game("Rush");
	CHECK(rename_game(&GB, "Rush.gb", "Rush Two", &why, &done) && !done.failed);
	put_ago(GBS "Rush.srm", "Rush sav2", 7200);
	put_ago(GBS "Rush Two.srm", "Rush sav3", 7200);
	CHECK(!rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && why == GR_TAKEN);
	/* played here alone, and Syncthing could not tell the two apart */
	put_ago(GBS "Rush.srm", "Rush save", 7200);
	CHECK(!rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && why == GR_TAKEN);
	put_ago(GBS "Rush Two.srm", "Rush sav3", 100);
	CHECK(rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && reads(GBS "Rush.srm", "Rush sav3"));
	/* another game's, and with the same save another one's slot: straight back
	 * the first has all its own */
	game("Reed");
	put_ago(GBS "Reed Two.srm", "another game's", 600);
	CHECK(!rename_game(&GB, "Reed.gb", "Reed Two", &why, &done) && why == GR_TAKEN && whole("Reed", "Reed"));
	unlink_rel(GBS "Reed Two.srm");
	put_ago(GBT "Reed Two.gb.1.state", "another game's", 600);
	CHECK(!rename_game(&GB, "Reed.gb", "Reed Two", &why, &done) && why == GR_TAKEN && whole("Reed", "Reed"));
	CHECK(!there(GBS "Reed Two.srm") && reads(GBT "Reed Two.gb.1.state", "another game's"));
	/* a name left by another game: its mark is not for this one */
	game("Lily");
	game("Rose");
	CHECK(rename_game(&GB, "Lily.gb", "Lily Two", &why, &done) && !done.failed);
	CHECK(!rename_game(&GB, "Rose.gb", "Lily", &why, &done) && why == GR_TAKEN);
	CHECK(whole("Lily", "Lily") && whole("Rose", "Rose"));
	/* From before Sync: only a save at the top of Saves/, and the new name has
	 * one in the console's folder, which would be read first */
	put("Roms/Game Boy/Birch Two.gb", "rom");
	put_ago("Saves/Birch Two.srm", "top save", 90000);
	put_ago(GBS "Birch.srm", "Birch save", 7200);
	CHECK(!rename_game(&GB, "Birch Two.gb", "Birch", &why, &done) && why == GR_TAKEN);
	CHECK(reads("Saves/Birch Two.srm", "top save") && reads(GBS "Birch.srm", "Birch save"));
	/* the clock alone: the save there is the same one */
	game("Dew");
	CHECK(rename_game(&GB, "Dew.gb", "Dew Two", &why, &done) && !done.failed);
	put_ago(GBS "Dew.rtc", "clock there", 60);
	put_ago(GBS "Dew Two.rtc", "clock here", 50);
	CHECK(rename_game(&GB, "Dew Two.gb", "Dew", &why, &done) && !done.failed && reads(GBS "Dew.srm", "Dew save"));

	printf("a game with none, and a name whose saves stayed:\n");
	{
		static const char *const KEPT[] = { GBS "Fir.srm", GBT "Fir.gb.auto.state", GBT "Fir.gb.3.state" };

		for (int k = 0; k < 6; k++) {
			/* nothing of its own, and an Auto alone */
			put("Roms/Game Boy/Fir Two.gb", "rom");
			if (k >= 3) put_ago(GBT "Fir Two.gb.auto.state", "Two's auto", 60);
			put_ago(KEPT[k % 3], "a deleted game's", 7200);
			CHECK(!rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && why == GR_TAKEN);
			CHECK(there("Roms/Game Boy/Fir Two.gb") && reads(KEPT[k % 3], "a deleted game's"));
			sweep("Fir");
		}
		/* with a save, and a slot there that is not this game's */
		game("Fir Two");
		put_ago(KEPT[2], "a deleted game's", 7200);
		CHECK(!rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && why == GR_TAKEN && whole("Fir Two", "Fir Two"));
		/* the same save under both: the same game, renamed and played on
		 * another device, and its slot comes along */
		put_ago(GBS "Fir.srm", "Fir Two save", 7200);
		CHECK(rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && !done.failed && reads(KEPT[2], "a deleted game's"));
		sweep("Fir");
	}

	printf("a file Sync holds, or waits for:\n");
	for (int k = 0; k < 8; k++) {
		const char *const in = k & 4 ? "shared/.zyperos" : "Saves/Game Boy";
		const char *const rel = k & 4 ? k & 1 ? "Game Boy/Hop Two.gb.1.state" : "Game Boy/Hop.gb.1.state" : k & 1 ? "Hop Two.srm" : "Hop.srm";
		char dir[1200];

		game("Hop");
		snprintf(dir, sizeof dir, "%s/%s", root, in);
		CHECK(synchold_save(dir, synchold_add(strdup(""), rel, k & 2)));
		CHECK(!rename_game(&GB, "Hop.gb", "Hop Two", &why, &done) && why == (k & 1 ? GR_TAKEN : GR_WAITS) && whole("Hop", "Hop"));
		CHECK(!there(GBS "Hop Two.srm"));
		/* With Sync off nothing waits */
		if (!(k & 1)) {
			g_sync = 0;
			CHECK(rename_game(&GB, "Hop.gb", "Hop Two", &why, &done) && !done.failed && whole("Hop Two", "Hop"));
			g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
			sweep("Hop");
			game("Hop");
		}
		snprintf(dir, sizeof dir, "%s/.stignore", in);
		unlink_rel(dir);
		CHECK(rename_game(&GB, "Hop.gb", "Hop Two", &why, &done) && !done.failed);
		sweep("Hop");
	}

	printf("no save, or half of one, pushes a good one away:\n");
	/* the power cut off its save: Diatom has it beside it, or not at all */
	for (int k = 0; k < 4; k++) {
		game("Elm");
		CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed);
		put_ago(GBT "Elm Two.gb.auto.state", "auto as Two", 40);
		if (k < 2) put_ago(GBS "Elm Two.srm", "", 41);
		else unlink_rel(GBS "Elm Two.srm");
		if (k % 2) put_ago(GBS "Elm Two.srm.tmp", "played as Two", 41);
		CHECK(!rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && why == GR_TAKEN);
		CHECK(whole("Elm", "Elm") && reads(GBT "Elm Two.gb.auto.state", "auto as Two") &&
		      !with(GBS ".stversions", "Elm~", NULL));
		sweep("Elm");
	}
	/* and nothing else of it: no save, no Auto, no slot */
	for (int k = 0; k < 4; k++) {
		game("Elm");
		CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed);
		if (k < 2) put_ago(GBS "Elm Two.srm", "", 41);
		else unlink_rel(GBS "Elm Two.srm");
		if (k % 2) put_ago(GBS "Elm Two.srm.tmp", "played as Two", 41);
		unlink_rel(GBT "Elm Two.gb.auto.state");
		unlink_rel(GBT "Elm Two.gb.1.state");
		if (k == 2) {
			/* no trace of a newer one: the game has what it left */
			CHECK(rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && !done.failed);
		} else CHECK(!rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && why == GR_TAKEN);
		CHECK(whole("Elm", "Elm") && (k % 2 == 0 || reads(GBS "Elm Two.srm.tmp", "played as Two")));
		sweep("Elm");
	}
	/* an empty one there is none: the good one goes there */
	game("Elm");
	put_ago(GBS "Elm Two.srm", "", 10);
	CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed && whole("Elm Two", "Elm"));
	sweep("Elm");
	/* a game on this card has it: the name is taken, as with Sync off */
	game("Sedge");
	put("Roms/Game Boy/Sedge Two/Sedge Three.gb", "rom");
	put(GBS "Sedge Three.srm", "its own");
	CHECK(!rename_game(&GB, "Sedge.gb", "Sedge Three", &why, &done) && why == GR_TAKEN);

	printf("the same rename on another device, and a part of the files there:\n");
	/* its copies came by Sync: nothing to do but the game */
	game("Iris");
	put_ago(GBS "Iris Two.srm", "Iris save", 7200);
	put_ago(GBS "Iris Two.rtc", "Iris clock", 7200);
	put_ago(GBT "Iris Two.gb.auto.state", "Iris auto", 7200);
	put_ago(GBT "Iris Two.gb.auto.png", "Iris picture", 7200);
	put_ago(GBT "Iris Two.gb.1.state", "Iris slot", 7200);
	put_ago(GBT "Iris Two.gb.auto.rew", "Iris rewind", 7200);
	put_ago(GBT "Iris Two.gb.1.rew", "Iris slot rewind", 7200);
	CHECK(rename_game(&GB, "Iris.gb", "Iris Two", &why, &done) && !done.failed && !done.copied);
	CHECK(whole("Iris", "Iris") && whole("Iris Two", "Iris") && !with(GBS, "Iris Two.sync", NULL));
	/* the states under one name, the save under the other, as an older version
	 * left them: no telling whose that save is, and both stay */
	game("Yew");
	{
		char a[1200], b[1200];

		static const char *const T[] = { "auto.state", "auto.png", "1.state", "auto.rew", "1.rew" };
		for (int i = 0; i < 5; i++) {
			snprintf(a, sizeof a, "%s/" GBT "Yew.gb.%s", root, T[i]);
			snprintf(b, sizeof b, "%s/" GBT "Yew Two.gb.%s", root, T[i]);
			rename(a, b);
		}
		snprintf(a, sizeof a, "%s/Roms/Game Boy/Yew.gb", root);
		snprintf(b, sizeof b, "%s/Roms/Game Boy/Yew Two.gb", root);
		rename(a, b);
	}
	CHECK(!rename_game(&GB, "Yew Two.gb", "Yew", &why, &done) && why == GR_TAKEN);
	CHECK(reads(GBS "Yew.srm", "Yew save") && reads(GBT "Yew Two.gb.auto.state", "Yew auto") &&
	      reads(GBT "Yew Two.gb.1.state", "Yew slot") && !there(GBS "Yew Two.srm"));
	sweep("Yew");

	printf("every case of a file under the old name and the new:\n");
	every_case();
	printf("the same by the File Transfer page's rename:\n");
	g_page = true;
	every_case();
	g_page = false;

	printf("a power cut in the middle, no room, and a game that will not move:\n");
	game("Oak");
	{
		static char big[200001];
		int st;

		memset(big, 'o', sizeof big - 1);
		put(GBT "Oak.gb.1.state", big);
		for (int cut = 1; cut >= 0; cut--) {
			/* No byte past 131072, the end of the copy's second piece: the
			 * process dies there as in a cut, or the write fails as on a full
			 * card. The save and the Auto are copied by then, slot 1 is half */
			st = apart(cut ? "size" : "full", 131072, "Oak.gb", "Oak Two");
			CHECK(cut ? WIFSIGNALED(st) : WIFEXITED(st) && !WEXITSTATUS(st));
			CHECK(there("Roms/Game Boy/Oak.gb") && !there("Roms/Game Boy/Oak Two.gb"));
			CHECK(reads(GBS "Oak.srm", "Oak save") && reads(GBT "Oak.gb.auto.state", "Oak auto") &&
			      there(GBT "Oak.gb.1.state"));
			CHECK(!there(GBS "Oak Two.srm") && !there(GBS "Oak Two.rtc") && !there(GBT "Oak Two.gb.auto.state") &&
			      !there(GBT "Oak Two.gb.1.state"));
			/* what the cut left has a name Sync ignores; no room leaves nothing */
			CHECK(!!with(GBT, "Oak Two", NULL) == !!cut && with(GBT, "Oak Two", NULL) == with(GBT, ".zyperos-new", NULL));
		}
	}
	sweep("Oak");
	game("Oak");
	if (geteuid()) {
		char dir[1200];

		/* the game will not move: also where the copies went over a save the
		 * first rename left, which is there again */
		snprintf(dir, sizeof dir, "%s/Game Boy", roms);
		chmod(dir, 0555);
		CHECK(!rename_game(&GB, "Oak.gb", "Oak Two", &why, &done));
		chmod(dir, 0755);
		CHECK(!with(GBS, "Oak Two", NULL) && !with(GBT, "Oak Two", NULL) && whole("Oak", "Oak"));
		CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
		put_ago(GBS "Oak Two.srm", "played as Two", 50);
		put_ago(GBT "Oak Two.gb.auto.state", "auto as Two", 49);
		chmod(dir, 0555);
		CHECK(!rename_game(&GB, "Oak Two.gb", "Oak", &why, &done));
		chmod(dir, 0755);
		CHECK(whole("Oak", "Oak") && age(GBS "Oak.srm") > 7000 && reads(GBS "Oak Two.srm", "played as Two"));
		CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));
		/* and once it does, the way back is as if nothing had been */
		CHECK(rename_game(&GB, "Oak Two.gb", "Oak", &why, &done) && reads(GBS "Oak.srm", "played as Two"));
		sweep("Oak");
	} else {
		printf("  skipped: a game that will not move, a file's mode does not stop root\n");
	}
	/* A rename back, cut off at each of its writes, and the card failing at
	 * each: under both names there is a whole save at any moment */
	for (int fail = 0; fail < 2; fail++) {
		bool ended = false;
		int n;

		for (n = 1; n < 200 && !ended; n++) {
			bool moved, all;
			int st;

			sweep("Oak");
			game("Oak");
			CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
			put_ago(GBS "Oak Two.srm", "played as Two", 50);
			put_ago(GBT "Oak Two.gb.auto.state", "auto as Two", 49);
			st = apart(fail ? "fail" : "cut", n, "Oak Two.gb", "Oak");
			ended = WIFEXITED(st) && WEXITSTATUS(st) == 3;
			/* The next start, before any game (src/main.c) */
			card2io_recase_list(cut_list());
			card2io_recase_run();
			card2io_recase_list(NULL);
			moved = there("Roms/Game Boy/Oak.gb");
			all = reads(GBS "Oak Two.srm", "played as Two") && reads(GBT "Oak Two.gb.auto.state", "auto as Two") &&
			      (reads(GBS "Oak.srm", "played as Two") || (!moved && reads(GBS "Oak.srm", "Oak save"))) &&
			      (reads(GBT "Oak.gb.auto.state", "auto as Two") || (!moved && reads(GBT "Oak.gb.auto.state", "Oak auto"))) &&
			      reads(GBS "Oak.rtc", "Oak clock") && reads(GBT "Oak.gb.1.state", "Oak slot");
			/* the one that lost its place is in the older copies */
			all = all && (!reads(GBS "Oak.srm", "played as Two") || with(GBS ".stversions", "Oak~", "Oak save") >= 1);
			/* a card that failed, and the game where it was: nothing is changed */
			if (fail && !moved) all = all && whole("Oak", "Oak") && !with(GBS, "zyperos-new", NULL);
			if (!all) printf("  (%s at write %d%s)\n", fail ? "a card that failed" : "a power cut", n, moved ? ", the game moved" : "");
			CHECK(all);
			if (moved) continue;
			/* and the next try ends it */
			CHECK(rename_game(&GB, "Oak Two.gb", "Oak", &why, &done) && !done.failed &&
			      reads(GBS "Oak.srm", "played as Two") && reads(GBT "Oak.gb.auto.state", "auto as Two"));
			CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));
		}
		CHECK(ended && n > 10);
		printf("  %s at each of %d writes\n", fail ? "a card that fails" : "a power cut", n - 2);
	}
	sweep("Oak");
	game("Oak");
	/* Cut off between two copies' names: the next one ends it, and asks nothing */
	put_ago(GBS "Oak Two.srm", "Oak save", 7200);
	put(GBT "Oak Two.gb.auto.state.zyperos-new", "Oak a");
	CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
	CHECK(reads(GBS "Oak Two.srm", "Oak save") && reads(GBT "Oak Two.gb.auto.state", "Oak auto") &&
	      there(GBT "Oak Two.gb.1.state") && !with(GBS, "Oak Two.sync", NULL) && !with(GBT, "zyperos-new", NULL));

	printf("a PSP game's saves of many files, and a folder that is the game:\n");
	put("Roms/PSP/Rush.iso", "iso");
	put("Saves/PSP/SAVEDATA/ULUS10041DATA00/PARAM.SFO", "sfo");
	put("Saves/PSP/SAVEDATA/ULUS10041DATA00/DATA.BIN", "data");
	put("shared/.zyperos/PSP/Rush.iso.auto.state", "psp auto");
	CHECK(rename_game(&PSP, "Rush.iso", "Rush Two", &why, &done) && !done.failed);
	CHECK(reads("Saves/PSP/SAVEDATA/ULUS10041DATA00/PARAM.SFO", "sfo") &&
	      reads("Saves/PSP/SAVEDATA/ULUS10041DATA00/DATA.BIN", "data"));
	CHECK(reads("shared/.zyperos/PSP/Rush.iso.auto.state", "psp auto") &&
	      reads("shared/.zyperos/PSP/Rush Two.iso.auto.state", "psp auto"));
	put("Roms/ScummVM/Tent/tent.scummvm", "tent");
	put("shared/.zyperos/ScummVM/Tent.auto.state", "tent auto");
	CHECK(rename_game(&SCUMM, "Tent/tent.scummvm", "Tent Two", &why, &done) && !done.failed);
	CHECK(there("shared/.zyperos/ScummVM/Tent.auto.state") && there("shared/.zyperos/ScummVM/Tent Two.auto.state"));

	printf("OpenBOR's own saves:\n");
	put("Roms/OpenBOR/Fists.pak", "pak");
	put("Saves/openbor/Saves/Fists.sav", "bor save");
	put("Saves/openbor/Saves/Fists.hi", "bor scores");
	CHECK(rename_game(&BOR, "Fists.pak", "Fists Two", &why, &done) && !done.failed);
	CHECK(reads("Saves/openbor/Saves/Fists.sav", "bor save") && reads("Saves/openbor/Saves/Fists Two.sav", "bor save") &&
	      reads("Saves/openbor/Saves/Fists.hi", "bor scores") && reads("Saves/openbor/Saves/Fists Two.hi", "bor scores"));
	put_ago("Saves/openbor/Saves/Fists Two.sav", "bor played", 9);
	CHECK(rename_game(&BOR, "Fists Two.pak", "Fists", &why, &done) && !done.failed);
	CHECK(reads("Saves/openbor/Saves/Fists.sav", "bor played") &&
	      with("Saves/openbor/.stversions/Saves", "Fists~", "bor save") == 1);
	/* nothing asks about these: a name that another's have is taken */
	put("Saves/openbor/Saves/Fists Four.sav", "another's");
	CHECK(!rename_game(&BOR, "Fists.pak", "Fists Four", &why, &done) && why == GR_TAKEN);
	CHECK(there("Roms/OpenBOR/Fists.pak"));

	on_card2();

	printf("the older copy: its line in the start's list, and no room for it:\n");
	put("Roms/Game Boy/Rue.gb", "rom");
	put_ago(GBS "Rue.srm", "Rue save", 7200);
	CHECK(rename_game(&GB, "Rue.gb", "Rue Two", &why, &done) && !done.failed);
	put_ago(GBS "Rue Two.srm", "played as Two", 9);
	/* the two copies a rename back makes of the one save: the new one's, and
	 * the one that goes into the older copies */
	g_fail_as = ENOSPC;
	for (g_fail = 1; g_fail <= 2; g_fail++) {
		g_synced = 0;
		CHECK(!rename_game(&GB, "Rue Two.gb", "Rue", &why, &done) && why == GR_OK && done.full && !done.game_moved);
		CHECK(reads(GBS "Rue.srm", "Rue save") && reads(GBS "Rue Two.srm", "played as Two") &&
		      there("Roms/Game Boy/Rue Two.gb") && !with(GBS ".stversions", "Rue", NULL) && !with(GBS, "zyperos-new", NULL));
	}
	g_fail = 0;
	g_fail_as = EIO;
	card2io_recase_list(cut_list());
	g_list = cut_list();
	CHECK(rename_game(&GB, "Rue Two.gb", "Rue", &why, &done) && !done.failed && g_older_line);
	g_list = NULL;
	card2io_recase_list(NULL);
	CHECK(reads(GBS "Rue.srm", "played as Two") && with(GBS ".stversions", "Rue~", "Rue save") == 1);

	printf("the older copy: the time twice in its name, two of one second beside each other, the longest name:\n");
	CHECK(older_times(GBS ".stversions", "Rue", 2) == 1 && older_times(GBS ".stversions", "Rue", 1) == 0);
	for (int k = 2; k < 4; k++) {
		CHECK(rename_game(&GB, "Rue.gb", "Rue Two", &why, &done) && !done.failed);
		put_ago(GBS "Rue Two.srm", k == 2 ? "played second" : "played third", 5);
		CHECK(rename_game(&GB, "Rue Two.gb", "Rue", &why, &done) && !done.failed);
		CHECK(older_times(GBS ".stversions", "Rue", 2) == k && older_times(GBS ".stversions", "Rue", 1) == 0);
	}
	{
		char stem[GR_NAME_MAX + 1], rom[GR_NAME_MAX + 8], rel[GR_NAME_MAX + 64];

		memset(stem, 'y', GR_NAME_MAX);
		memcpy(stem, "Fay", 3);
		stem[GR_NAME_MAX] = '\0';
		snprintf(rom, sizeof rom, "%s.gb", stem);
		snprintf(rel, sizeof rel, "Roms/Game Boy/%s", rom);
		put(rel, "rom");
		snprintf(rel, sizeof rel, GBS "%s.srm", stem);
		put_ago(rel, "Fay save", 7200);
		CHECK(rename_game(&GB, rom, "Fay Two", &why, &done) && !done.failed);
		put_ago(GBS "Fay Two.srm", "played as Two", 9);
		CHECK(rename_game(&GB, "Fay Two.gb", stem, &why, &done) && !done.failed);
		CHECK(reads(rel, "played as Two") && older_times(GBS ".stversions", stem, 2) == 1);
	}

	printf("a power cut inside the rename that names an older copy:\n");
	put("Roms/Game Boy/Fir.gb", "rom");
	put_ago(GBS "Fir.srm", "Fir save", 7200);
	CHECK(rename_game(&GB, "Fir.gb", "Fir Two", &why, &done) && !done.failed);
	put_ago(GBS "Fir Two.srm", "played as Two", 90);
	CHECK(rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && !done.failed);
	{
		/* what the cut leaves on FAT: both names on one data */
		char dir[1200], v[1600] = "", stage[1300];
		struct dirent *e;
		DIR *d;

		snprintf(dir, sizeof dir, "%s/" GBS ".stversions", root);
		if ((d = opendir(dir))) {
			while ((e = readdir(d)))
				if (!strncmp(e->d_name, "Fir~", 4)) snprintf(v, sizeof v, "%s/%s", dir, e->d_name);
			closedir(d);
		}
		snprintf(stage, sizeof stage, "%s/Fir.srm.zyperos-new", dir);
		CHECK(v[0] && !link(v, stage));
		CHECK(rename_game(&GB, "Fir.gb", "Fir Two", &why, &done) && !done.failed);
		put_ago(GBS "Fir Two.srm", "played again", 9);
		CHECK(rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && !done.failed);
		CHECK(reads(GBS "Fir.srm", "played again") && with(GBS ".stversions", ".zyperos-kept", "Fir save") == 1);
		CHECK(with(GBS ".stversions", "Fir~", "Fir save") == 2 && with(GBS ".stversions", "Fir~", "played as Two") == 1);
		CHECK(!there(GBS ".stversions/Fir.srm.zyperos-new"));
	}

	printf("a part of it shared, a change of capitals, and Sync off again:\n");
	CHECK(gr_synced(true, ~0u) == (GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS | GD_SYNC_LISTS) && !gr_synced(false, ~0u) &&
	      !gr_synced(true, 0));
	for (int k = 0; k < 2; k++) {
		g_sync = k ? GD_SYNC_STATES : GD_SYNC_SAVES;
		game("Ivy");
		CHECK(rename_game(&GB, "Ivy.gb", "Ivy Two", &why, &done) && !done.failed && whole("Ivy Two", "Ivy"));
		CHECK(there(GBS "Ivy.srm") == !k && there(GBS "Ivy.rtc") == !k && there(GBT "Ivy.gb.auto.state") == k &&
		      there(GBT "Ivy.gb.1.state") == k);
		sweep("Ivy");
	}
	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
	CHECK(rename_game(&GB, "Reed.gb", "REED", &why, &done) && !done.failed);
	CHECK(there(GBS "REED.srm"));
	g_sync = 0;
	game("Ash");
	CHECK(rename_game(&GB, "Ash.gb", "Ash Two", &why, &done) && !done.failed && !done.copied);
	CHECK(whole("Ash Two", "Ash") && !with(GBS, "Ash.", NULL) && !with(GBT, "Ash.", NULL));
}

int main(int argc, char **argv)
{
	char dev[400], lib[400], t[256];
	gr_why why;
	gr_done done;
	game_meta m = { 0 };

	g_self = argv[0];
	if (argc == 6) snprintf(root, sizeof root, "%s", argv[1]);
	else if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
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
	if (argc == 6) return apart_run(argv);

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
	put("shared/.zyperos/Game Boy/Tetris (World).gb.auto.rew", "rew");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.3.state", "st");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.3.png", "png");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.card.png", "pic");    /* the picture its card shows */
	put("shared/.zyperos/Game Boy/Tetris (World).gb.card.bmp", "pic");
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
	db_set_str(db_dev(), "core.GB.Tetris (World).gb", "gambatte");
	db_set_str(db_lib(), "artsrc.Game Boy/Tetris (World)", "lr");
	db_set_str(db_lib(), "map.GB.Tetris (World).gb", "a:b,b:a");
	db_set_str(db_lib(), "stick.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "lstick.GB.Tetris (World).gb", "off");
	db_set_str(db_lib(), "cheevos.popups.GB.Tetris (World).gb", "off");
	db_set_str(db_lib(), "rate.GB.Tetris (World).gb", "30");
	db_set_str(db_lib(), "n64timing.GB.Tetris (World).gb", "original");
	db_set_str(db_lib(), "cheats.GB.Tetris (World).gb", "0badf00d");
	db_set_str(db_lib(), "cheats-asked.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "map.GB.Tetris (World) (Rev 1).gb", "x:y");

	/* One a game deleted by an older version left there, a .bmp at that:
	 * it stays, and the rename is made */
	printf("the picture of a game's card, where the new name has one:\n");
	put("Roms/Game Boy/Wisp.gb", "rom");
	put("shared/.zyperos/Game Boy/Wisp.gb.card.png", "its own");
	put("shared/.zyperos/Game Boy/Wisp Two.gb.card.bmp", "left there");
	CHECK(rename_game(&GB, "Wisp.gb", "Wisp Two", &why, &done) && why == GR_OK && !done.failed);
	CHECK(there("Roms/Game Boy/Wisp Two.gb") && !there("Roms/Game Boy/Wisp.gb"));
	CHECK(reads("shared/.zyperos/Game Boy/Wisp Two.gb.card.bmp", "left there") &&
	      !there("shared/.zyperos/Game Boy/Wisp Two.gb.card.png"));
	/* a change of capitals alone is its own picture, which goes along */
	put("Roms/Game Boy/Larch.gb", "rom");
	put("shared/.zyperos/Game Boy/Larch.gb.card.png", "larch");
	CHECK(rename_game(&GB, "Larch.gb", "LARCH", &why, &done) && why == GR_OK && !done.failed);
	CHECK(reads("shared/.zyperos/Game Boy/LARCH.gb.card.png", "larch"));

	printf("one name in two folders of a shelf:\n");
	for (int i = 0; i < 2; i++) {
		static const char *const F[] = { "megadrive", "md" }, *const E[] = { "bin", "md" };
		char p[300];

		snprintf(p, sizeof p, "Roms/%s/Two (USA).%s", F[i], E[i]);
		put(p, "rom");
		snprintf(p, sizeof p, "Roms/%s/.media/Two (USA).png", F[i]);
		put(p, "png");
		snprintf(p, sizeof p, "Roms/%s/.media/.before/Two (USA).png", F[i]);
		put(p, "png");
		snprintf(p, sizeof p, "Roms/%s/.media/Two (USA).png.kept", F[i]);
		put(p, "png");
		snprintf(p, sizeof p, "artsrc.%s/Two (USA)", F[i]);
		db_set_str(db_lib(), p, F[i]);
	}
	CHECK(rename_game(&MD2, "Two (USA).md", "Three", &why, &done));
	CHECK(there("Roms/md/Three.md") && there("Roms/md/.media/Three.png") && there("Roms/md/.media/.before/Three.png") &&
	      there("Roms/md/.media/Three.png.kept") && !there("Roms/md/.media/Two (USA).png") && !there("Roms/md/.media/.before/Two (USA).png"));
	CHECK(there("Roms/megadrive/Two (USA).bin") && there("Roms/megadrive/.media/Two (USA).png") && there("Roms/megadrive/.media/.before/Two (USA).png") &&
	      there("Roms/megadrive/.media/Two (USA).png.kept") && !there("Roms/megadrive/.media/Three.png"));
	db_get_str(db_lib(), "artsrc.md/Three", t, sizeof t, "");
	CHECK(!strcmp(t, "md") && !db_has(db_lib(), "artsrc.md/Two (USA)"));
	db_get_str(db_lib(), "artsrc.megadrive/Two (USA)", t, sizeof t, "");
	CHECK(!strcmp(t, "megadrive") && !db_has(db_lib(), "artsrc.megadrive/Three"));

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
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.auto.rew") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.auto.rew") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.3.state") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.3.png") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.3.png") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.auto.state"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris DX Test.gb.card.png") && there("shared/.zyperos/Game Boy/Tetris DX Test.gb.card.bmp") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.card.png") && !there("shared/.zyperos/Game Boy/Tetris (World).gb.card.bmp"));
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
	CHECK(db_get_str(db_dev(), "core.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "gambatte"));
	CHECK(!db_has(db_lib(), "pak.GB.Tetris (World).gb"));
	/* rename_moves_map_and_stick */
	CHECK(db_get_str(db_lib(), "map.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "a:b,b:a"));
	CHECK(db_get_str(db_lib(), "stick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "1"));
	CHECK(!db_has(db_lib(), "map.GB.Tetris (World).gb") && !db_has(db_lib(), "stick.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "map.GB.Tetris (World) (Rev 1).gb"));            /* the neighbour's */
	/* and its own Left Stick as D-pad (src/lstick.h) */
	CHECK(db_get_str(db_lib(), "lstick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "off"));
	CHECK(!db_has(db_lib(), "lstick.GB.Tetris (World).gb"));
	/* and its own Pop-ups in This Game (src/cheevos.h) */
	CHECK(db_get_str(db_lib(), "cheevos.popups.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "off"));
	CHECK(!db_has(db_lib(), "cheevos.popups.GB.Tetris (World).gb"));
	/* and the rate Frame Rate's Auto left it at (src/gamerate.h) */
	CHECK(db_get_int(db_lib(), "rate.GB.Tetris DX Test.gb", 0) == 30);
	CHECK(!db_has(db_lib(), "rate.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "n64timing.GB.Tetris DX Test.gb"));
	CHECK(!db_has(db_lib(), "n64timing.GB.Tetris (World).gb"));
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
	put("Saves/Game Boy/Pokemon Gold.disc", "its disc");
	put("Saves/Pokemon Gold.disc", "its flat disc");
	put("Saves/Pokemon Gold Test.disc", "a deleted game's");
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
	/* The disc it was left on: with it, but not over one that is there, which
	 * does not stop the rename either */
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.disc") && !there("Saves/Game Boy/Pokemon Gold.disc"));
	CHECK(reads("Saves/Pokemon Gold Test.disc", "a deleted game's") && there("Saves/Pokemon Gold.disc"));
	CHECK(there("Saves/Pokemon Gold Test.srm.bak") && !there("Saves/Pokemon Gold.srm.bak"));
	CHECK(there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.state.bak") &&
	      there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.bmp.bak"));
	CHECK(there("Saves/Game Boy/Pokemon Gold (Rev 1).srm.bak") && there("Saves/Game Boy/Pokemon Gold.srm.bak1") &&
	      there("Saves/Game Boy/Pokemon Gold.srm.bakup") && there("Saves/Game Boy/Pokemon Gold.srm.bak02"));
	/* a backup under the new name already there: refused, nothing moved */
	put("Saves/Game Boy/Lone Test.srm.bak", "someone else's");
	CHECK(!rename_game(&GB, "Pokemon Gold Test.gb", "Lone Test", &why, &done) && why == GR_TAKEN);
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm.bak") && there("Roms/Game Boy/Pokemon Gold Test.gb"));

	/* What is tied to a move that is not written out stays */
	printf("the console's save moved and not written out:\n");
	put("Roms/Game Boy/Zelda (USA).gb", "rom");
	put("Saves/Zelda (USA).srm", "before Sync");
	put("Saves/Game Boy/Zelda (USA).srm", "played since");
	{
		char at[1200];

		snprintf(at, sizeof at, "%s/Game Boy", saves);
		g_unwritten = at;
		CHECK(rename_game(&GB, "Zelda (USA).gb", "Zelda", &why, &done) && done.unsynced);
		g_unwritten = NULL;
	}
	CHECK(reads("Saves/Game Boy/Zelda.srm", "played since"));
	CHECK(reads("Saves/Zelda (USA).srm", "before Sync") && !there("Saves/Zelda.srm"));
	/* A kept name goes where its save is, written out or not. An empty save's
	 * data is in one (src/leftover.h), and no line in the list would bring it
	 * along later */
	printf("an empty save moved and not written out, its data under a kept name:\n");
	put("Roms/Game Boy/Ganon (USA).gb", "rom");
	put("Saves/Game Boy/Ganon (USA).srm", "");
	put("Saves/Game Boy/.Ganon (USA).srm.zyperos-kept", "played since");
	{
		char at[1200];

		snprintf(at, sizeof at, "%s/Game Boy", saves);
		g_unwritten = at;
		CHECK(rename_game(&GB, "Ganon (USA).gb", "Ganon", &why, &done) && done.unsynced);
		g_unwritten = NULL;
	}
	CHECK(reads("Saves/Game Boy/.Ganon.srm.zyperos-kept", "played since") &&
	      !there("Saves/Game Boy/.Ganon (USA).srm.zyperos-kept"));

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
	} else {
		printf("  skipped: a card that refuses the console's folder, a file's mode does not stop root\n");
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

		/* With Sync on, the save Sync shares, in the console's folder: the new
		 * name gets its copy, the old one stays */
		put("card2/Roms/Game Boy/Peach (USA).gb", "rom");
		put("card2/Saves/Game Boy/Peach (USA).srm", "card");
		g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
		CHECK(rename_game(&GB, "Peach (USA).gb", "Peach", &why, &done) && !done.failed);
		g_sync = 0;
		CHECK(reads("card2/Saves/Game Boy/Peach.srm", "card") && reads("card2/Saves/Game Boy/Peach (USA).srm", "card"));
		CHECK(done.copied == 1);
		CHECK(there("card2/Roms/Game Boy/Peach.gb") && !there("card2/Roms/Game Boy/Peach (USA).gb"));
		CHECK(!there("list"));
		card2io_recase_list(NULL);
		card2io_mount(NULL);
		/* the system card's again for what follows */
		snprintf(roms, sizeof roms, "%s/Roms", root);
		snprintf(saves, sizeof saves, "%s/Saves", root);
		snprintf(states, sizeof states, "%s/shared/.zyperos", root);
		snprintf(cheats, sizeof cheats, "%s/Cheats", root);
	}

	asked_rows();
	shelf_folder_rows();
	folder_rows();
	cut_rows();
	settings_stay();
	twin_rows();

	with_sync_on();

	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("gamern: %d FAILED\n", failures); return 1; }
	printf("gamern: ok\n");
	return 0;
}
