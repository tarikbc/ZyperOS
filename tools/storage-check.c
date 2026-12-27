/* MENU > Storage's numbers, on a card made of small files (src/storage.h).
 *
 *   make check-storage
 *
 * The card holds a Game Boy shelf (Tetris and Zelda, a cover and a video
 * snap each, the cover and the snap of a game no longer there, an
 * achievement set), a PlayStation shelf (a .cue with its two .bin tracks),
 * saves, states (Tetris's, written today; and those of a game long gone,
 * two years old), music, a film, two audiobooks, a BIOS, ZyperOS and an
 * emulator. Every number the page shows is held to the bytes the card's own
 * files hold, read here with lstat, so the sums are the clusters the files
 * take, as statvfs counts them:
 *
 *   - each part: a system's games without its .media, its covers and its
 *     snaps apart, its states, the media roots with their counts;
 *   - each game's bytes are what Delete Game would give back: the .cue's
 *     tracks, the save, the states, the cover and the snap;
 *   - the bar's parts are the sums of those, and with free space they come
 *     to the card's whole size;
 *   - the unused art is the gone game's cover and snap alone, and the old
 *     states the gone game's alone.
 *
 * Then the cache: a second start reads it and lists no folder whose time
 * did not move; a game added lists its own folder again and nothing else;
 * a cache it cannot read is measured again, never believed. And the two
 * recommendations' work deletes exactly those files and nothing beside
 * them.
 *
 * The media pages: Music's and Audiobooks' albums and books in an artist's
 * or an author's folder, a folder of tracks at the top and a track at the
 * top; Videos' films and a series whole; each sized from the walk, the
 * items and what none of them holds (a playlist, a cover beside them) coming
 * to the folder's whole, from the cache as from the card. Deleting one
 * gives back its bytes, takes it out of the numbers at once, and refuses a
 * hidden name, "..", a third level and a link. And X's orders: size, A to
 * Z, Last Played, each falling back to the others so a list never
 * reshuffles, Last Played left out of a list with no such time.
 *
 * The second card (a handheld with two slots): its systems where the
 * library reads them on a card from another firmware (roms/psx, roms/gba),
 * its games and their art beside them, its Music, and a file no system
 * reads in Other; no saves and no states of its own; its own cache, by its
 * serial, which another card's never reads and which leaves the system
 * card's alone. Games on Both Cards is the copy of the game the system card
 * has too, with its art beside it, and its delete takes exactly that: never
 * the system card's copy, its save or its state, never another game.
 *
 * And the second card as it can come, ext4 with links in it: a games root
 * that is a link to the system card's Roms, and a system's folder that is a
 * link to the system card's own (by its ZyperOS name and by its
 * EmulationStation name), each where the system card holds the only copy of
 * a game: no row, nothing counted, nothing deleted. In a folder of the
 * card's own, a game that is a link to the system card's only copy, one that
 * is the same file (a hard link), and a FIFO named as a game: none counted,
 * opened or deleted; a real copy beside them is, alone.
 *
 * And a system whose shelf shows several folders (Arcade's cps1 and cps2):
 * one row, by its own folder's name, with the games, art, saves, states,
 * unused art and old states of them all, nothing of theirs in Other, a game
 * in two of them by its own folder, the same from the cache, and the
 * recommendations' work done in each.
 *
 * And a damaged second card, whose system folder gives EIO when it is
 * opened (tools/card2io-eio.c stands in for src/card2io.c, as the host has
 * no filesystem that fails so): that folder named among the card's folders
 * that cannot be read, kept in its cache, no system's row for it, and gone
 * from the list once it reads again.
 *
 * Links src/storage.c and src/gamedel.c (with what gamedel.c links), the
 * second card's listing (src/card2lib.c), not SDL.
 */
#include "../src/card2io.h"
#include "../src/storage.h"
#include "../src/config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static char root[] = "/tmp/zyperos-storage-check-XXXXXX";
static char roms[512], shared[512], zyp[512];
static int failures;

#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define CHECK_EQ(a, b) do { unsigned long long a_ = (a), b_ = (b); if (a_ != b_) { \
	printf("  FAIL %s:%d: %s is %llu, not %llu\n", __FILE__, __LINE__, #a, a_, b_); failures++; } } while (0)

/* A file of `bytes` at `rel` under the card, its folders made */
static void put(const char *rel, size_t bytes)
{
	char p[1200], *s;
	FILE *f;
	size_t i;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	for (s = p + strlen(root) + 1; (s = strchr(s, '/')); s++) {
		*s = '\0';
		mkdir(p, 0755);
		*s = '/';
	}
	if (!(f = fopen(p, "wb"))) { CHECK(!"a file could be made"); return; }
	for (i = 0; i < bytes; i++) fputc('a' + (int)(i % 26), f);
	fclose(f);
}

static void put_text(const char *rel, const char *text)
{
	char p[1200];
	FILE *f;

	put(rel, 0);
	snprintf(p, sizeof p, "%s/%s", root, rel);
	if ((f = fopen(p, "w"))) { fputs(text, f); fclose(f); }
}

/* What a file takes on the card, as storage.c counts it */
static unsigned long long on(const char *rel)
{
	char p[1200];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	if (lstat(p, &st) != 0) return 0;
	return st.st_blocks > 0 ? (unsigned long long)st.st_blocks * 512ull : (unsigned long long)st.st_size;
}

static bool there(const char *rel)
{
	char p[1200];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return lstat(p, &st) == 0;
}

/* One clock for the whole check, so a folder set back twice has one time */
static time_t g_t0;

/* A file's or a folder's time, `ago` seconds before the check began */
static void age(const char *rel, long ago)
{
	char p[1200];
	struct timeval tv[2];

	snprintf(p, sizeof p, "%s/%s", root, rel);
	tv[0].tv_sec = g_t0 - ago;
	tv[0].tv_usec = 0;
	tv[1] = tv[0];
	utimes(p, tv);
}

/* Every folder the walk reads, an hour old: the cache's racy rule lists a
 * folder again while its time is within seconds of its listing */
static const char *const DIRS[] = {
	"", "Roms", "Roms/Game Boy", "Roms/Game Boy/.media", "Roms/Game Boy/.media/.before", "Roms/Game Boy/.cheevos",
	"Roms/PlayStation", "Saves", ".userdata", ".userdata/shared", ".userdata/shared/.zyperos",
	".userdata/shared/.zyperos/Game Boy", "Music", "Music/Artist", "Music/Artist/Album",
	"Videos", "Audiobooks", "Audiobooks/Book", "Bios", "ZyperOS", "Emulators",
	"Emulators/Flycast", "Roms/Ports", "Roms/Ports/stardewvalley",
	"Roms/Ports/stardewvalley/gamedata", "Roms/Ports/.media", "Roms/Ports/celeste",
	"Roms/Ports/PortMaster", "Roms/Ports/PortMaster/libs", "Roms/Ports/gtavc",
	"Roms/Ports/apotris", NULL,
};

static void settle(long ago)
{
	int i;

	for (i = 0; DIRS[i]; i++) age(DIRS[i], ago);
}

static void card(void)
{
	put("Roms/Game Boy/Tetris.gb", 32768);
	put("Roms/Game Boy/.media/Tetris.png", 41000);
	put("Roms/Game Boy/.media/Tetris.mp4", 300000);
	put("Roms/Game Boy/.media/Old Game.png", 52000);
	put("Roms/Game Boy/.media/Old Game.mp4", 260000);
	/* the covers Cover and Video put aside: one a game's, one a gone game's */
	put("Roms/Game Boy/.media/.before/Tetris.png", 41000);
	put("Roms/Game Boy/.media/.before/Old Game.png", 37000);
	put("Roms/Game Boy/.media/._Tetris.png", 4096);          /* a Mac's twin: no cover */
	put("Roms/Game Boy/.cheevos/Tetris.set", 9000);
	put_text("Roms/PlayStation/Game.cue",
	         "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n"
	         "FILE \"Game (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n");
	put("Roms/PlayStation/Game (Track 1).bin", 700000);
	put("Roms/PlayStation/Game (Track 2).bin", 120000);
	put("Saves/Tetris.srm", 8192);
	put("Saves/Game.srm", 131072);
	put(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.state", 70000);
	put(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.bmp", 30000);
	put(".userdata/shared/.zyperos/Game Boy/Tetris.gb.undo.state", 60000);   /* Undo Load's */
	put(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state", 90000);
	put(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp", 20000);
	age(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state", 2L * 365 * 24 * 3600);
	age(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp", 2L * 365 * 24 * 3600);
	put("Music/Artist/Album/01 One.mp3", 400000);
	put("Music/Artist/Album/02 Two.flac", 900000);
	put("Music/Artist/Album/cover.jpg", 60000);
	put("Videos/Film.mp4", 2000000);
	put("Audiobooks/Book/Chapter 1.mp3", 500000);
	put("Audiobooks/Another.m4b", 300000);
	put("Bios/scph5501.bin", 524288);
	put("ZyperOS/zyperos.elf", 1500000);
	put("Emulators/Flycast/flycast", 250000);
	/* The Ports shelf, as PortMaster lays it out (2026-11-08, my Pixel
	 * 2): a port by its port.json, one by its GAMEDIR, PortMaster, a port
	 * whose script is gone, a folder of nothing's, and a loose file */
	put_text("Roms/Ports/StardewValley.sh", "#!/bin/bash\nGAMEDIR=/$directory/ports/stardewvalley\n");
	put_text("Roms/Ports/stardewvalley/port.json",
	         "{\"items\": [\"stardewvalley/\", \"StardewValley.sh\"], \"attr\": {\"title\": \"Stardew Valley\"}}");
	put("Roms/Ports/stardewvalley/gamedata/Stardew Valley.dll", 900000);
	put("Roms/Ports/.media/StardewValley.png", 40000);
	put_text("Roms/Ports/Celeste.sh", "#!/bin/bash\nGAMEDIR=\"/$directory/ports/celeste/\"\n");
	put("Roms/Ports/celeste/Celeste.exe", 1200000);
	put("Roms/Ports/PortMaster.sh", 0);
	put("Roms/Ports/PortMaster/libs/mono.squashfs", 1500000);
	put_text("Roms/Ports/gtavc/port.json",
	         "{\"items\": [\"gtavc/\", \"Grand Theft Auto Vice City.sh\"], "
	         "\"attr\": {\"title\": \"Grand Theft Auto: Vice City\"}}");
	put("Roms/Ports/gtavc/data.img", 1600000);
	put("Roms/Ports/apotris/apotris.bin", 140000);
	put("Roms/Ports/gamelist.xml", 3000);
	/* A Mac had the card (src/macfiles.h): its twins, Finder's .DS_Store, a
	 * zip's __MACOSX, Spotlight's index and fseventsd's log at the top.
	 * None of it is a system's, a port's, art, media or ZyperOS's: their
	 * room is Other's */
	put("Roms/Game Boy/._Tetris.gb", 4096);
	put("Roms/Game Boy/.DS_Store", 6148);
	put("Roms/Ports/._Celeste.sh", 4096);
	put("Roms/Ports/__MACOSX/._StardewValley.sh", 4096);
	put("Music/.DS_Store", 6148);
	put("Music/__MACOSX/Artist/Album/._01 One.mp3", 4096);
	put("Videos/._Film.mp4", 4096);
	put(".Spotlight-V100/Store-V2/A1B2/0.indexArrays", 500000);
	put(".fseventsd/0000000000a1b2c3", 70000);
}

static st_paths paths(void)
{
	return (st_paths){ root, roms, shared, zyp, false };
}

static const char *SYS_GB = "Game Boy", *SYS_PS = "PlayStation", *SYS_PRT = "Ports";

static st_systems systems(void)
{
	st_systems s = { .folders = { SYS_GB, SYS_PS, SYS_PRT }, .n = 3, .ports = SYS_PRT };
	return s;
}

static st_game_in GAMES[8];
static int ngames;

static void games(bool zelda)
{
	ngames = 0;
	GAMES[ngames++] = (st_game_in){ SYS_GB, "GB", "mgba", "gb,gbc,zip", "Tetris.gb", "Tetris", false, 0 };
	if (zelda)
		GAMES[ngames++] = (st_game_in){ SYS_GB, "GB", "mgba", "gb,gbc,zip", "Zelda.gb", "Zelda", false, 0 };
	GAMES[ngames++] = (st_game_in){ SYS_PS, "PS1", "pcsx", "cue,chd", "Game.cue", "Game", false, 0 };
	GAMES[ngames++] = (st_game_in){ SYS_PRT, "PRT", "port", "sh", "Celeste.sh", "Celeste", false, 0 };
	GAMES[ngames++] = (st_game_in){ SYS_PRT, "PRT", "port", "sh", "PortMaster.sh", "PortMaster", false, 0 };
	GAMES[ngames++] = (st_game_in){ SYS_PRT, "PRT", "port", "sh", "StardewValley.sh", "StardewValley", false, 0 };
}

static const st_sys *sys_of(const st_card *c, const char *folder)
{
	int i;

	for (i = 0; i < c->nsys; i++)
		if (!strcmp(c->sys[i].folder, folder)) return &c->sys[i];
	return NULL;
}

static void measure_now(bool cache)
{
	st_paths p = paths();
	st_systems s = systems();

	st_measure_now(&p, &s, GAMES, ngames, (long)time(NULL), cache);
}

/* Everything the first walk must say, in one place, for each start */
static void numbers(const char *when)
{
	st_card c;
	const st_sys *gb, *ps;
	st_game_size t, g;
	unsigned long long cats = 0;
	int k;

	printf("%s\n", when);
	st_snapshot(&c);
	CHECK(c.measured);
	CHECK(!c.walking);
	gb = sys_of(&c, SYS_GB);
	ps = sys_of(&c, SYS_PS);
	CHECK(gb && ps);
	if (!gb || !ps) return;

	/* A system's parts: its games without .media (the set is with them),
	 * its covers and snaps apart, its states */
	CHECK_EQ(gb->games, on("Roms/Game Boy/Tetris.gb") + on("Roms/Game Boy/.cheevos/Tetris.set"));
	/* a Mac's files are none of it: ._Tetris.gb, .DS_Store, .media's ._ */
	CHECK_EQ(gb->covers, on("Roms/Game Boy/.media/Tetris.png") + on("Roms/Game Boy/.media/Old Game.png") +
	                     on("Roms/Game Boy/.media/.before/Tetris.png") +
	                     on("Roms/Game Boy/.media/.before/Old Game.png"));
	CHECK_EQ(gb->snaps, on("Roms/Game Boy/.media/Tetris.mp4") + on("Roms/Game Boy/.media/Old Game.mp4"));
	CHECK_EQ(gb->states, on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.state") +
	                     on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.bmp") +
	                     on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.undo.state") +
	                     on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state") +
	                     on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp"));
	CHECK_EQ(gb->saves, on("Saves/Tetris.srm"));
	CHECK_EQ(ps->games, on("Roms/PlayStation/Game.cue") + on("Roms/PlayStation/Game (Track 1).bin") +
	                    on("Roms/PlayStation/Game (Track 2).bin"));
	CHECK_EQ(ps->saves, on("Saves/Game.srm"));

	/* The roots, and the counts their captions say */
	CHECK_EQ(c.music, on("Music/Artist/Album/01 One.mp3") + on("Music/Artist/Album/02 Two.flac") +
	                  on("Music/Artist/Album/cover.jpg"));
	CHECK_EQ(c.nmusic, 2);
	CHECK_EQ(c.videos, on("Videos/Film.mp4"));
	CHECK_EQ(c.nvideos, 1);
	CHECK_EQ(c.books, on("Audiobooks/Book/Chapter 1.mp3") + on("Audiobooks/Another.m4b"));
	CHECK_EQ(c.nbooks, 2);
	CHECK_EQ(c.bios, on("Bios/scph5501.bin"));
	CHECK_EQ(c.zyperos, on("ZyperOS/zyperos.elf"));
	CHECK_EQ(c.emulators, on("Emulators/Flycast/flycast"));
	CHECK_EQ(c.saves, on("Saves/Tetris.srm") + on("Saves/Game.srm"));

	/* A game's bytes are what Delete Game gives back, by part */
	CHECK(st_game(SYS_GB, "Tetris.gb", &t));
	/* its cached achievement set goes with it, and is in its folder */
	CHECK_EQ(t.games, on("Roms/Game Boy/Tetris.gb") + on("Roms/Game Boy/.cheevos/Tetris.set"));
	CHECK_EQ(t.saves, on("Saves/Tetris.srm"));
	CHECK_EQ(t.states, on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.state") +
	                   on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.bmp") +
	                   on(".userdata/shared/.zyperos/Game Boy/Tetris.gb.undo.state"));
	/* its cover, its video, and the cover Cover and Video put aside */
	CHECK_EQ(t.art, on("Roms/Game Boy/.media/Tetris.png") + on("Roms/Game Boy/.media/Tetris.mp4") +
	                on("Roms/Game Boy/.media/.before/Tetris.png"));
	CHECK_EQ(t.bytes, t.games + t.saves + t.states + t.art);
	CHECK(st_game(SYS_PS, "Game.cue", &g));
	CHECK_EQ(g.games, on("Roms/PlayStation/Game.cue") + on("Roms/PlayStation/Game (Track 1).bin") +
	                  on("Roms/PlayStation/Game (Track 2).bin"));
	CHECK_EQ(g.saves, on("Saves/Game.srm"));

	/* The Ports shelf: each port its script and its own folders and cover,
	 * PortMaster its script and its folder, the folders no script names
	 * rows of their own, and the rows with the loose file come to the
	 * shelf's whole */
	{
		const st_sys *pr = sys_of(&c, SYS_PRT);
		st_game_size sv, ce, pm;
		st_orphan o[8];
		int no = st_orphans(o, 8), i;
		unsigned long long rows = 0;

		CHECK(pr != NULL);
		CHECK(st_game(SYS_PRT, "StardewValley.sh", &sv));
		CHECK_EQ(sv.bytes, on("Roms/Ports/StardewValley.sh") + on("Roms/Ports/stardewvalley/port.json") +
		                   on("Roms/Ports/stardewvalley/gamedata/Stardew Valley.dll") +
		                   on("Roms/Ports/.media/StardewValley.png"));
		CHECK(st_game(SYS_PRT, "Celeste.sh", &ce));
		CHECK_EQ(ce.bytes, on("Roms/Ports/Celeste.sh") + on("Roms/Ports/celeste/Celeste.exe"));
		CHECK(st_game(SYS_PRT, "PortMaster.sh", &pm));
		CHECK_EQ(pm.bytes, on("Roms/Ports/PortMaster.sh") + on("Roms/Ports/PortMaster/libs/mono.squashfs"));
		CHECK_EQ(no, 2);
		for (i = 0; i < no; i++) {
			if (!strcmp(o[i].folder, "gtavc")) {
				CHECK(!strcmp(o[i].title, "Grand Theft Auto: Vice City"));
				CHECK_EQ(o[i].bytes, on("Roms/Ports/gtavc/port.json") + on("Roms/Ports/gtavc/data.img"));
			} else {
				CHECK(!strcmp(o[i].folder, "apotris"));
				CHECK(!strcmp(o[i].title, ""));
				CHECK_EQ(o[i].bytes, on("Roms/Ports/apotris/apotris.bin"));
			}
			rows += o[i].bytes;
		}
		rows += sv.bytes + ce.bytes + pm.bytes + on("Roms/Ports/gamelist.xml");
		if (pr) CHECK_EQ(rows, pr->games + pr->covers + pr->snaps + pr->states + pr->saves);
	}

	/* The recommendations: the gone game's cover and snap, never a Mac's
	 * twin, and the gone game's two-year-old states, never today's */
	CHECK_EQ(c.unused_art, on("Roms/Game Boy/.media/Old Game.png") + on("Roms/Game Boy/.media/Old Game.mp4") +
	                       on("Roms/Game Boy/.media/.before/Old Game.png"));
	CHECK_EQ(c.unused_covers, 2);
	CHECK_EQ(c.unused_snaps, 1);
	CHECK_EQ(c.old_states, on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state") +
	                       on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp"));
	CHECK_EQ(c.old_state_games, 1);

	/* The bar: its parts are the sums, and with free space the whole card */
	{
		const st_sys *pr = sys_of(&c, SYS_PRT);

		CHECK_EQ(c.cat[STC_GAMES], gb->games + ps->games + (pr ? pr->games : 0));
		CHECK_EQ(c.cat[STC_ART], gb->covers + gb->snaps + ps->covers + ps->snaps +
		                         (pr ? pr->covers + pr->snaps : 0));
	}
	CHECK_EQ(c.cat[STC_SAVES], c.saves + c.states);
	CHECK_EQ(c.cat[STC_MEDIA], c.music + c.videos + c.books + c.bgm);
	CHECK_EQ(c.cat[STC_ZYPEROS], c.zyperos + c.emulators + c.partitions);
	for (k = 0; k < STC_COUNT; k++) cats += c.cat[k];
	CHECK_EQ(cats + c.free, c.total);
	/* ...and a Mac's files, counted in none of the parts above, are Other's */
	CHECK(c.cat[STC_OTHER] >= on(".Spotlight-V100/Store-V2/A1B2/0.indexArrays") + on(".fseventsd/0000000000a1b2c3") +
	                          on("Roms/Game Boy/._Tetris.gb") + on("Music/.DS_Store"));
}

/* A media page's item by its path under the root, NULL for none */
static const st_media *item(const st_media *v, int n, const char *rel)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(v[i].rel, rel)) return &v[i];
	return NULL;
}

static unsigned long long items_bytes(const st_media *v, int n)
{
	unsigned long long b = 0;
	int i;

	for (i = 0; i < n; i++) b += v[i].bytes;
	return b;
}

/* Music's, Videos' and Audiobooks' items as their pages list them */
static void media_items_say(const char *when)
{
	st_card c;
	st_media *m;
	const st_media *it;
	int n;

	printf("%s\n", when);
	st_snapshot(&c);

	/* Music: the artist's album, a folder of tracks at the top, a track at
	 * the top; the playlist, the artist's picture and the covers' .media
	 * are the rest */
	n = st_media_items(STM_MUSIC, &m);
	CHECK_EQ(n, 3);
	it = item(m, n, "Artist/Album");
	CHECK(it && it->folder && !strcmp(it->name, "Album") && !strcmp(it->parent, "Artist"));
	if (it) {
		CHECK_EQ(it->bytes, on("Music/Artist/Album/01 One.mp3") + on("Music/Artist/Album/02 Two.flac") +
		                    on("Music/Artist/Album/cover.jpg"));
		CHECK_EQ(it->count, 2);
	}
	it = item(m, n, "Compilation");
	CHECK(it && it->folder && !it->parent[0] && it->count == 1);
	if (it) CHECK_EQ(it->bytes, on("Music/Compilation/01 A.mp3"));
	it = item(m, n, "Loose Song.mp3");
	CHECK(it && !it->folder && !strcmp(it->name, "Loose Song"));
	if (it) CHECK_EQ(it->bytes, on("Music/Loose Song.mp3"));
	CHECK_EQ(items_bytes(m, n) + on("Music/playlist.m3u") + on("Music/Artist/artist.jpg") +
	         on("Music/.media/Compilation.jpg"), c.music);
	free(m);

	/* Videos: a film, and a series whole */
	n = st_media_items(STM_VIDEOS, &m);
	CHECK_EQ(n, 2);
	it = item(m, n, "Film.mp4");
	CHECK(it && !it->folder && !strcmp(it->name, "Film"));
	it = item(m, n, "Series");
	CHECK(it && it->folder && it->count == 2);
	if (it) CHECK_EQ(it->bytes, on("Videos/Series/Ep 1.mp4") + on("Videos/Series/Ep 2.mkv"));
	CHECK_EQ(items_bytes(m, n) + on("Videos/notes.txt"), c.videos);
	free(m);

	/* Audiobooks: a book at the top, a file at the top, and an author's */
	n = st_media_items(STM_BOOKS, &m);
	CHECK_EQ(n, 3);
	CHECK(item(m, n, "Book") && item(m, n, "Another.m4b"));
	it = item(m, n, "Author/Book Two");
	CHECK(it && !strcmp(it->parent, "Author"));
	CHECK_EQ(items_bytes(m, n), c.books);
	free(m);

	/* The menu's own tracks, counted beside Music */
	CHECK_EQ(c.bgm, on("Menu Music/Theme.ogg"));
	CHECK_EQ(c.nbgm, 1);
}

static void media_pages(void)
{
	st_paths pp = paths();
	st_card was, c;
	st_media *m;
	unsigned long long want;
	int n;
	char lnk[1200];

	put("Music/Compilation/01 A.mp3", 200000);
	put("Music/Loose Song.mp3", 150000);
	put("Music/playlist.m3u", 5000);
	put("Music/Artist/artist.jpg", 30000);
	put("Music/.media/Compilation.jpg", 20000);
	put("Videos/Series/Ep 1.mp4", 800000);
	put("Videos/Series/Ep 2.mkv", 700000);
	put("Videos/notes.txt", 1000);
	put("Audiobooks/Author/Book Two/Part 1.mp3", 250000);
	put("Menu Music/Theme.ogg", 100000);
	snprintf(lnk, sizeof lnk, "%s/Music/Link", root);
	if (symlink("../Roms", lnk) != 0) CHECK(!"a link could be made");
	games(false);
	st_reset();
	measure_now(true);
	media_items_say("the media pages: albums, books and films by folder, and the rest beside them");
	st_reset();
	measure_now(true);
	media_items_say("and the same from a second start");

	printf("one of two names on one data is not deleted\n");
	{
		char a[600], b[600];
		struct timespec t[2] = { { 1000, 0 }, { 1000, 0 } };

		put("Music/Pair.mp3", 4096);
		put("Music/.Pair.mp3.zyperos-kept", 4096);
		snprintf(a, sizeof a, "%s/Music/Pair.mp3", root);
		snprintf(b, sizeof b, "%s/Music/.Pair.mp3.zyperos-kept", root);
		CHECK(!utimensat(AT_FDCWD, a, t, 0) && !utimensat(AT_FDCWD, b, t, 0));
		st_reset();
		measure_now(true);
		CHECK(st_delete_media(&pp, STM_MUSIC, "Pair.mp3") > 0);
		CHECK(!there("Music/Pair.mp3") && there("Music/.Pair.mp3.zyperos-kept") &&
		      there("Music/.Pair.mp3.zyperos-kept2"));
		CHECK(!unlink(b));
		snprintf(b, sizeof b, "%s/Music/.Pair.mp3.zyperos-kept2", root);
		CHECK(!unlink(b));
		st_reset();
		measure_now(true);
	}

	printf("deleting a media item gives back its bytes and takes it out of the numbers at once\n");
	/* A leftover kept aside (src/leftover.h) leaves the folder before it goes */
	put("Music/Compilation/.Old.mp3.zyperos-kept", 0);
	{
		char kept[600];
		FILE *f;

		snprintf(kept, sizeof kept, "%s/Music/Compilation/.New.mp3.zyperos-kept", root);
		f = fopen(kept, "wb");
		CHECK(f && fputs("data", f) >= 0 && !fclose(f));
	}
	st_snapshot(&was);
	want = on("Music/Compilation/01 A.mp3");
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Compilation"), want);
	CHECK(!there("Music/Compilation"));
	CHECK(there(".zyperos-twins/.1.zyperos-kept"));
	st_snapshot(&c);
	CHECK_EQ(c.music, was.music - want);
	CHECK_EQ(c.free, was.free + want);
	CHECK(c.gen != was.gen);
	n = st_media_items(STM_MUSIC, &m);
	CHECK_EQ(n, 2);
	CHECK(!item(m, n, "Compilation"));
	free(m);
	want = on("Music/Loose Song.mp3");
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Loose Song.mp3"), want);
	CHECK(!there("Music/Loose Song.mp3"));
	want = on("Audiobooks/Author/Book Two/Part 1.mp3");
	CHECK_EQ(st_delete_media(&pp, STM_BOOKS, "Author/Book Two"), want);
	CHECK(!there("Audiobooks/Author/Book Two") && there("Audiobooks/Author"));

	printf("and refuses a hidden name, \"..\", a third level, a link and a path out of its root\n");
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, ".media"), 0);
	CHECK(there("Music/.media/Compilation.jpg"));
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, ".."), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "../Roms"), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Artist/.."), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Artist/"), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "/Artist"), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Artist/Album/01 One.mp3"), 0);
	CHECK(there("Music/Artist/Album/01 One.mp3"));
	/* A real folder that is no item of the walk (the artist above its
	 * albums): what a path cut short would name. Only listed items go */
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Artist"), 0);
	CHECK(there("Music/Artist/Album/01 One.mp3"));
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Link"), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Link/Game Boy"), 0);
	CHECK(there("Roms/Game Boy/Tetris.gb"));
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, ""), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, NULL), 0);
	CHECK_EQ(st_delete_media(&pp, STM_MUSIC, "Not There"), 0);
}

/* X's orders */
static bool order_is(const st_item *v, int n, const char *want)
{
	char got[64] = "";
	int i;

	for (i = 0; i < n; i++) strncat(got, v[i].title, 1);
	if (strcmp(got, want)) printf("  (the order is %s, not %s)\n", got, want);
	return !strcmp(got, want);
}

static void orders(void)
{
	static const st_item ROWS[] = {
		{ 1, 0, 300, true, "beta", 0 },
		{ 1, 1, 100, true, "Alpha", 200 },
		{ 1, 2, 300, true, "gamma", 100 },
		{ 1, 3, 0, false, "delta", 0 },
		{ 1, 4, 50, true, "Epsilon", 0 },
	};
	st_item v[5], *big;
	int i, n = 3000;
	bool ok = true;

	printf("X's orders: by size, A to Z and Last Played, each with the others to break a tie\n");
	memcpy(v, ROWS, sizeof v);
	CHECK(st_sort_items(v, 5, ST_SORT_SIZE));
	CHECK(order_is(v, 5, "bgAEd"));
	memcpy(v, ROWS, sizeof v);
	CHECK(st_sort_items(v, 5, ST_SORT_AZ));
	CHECK(order_is(v, 5, "AbdEg"));
	memcpy(v, ROWS, sizeof v);
	CHECK(st_sort_items(v, 5, ST_SORT_LAST));
	CHECK(order_is(v, 5, "AgbEd"));
	/* Sorting a sorted list again moves nothing */
	CHECK(st_sort_items(v, 5, ST_SORT_LAST));
	CHECK(order_is(v, 5, "AgbEd"));
	/* Rows alike in all but their place keep it */
	for (i = 0; i < 5; i++) v[i] = (st_item){ 1, 4 - i, 10, true, "same", 0 };
	CHECK(st_sort_items(v, 5, ST_SORT_AZ));
	for (i = 0; i < 5; i++) CHECK_EQ(v[i].index, i);
	CHECK(st_sort_items(NULL, 0, ST_SORT_SIZE));

	printf("three thousand rows come out in order\n");
	if (!(big = malloc((size_t)n * sizeof *big))) { CHECK(!"memory"); return; }
	for (i = 0; i < n; i++) big[i] = (st_item){ 1, i, (unsigned long long)((i * 7919) % 2999), true, "x", 0 };
	CHECK(st_sort_items(big, n, ST_SORT_SIZE));
	for (i = 1; i < n; i++)
		if (big[i - 1].bytes < big[i].bytes) ok = false;
	CHECK(ok);
	free(big);

	printf("X steps Size, A to Z, Last Played and round, without Last Played where there is none\n");
	CHECK_EQ(st_sort_next(ST_SORT_SIZE, true), ST_SORT_AZ);
	CHECK_EQ(st_sort_next(ST_SORT_AZ, true), ST_SORT_LAST);
	CHECK_EQ(st_sort_next(ST_SORT_LAST, true), ST_SORT_SIZE);
	CHECK_EQ(st_sort_next(ST_SORT_SIZE, false), ST_SORT_AZ);
	CHECK_EQ(st_sort_next(ST_SORT_AZ, false), ST_SORT_SIZE);
	CHECK_EQ(st_sort_next((st_sort)7, true), ST_SORT_SIZE);
}

/* The cursor's row in a list made again: by what names it on the card, not
 * by its place in the list it came from */
static void cursor_keeps_its_row(void)
{
	struct { int other; st_key key; } a[4], b[3];
	int n = (int)(sizeof b / sizeof b[0]);

	printf("a list made again under the cursor\n");
	a[0].key = st_key_of(1, "Zelda.gba");
	a[1].key = st_key_of(1, "Metroid.gba");
	a[2].key = st_key_of(1, "Advance Wars.gba");
	a[3].key = st_key_of(2, NULL);
	/* Metroid deleted, and the two others in the other order */
	b[0].key = st_key_of(1, "Advance Wars.gba");
	b[1].key = st_key_of(1, "Zelda.gba");
	b[2].key = st_key_of(2, NULL);
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[0].key, 0), 1);
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[2].key, 2), 0);
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[3].key, 3), 2);
	/* Its own row gone: its place, inside the list */
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[1].key, 1), 1);
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[1].key, 9), 2);
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], 0, a[1].key, 1), 0);
	/* One name in two folders, or of two kinds, is two rows */
	CHECK(st_key_of(1, "A/x").id != st_key_of(1, "B/x").id);
	b[0].key = st_key_of(3, "Zelda.gba");
	CHECK_EQ(st_key_at(&b[0].key, sizeof b[0], n, a[0].key, 0), 1);
}

/* The second card's system by its folder on the card */
static const st_sys *sys2_of(const st_card *c, const char *folder)
{
	int i;

	for (i = 0; i < c->nsys; i++)
		if (!strcmp(c->sys[i].folder, folder)) return &c->sys[i];
	return NULL;
}

static void second_card(void)
{
	static const char *const D2[] = {
		"card2", "card2/roms", "card2/roms/psx", "card2/roms/psx/.media", "card2/roms/gba", "card2/Music",
		"card2/bios", "Roms/PlayStation", "Saves", ".userdata/shared/.zyperos",
		".userdata/shared/.zyperos/PlayStation", NULL,
	};
	systems_cfg cfg;
	st2_paths p2;
	st_card c;
	const st_sys *psx, *gba;
	char mount[600], cache[1200], other[1200], sys_cache[1200];
	struct stat before, after;
	unsigned long long copy;
	int i, n;

	printf("the second card: its systems where the library reads them, measured into its own cache\n");
	if (!cfg_load_systems("config/systems.cfg", &cfg)) { CHECK(!"config/systems.cfg reads"); return; }
	/* The system card has Both Game too, with its save and its state */
	put("Roms/PlayStation/Both Game.chd", 70000);
	put("Saves/Both Game.srm", 8192);
	put(".userdata/shared/.zyperos/PlayStation/Both Game.chd.auto.state", 30000);
	/* A card from ROCKNIX: roms/psx and roms/gba, art in .media beside the
	 * games, Music, and a BIOS folder no system reads */
	put("card2/roms/psx/Both Game.chd", 70000);
	put("card2/roms/psx/Only Here.chd", 120000);
	put("card2/roms/psx/.media/Both Game.png", 20000);
	put("card2/roms/psx/.media/Only Here.png", 25000);
	put("card2/roms/gba/Pocket.gba", 40000);
	put("card2/Music/song.mp3", 30000);
	put("card2/bios/scph5501.bin", 50000);
	for (i = 0; D2[i]; i++) age(D2[i], 3600);
	snprintf(mount, sizeof mount, "%s/card2", root);
	p2 = (st2_paths){ mount, "1A2B-3C4D", shared, root, roms, false };
	snprintf(sys_cache, sizeof sys_cache, "%s/storage.cache", shared);
	CHECK(stat(sys_cache, &before) == 0);

	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	CHECK(c.measured);
	CHECK(st2_listed() > 0);
	psx = sys2_of(&c, "roms/psx");
	gba = sys2_of(&c, "roms/gba");
	CHECK(psx && gba);
	if (psx) {
		CHECK(!strcmp(psx->system, "PlayStation"));
		CHECK_EQ(psx->count, 2);
		CHECK_EQ(psx->games, on("card2/roms/psx/Both Game.chd") + on("card2/roms/psx/Only Here.chd"));
		CHECK_EQ(psx->covers, on("card2/roms/psx/.media/Both Game.png") + on("card2/roms/psx/.media/Only Here.png"));
		CHECK_EQ(psx->states + psx->saves, 0);
	}
	if (gba) {
		CHECK(!strcmp(gba->system, "Game Boy Advance"));
		CHECK_EQ(gba->count, 1);
		CHECK_EQ(gba->games, on("card2/roms/gba/Pocket.gba"));
	}
	CHECK_EQ(c.nsys, 2);
	CHECK_EQ(c.music, on("card2/Music/song.mp3"));
	CHECK_EQ(c.nmusic, 1);
	CHECK_EQ(c.cat[STC_SAVES] + c.cat[STC_ZYPEROS], 0);
	copy = on("card2/roms/psx/Both Game.chd") + on("card2/roms/psx/.media/Both Game.png");
	CHECK_EQ(c.both_games, 1);
	CHECK_EQ(c.both, copy);
	snprintf(cache, sizeof cache, "%s/storage-1A2B-3C4D.cache", shared);
	CHECK(access(cache, R_OK) == 0);
	CHECK(stat(sys_cache, &after) == 0 && after.st_mtime == before.st_mtime && after.st_size == before.st_size);

	printf("a second look at it reads its cache and lists no folder again\n");
	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	CHECK(c.measured);
	CHECK_EQ(st2_listed(), 0);
	CHECK(sys2_of(&c, "roms/psx") && sys2_of(&c, "roms/psx")->games ==
	      on("card2/roms/psx/Both Game.chd") + on("card2/roms/psx/Only Here.chd"));
	CHECK_EQ(c.both, copy);

	printf("another card in the slot has its own cache, and never this one's\n");
	p2.serial = "5E6F-7A8B";
	st2_measure_now(&p2, &cfg, true);
	CHECK(st2_listed() > 0);
	snprintf(other, sizeof other, "%s/storage-5E6F-7A8B.cache", shared);
	CHECK(access(other, R_OK) == 0);
	p2.serial = "1A2B-3C4D";
	{
		char name[64];

		CHECK(st2_cache_name("1A2B-3C4D", name, sizeof name) && !strcmp(name, "storage-1A2B-3C4D.cache"));
		CHECK(st2_cache_name("../x/1A", name, sizeof name) && !strcmp(name, "storage-x1A.cache"));
		CHECK(!st2_cache_name("../", name, sizeof name));
	}

	printf("Games on Both Cards deletes the second card's copy and its art, and nothing else\n");
	CHECK_EQ(st2_delete_both(&p2, &cfg, &n), copy);
	CHECK_EQ(n, 1);
	CHECK(!there("card2/roms/psx/Both Game.chd"));
	CHECK(!there("card2/roms/psx/.media/Both Game.png"));
	CHECK(there("card2/roms/psx/Only Here.chd"));
	CHECK(there("card2/roms/psx/.media/Only Here.png"));
	CHECK(there("card2/roms/gba/Pocket.gba"));
	CHECK(there("Roms/PlayStation/Both Game.chd"));
	CHECK(there("Saves/Both Game.srm"));
	CHECK(there(".userdata/shared/.zyperos/PlayStation/Both Game.chd.auto.state"));
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	CHECK_EQ(c.both_games, 0);
	CHECK_EQ(c.both, 0);
	CHECK(sys2_of(&c, "roms/psx") && sys2_of(&c, "roms/psx")->count == 1);
	st2_reset();
}

/* tools/card2io-eio.c: the folders under the mount that give EIO */
extern const char *const *card2io_eio;

/* A damaged second card: Cannot Be Read's folders, from card2lib's list */
static void second_card_unread(void)
{
	static const char *const GBA[] = { "roms/gba", NULL };
	systems_cfg cfg;
	st2_paths p2;
	st_card c;
	char mount[600], cache[1200], *text;
	FILE *f;
	long len;

	printf("a damaged second card: its folder that gives EIO cannot be read, and no system's row\n");
	if (!cfg_load_systems("config/systems.cfg", &cfg)) { CHECK(!"config/systems.cfg reads"); return; }
	put("card2e/roms/psx/Readable.chd", 40000);
	put("card2e/roms/gba/Behind EIO.gba", 30000);
	snprintf(mount, sizeof mount, "%s/card2e", root);
	p2 = (st2_paths){ mount, "7777-8888", shared, root, roms, false };
	/* the mount the launcher names at its start (main.c), here this one */
	card2io_mount(mount);
	card2io_eio = GBA;
	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	printf("  %d systems, %d folders cannot be read (%s)\n", c.nsys, c.unread_n, c.unread_n ? c.unread[0] : "");
	CHECK(c.measured);
	CHECK_EQ(c.nsys, 1);
	CHECK(sys2_of(&c, "roms/psx") != NULL);
	CHECK(sys2_of(&c, "roms/gba") == NULL);
	CHECK_EQ(c.unread_n, 1);
	CHECK(c.unread_n == 1 && !strcmp(c.unread[0], "gba"));
	/* its cache holds them, for the page before the next walk */
	snprintf(cache, sizeof cache, "%s/storage-7777-8888.cache", shared);
	text = NULL;
	if ((f = fopen(cache, "r"))) {
		fseek(f, 0, SEEK_END);
		len = ftell(f);
		rewind(f);
		if (len > 0 && (text = calloc(1, (size_t)len + 1)) && fread(text, 1, (size_t)len, f) != (size_t)len) {
			free(text);
			text = NULL;
		}
		fclose(f);
	}
	CHECK(text && strstr(text, "\nX 1\n") && strstr(text, "\nZ\tgba\n"));
	free(text);
	/* read from the cache alone, the walk not run: the same */
	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	CHECK(c.unread_n == 1 && !strcmp(c.unread[0], "gba"));
	/* repaired: it reads again, its system's row back, nothing unread */
	card2io_eio = NULL;
	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	printf("  read again: %d systems, %d folders cannot be read\n", c.nsys, c.unread_n);
	CHECK_EQ(c.unread_n, 0);
	CHECK_EQ(c.nsys, 2);
	CHECK(sys2_of(&c, "roms/gba") && sys2_of(&c, "roms/gba")->games == on("card2e/roms/gba/Behind EIO.gba"));
	card2io_mount(NULL);
	st2_reset();
}

/* `rel` under the check's root as a link to `target` (absolute) */
static void put_link(const char *target, const char *rel)
{
	char p[1200];

	put(rel, 0);
	snprintf(p, sizeof p, "%s/%s", root, rel);
	unlink(p);
	CHECK(symlink(target, p) == 0);
}

/* The second card's links: the walk and Games on Both Cards held to the
 * card's own files */
static void second_card_links(void)
{
	systems_cfg cfg;
	st2_paths p2;
	st_card c;
	char mount[600], sysdir[600], path[1200], other[1200];
	struct stat a, b;
	int n, i;

	printf("a second card with links to the system card: nothing of it counted or deleted\n");
	if (!cfg_load_systems("config/systems.cfg", &cfg)) { CHECK(!"config/systems.cfg reads"); return; }
	/* The system card holds the only copy of a game, and its art */
	put("Roms/PlayStation/Only Copy.chd", 90000);
	put("Roms/PlayStation/.media/Only Copy.png", 12000);
	snprintf(sysdir, sizeof sysdir, "%s/Roms", root);

	/* 1. its games root a link to the system card's Roms; 2. its games root
	 * its own, with PlayStation (ZyperOS's name) and psx (EmulationStation's)
	 * links to the system card's Roms/PlayStation */
	put_link(sysdir, "card2l/roms");
	snprintf(path, sizeof path, "%s/Roms/PlayStation", root);
	put_link(path, "card2m/roms/PlayStation");
	put_link(path, "card2m/roms/psx");
	for (i = 0; i < 2; i++) {
		const char *card = i ? "card2m" : "card2l";

		snprintf(mount, sizeof mount, "%s/%s", root, card);
		p2 = (st2_paths){ mount, i ? "1111-2222" : "3333-4444", shared, root, roms, false };
		st2_reset();
		st2_measure_now(&p2, &cfg, true);
		st2_snapshot(&c);
		printf("  %s: %d systems, %d games on both cards\n", i ? "a system's folder a link" : "its games root a link",
		       c.nsys, c.both_games);
		CHECK_EQ(c.nsys, 0);
		CHECK_EQ(c.both_games, 0);
		CHECK_EQ(c.both, 0);
		CHECK_EQ(st2_delete_both(&p2, &cfg, &n), 0);
		CHECK_EQ(n, 0);
		CHECK(there("Roms/PlayStation/Only Copy.chd"));
		CHECK(there("Roms/PlayStation/.media/Only Copy.png"));
		CHECK(there("Roms/PlayStation/Both Game.chd"));
	}

	/* 3. a folder of its own: a real copy of a game the system card has
	 * (Twin), a link to the system card's only copy, the system card's file
	 * itself under a second name (a hard link), and a FIFO named as a game
	 * the system card has: only Twin is the card's to count and delete */
	put("Roms/PlayStation/Twin.chd", 60000);
	put("card2f/roms/psx/Twin.chd", 60000);
	put("Roms/PlayStation/Hard.chd", 70000);
	put("Roms/PlayStation/Pipe.chd", 50000);
	snprintf(path, sizeof path, "%s/Roms/PlayStation/Only Copy.chd", root);
	put_link(path, "card2f/roms/psx/Only Copy.chd");
	snprintf(path, sizeof path, "%s/Roms/PlayStation/Hard.chd", root);
	snprintf(other, sizeof other, "%s/card2f/roms/psx/Hard.chd", root);
	CHECK(link(path, other) == 0);
	snprintf(other, sizeof other, "%s/card2f/roms/psx/Pipe.chd", root);
	CHECK(mkfifo(other, 0644) == 0);
	snprintf(mount, sizeof mount, "%s/card2f", root);
	p2 = (st2_paths){ mount, "5555-6666", shared, root, roms, false };
	st2_reset();
	st2_measure_now(&p2, &cfg, true);
	st2_snapshot(&c);
	printf("  a folder of its own with a link, a hard link and a FIFO: %d games on both cards\n", c.both_games);
	CHECK_EQ(c.both_games, 1);
	CHECK_EQ(c.both, on("card2f/roms/psx/Twin.chd"));
	CHECK_EQ(st2_delete_both(&p2, &cfg, &n), on("Roms/PlayStation/Twin.chd"));
	CHECK_EQ(n, 1);
	CHECK(!there("card2f/roms/psx/Twin.chd"));
	CHECK(there("Roms/PlayStation/Twin.chd"));
	CHECK(there("Roms/PlayStation/Only Copy.chd"));
	CHECK(there("Roms/PlayStation/Hard.chd"));
	CHECK(there("card2f/roms/psx/Hard.chd"));
	CHECK(there("card2f/roms/psx/Pipe.chd"));
	CHECK(there("Roms/PlayStation/Pipe.chd"));
	snprintf(path, sizeof path, "%s/Roms/PlayStation/Hard.chd", root);
	snprintf(other, sizeof other, "%s/card2f/roms/psx/Hard.chd", root);
	CHECK(stat(path, &a) == 0 && stat(other, &b) == 0 && a.st_ino == b.st_ino);
	st2_reset();
}

/* A shelf of several folders (src/library.h, "The folders of one shelf") */
static void one_shelf_folders(void)
{
	st_paths p = paths();
	st_systems s = { .folders = { SYS_GB, "cps1", "cps2" }, .system = { NULL, NULL, "cps1" }, .n = 3 };
	st_game_in g[] = {
		{ .folder = SYS_GB, .tag = "GB", .core = "mgba", .exts = "gb,gbc,zip", .file = "Tetris.gb", .name = "Tetris" },
		{ .folder = "cps1", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "sf2.zip", .name = "sf2" },
		{ .folder = "cps2", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "ssf2t.zip", .name = "ssf2t" },
	};
	static const char *const MINE[] = {
		"Roms/cps1", "Roms/cps1/.media", "Roms/cps2", "Roms/cps2/.media",
		".userdata/shared/.zyperos/cps1", ".userdata/shared/.zyperos/cps2",
		/* and the media pages', which the parts before this wrote in */
		"Music/.media", "Music/Artist", "Videos/Series", "Audiobooks/Author", "Menu Music",
	};
	const long old = 2L * 365 * 24 * 3600;
	unsigned long long games_without, art_without;
	st_card c;
	const st_sys *arc;
	st_game_size z;
	int files, games_n;

	printf("a system's games in two folders are one system's:\n");
	put("Roms/cps1/sf2.zip", 70000);
	put("Roms/cps1/.media/sf2.png", 9000);
	put("Roms/cps2/ssf2t.zip", 150000);
	put("Roms/cps2/.media/ssf2t.png", 13000);
	put("Roms/cps2/.media/ssf2t.mp4", 300000);
	put("Roms/cps2/.media/gone.png", 21000);
	put("Saves/ssf2t.srm", 9000);
	put(".userdata/shared/.zyperos/cps1/sf2.zip.auto.state", 40000);
	put(".userdata/shared/.zyperos/cps2/ssf2t.zip.auto.state", 60000);
	put(".userdata/shared/.zyperos/cps2/gone.zip.auto.state", 80000);
	age(".userdata/shared/.zyperos/cps2/gone.zip.auto.state", old);
	settle(3600);
	for (int i = 0; i < (int)(sizeof MINE / sizeof MINE[0]); i++) age(MINE[i], 3600);

	/* told of cps1 alone, cps2's games and art are Other's: what the page
	 * said before */
	s.n = 2;
	st_reset();
	st_measure_now(&p, &s, g, 2, (long)time(NULL), false);
	st_snapshot(&c);
	games_without = c.cat[STC_GAMES];
	art_without = c.cat[STC_ART];
	CHECK(sys_of(&c, "cps1") && sys_of(&c, "cps1")->games == on("Roms/cps1/sf2.zip"));

	s.n = 3;
	for (int start = 0; start < 2; start++) {
		st_reset();
		st_measure_now(&p, &s, g, 3, (long)time(NULL), true);
		st_snapshot(&c);
		CHECK_EQ(c.nsys, 2);
		CHECK(!sys_of(&c, "cps2"));
		arc = sys_of(&c, "cps1");
		CHECK(arc != NULL);
		if (!arc) return;
		CHECK_EQ(arc->games, on("Roms/cps1/sf2.zip") + on("Roms/cps2/ssf2t.zip"));
		CHECK_EQ(arc->covers, on("Roms/cps1/.media/sf2.png") + on("Roms/cps2/.media/ssf2t.png") +
		                      on("Roms/cps2/.media/gone.png"));
		CHECK_EQ(arc->snaps, on("Roms/cps2/.media/ssf2t.mp4"));
		CHECK_EQ(arc->saves, on("Saves/ssf2t.srm"));
		CHECK_EQ(arc->states, on(".userdata/shared/.zyperos/cps1/sf2.zip.auto.state") +
		                      on(".userdata/shared/.zyperos/cps2/ssf2t.zip.auto.state") +
		                      on(".userdata/shared/.zyperos/cps2/gone.zip.auto.state"));
		CHECK_EQ(arc->unused_art, on("Roms/cps2/.media/gone.png"));
		CHECK_EQ(arc->old_states, on(".userdata/shared/.zyperos/cps2/gone.zip.auto.state"));
		CHECK_EQ(arc->games_sized, 2);
		/* a second start says the same from its cache */
		if (start) CHECK_EQ(st_listed(), 0);
	}
	/* No byte of cps2 is Other's: Games and Art have them, to the byte.
	 * Not asked of Other itself, which is the rest of the disk's: a host's
	 * moves with everything that writes to it between two walks. */
	CHECK_EQ(c.cat[STC_GAMES], games_without + on("Roms/cps2/ssf2t.zip"));
	CHECK_EQ(c.cat[STC_ART], art_without + on("Roms/cps2/.media/ssf2t.png") +
	                         on("Roms/cps2/.media/ssf2t.mp4") + on("Roms/cps2/.media/gone.png"));
	CHECK(st_game("cps2", "ssf2t.zip", &z) && z.games == on("Roms/cps2/ssf2t.zip") &&
	      z.saves == on("Saves/ssf2t.srm"));

	CHECK(st_delete_unused_art(&p, &s, g, 3, &files) > 0 && files == 1);
	CHECK(!there("Roms/cps2/.media/gone.png") && there("Roms/cps2/.media/ssf2t.png") &&
	      there("Roms/cps1/.media/sf2.png"));
	CHECK(st_delete_old_states(&p, &s, g, 3, (long)time(NULL), &games_n) > 0 && games_n == 1);
	CHECK(!there(".userdata/shared/.zyperos/cps2/gone.zip.auto.state") &&
	      there(".userdata/shared/.zyperos/cps2/ssf2t.zip.auto.state"));
	st_reset();
}

/* A game two folders of one shelf have under the same launch path is listed
 * from one of them, cps1 here. The other's file is on the card all the same,
 * and so the cover and the video beside it are a game's: not unused, and not
 * Delete Unused Art's. */
static void one_game_two_folders(void)
{
	st_paths p = paths();
	st_systems s = { .folders = { SYS_GB, "cps1", "cps2" }, .system = { NULL, NULL, "cps1" }, .n = 3 };
	st_game_in g[] = {
		{ .folder = SYS_GB, .tag = "GB", .core = "mgba", .exts = "gb,gbc,zip", .file = "Tetris.gb", .name = "Tetris" },
		{ .folder = "cps1", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "sf2.zip", .name = "sf2" },
		{ .folder = "cps1", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "old/pang.zip", .name = "pang", .dir = 3 },
		{ .folder = "cps1", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "ffight.zip", .name = "ffight" },
		{ .folder = "cps1", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "Beat/dino.zip", .name = "dino", .dir = 4 },
		{ .folder = "cps2", .tag = "ARCADE", .core = "fbneo", .exts = "zip,7z", .file = "ssf2t.zip", .name = "ssf2t" },
	};
	static const char *const ART[] = {
		"Roms/cps2/.media/SF2.png", "Roms/cps2/.media/SF2.mp4", "Roms/cps2/.media/.before/SF2.png",
		"Roms/cps2/.media/pang.png", "Roms/cps1/.media/sf2.png", "Roms/cps2/.media/ssf2t.png",
		"Roms/cps2/.media/Dino.png",
	};
	static const char *const MINE[] = {
		"Roms/cps1", "Roms/cps1/old", "Roms/cps1/.media", "Roms/cps2", "Roms/cps2/old", "Roms/cps2/.media",
		"Roms/cps2/.media/.before", "Roms/cps1/Beat", "Roms/cps2/BEAT",
	};
	const int n = (int)(sizeof g / sizeof g[0]);
	st_card c;
	const st_sys *arc;
	char path[1200], away[1200];
	int files;

	printf("a game two of its system's folders have: the copy not listed keeps its art:\n");
	put("Roms/cps1/sf2.zip", 70000);
	put("Roms/cps1/old/pang.zip", 50000);
	put("Roms/cps1/ffight.zip", 50000);
	put("Roms/cps2/SF2.zip", 70000);           /* cps1's too, in capitals */
	put("Roms/cps2/old/pang.zip", 50000);      /* and one in a folder of games */
	put("Roms/cps1/Beat/dino.zip", 50000);
	put("Roms/cps2/BEAT/Dino.zip", 50000);     /* and one whose folder is in capitals too */
	put("Roms/cps2/ssf2t.zip", 150000);
	for (int i = 0; i < (int)(sizeof ART / sizeof ART[0]); i++) put(ART[i], 13000 + 1000 * (size_t)i);
	put("Roms/cps2/.media/ffight.png", 21000); /* cps1's game alone: cps2 has no such file */
	put("Roms/cps2/.media/gone.png", 22000);
	settle(3600);
	for (int i = 0; i < (int)(sizeof MINE / sizeof MINE[0]); i++) age(MINE[i], 5400);

	for (int start = 0; start < 2; start++) {
		st_reset();
		st_measure_now(&p, &s, g, n, (long)time(NULL), start == 0);
		st_snapshot(&c);
		arc = sys_of(&c, "cps1");
		CHECK(arc != NULL);
		if (!arc) return;
		CHECK_EQ(arc->unused_art, on("Roms/cps2/.media/gone.png") + on("Roms/cps2/.media/ffight.png"));
		CHECK_EQ(arc->unused_covers, 2);
		CHECK_EQ(arc->unused_snaps, 0);
	}

	/* cps2 cannot be listed, as a damaged card's folder: which games it has
	 * is not known, so none of its art is deleted, nor called unused when
	 * .media has changed since the last count, and it is counted again once
	 * the folder reads (root reads any folder) */
	snprintf(path, sizeof path, "%s/Roms/cps2", root);
	if (geteuid()) {
		CHECK(chmod(path, 0300) == 0);
		CHECK(st_delete_unused_art(&p, &s, g, n, &files) == 0 && files == 0);
		CHECK(there("Roms/cps2/.media/gone.png"));
		age("Roms/cps2/.media", 5000);
		for (int reads = 0; reads < 2; reads++) {
			st_measure_now(&p, &s, g, n, (long)time(NULL), false);
			st_snapshot(&c);
			arc = sys_of(&c, "cps1");
			CHECK(arc && arc->unused_covers == (reads ? 2 : 0));
			CHECK(chmod(path, 0755) == 0);
		}
	} else {
		printf("skipped: a folder that cannot be listed, root reads any\n");
	}
	CHECK(st_delete_unused_art(&p, &s, g, n, &files) > 0 && files == 2);
	CHECK(!there("Roms/cps2/.media/gone.png") && !there("Roms/cps2/.media/ffight.png"));
	for (int i = 0; i < (int)(sizeof ART / sizeof ART[0]); i++) CHECK(there(ART[i]));

	/* The copy itself taken out, with no change to the shelf, to .media nor
	 * to the folder's top: its art is no game's now */
	for (int i = 0; i < (int)(sizeof MINE / sizeof MINE[0]); i++) age(MINE[i], 3600);
	st_measure_now(&p, &s, g, n, (long)time(NULL), false);
	snprintf(path, sizeof path, "%s/Roms/cps2/old/pang.zip", root);
	snprintf(away, sizeof away, "%s/pang.away", root);
	CHECK(rename(path, away) == 0);
	age("Roms/cps2/old", 1800);
	st_measure_now(&p, &s, g, n, (long)time(NULL), false);
	st_snapshot(&c);
	arc = sys_of(&c, "cps1");
	CHECK(arc != NULL);
	if (arc) CHECK_EQ(arc->unused_art, on("Roms/cps2/.media/pang.png"));
	CHECK(st_delete_unused_art(&p, &s, g, n, &files) > 0 && files == 1 && !there("Roms/cps2/.media/pang.png"));
	st_reset();
}

int main(void)
{
	st_card c;
	FILE *f;
	char p[1200];
	unsigned long long art, old, given;
	int files, gone_games;
	bool video = false;

	setvbuf(stdout, NULL, _IONBF, 0);
	if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	g_t0 = time(NULL);
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(shared, sizeof shared, "%s/.userdata/shared", root);
	snprintf(zyp, sizeof zyp, "%s/ZyperOS", root);
	card();
	settle(3600);
	games(false);

	printf("names a size as cards are sold, and knows a cover's and a snap's suffixes\n");
	CHECK_EQ(st_nominal(127900000000ull), 128000000000ull);
	CHECK_EQ(st_nominal(124000000000ull), 128000000000ull);
	CHECK_EQ(st_nominal(100000000000ull), 100000000000ull);
	CHECK_EQ(st_nominal(31900000000ull), 32000000000ull);
	CHECK_EQ(st_nominal(998000000000ull), 1000000000000ull);
	CHECK_EQ(st_media_suffix("Tetris.png", &video), 4);
	CHECK(!video);
	CHECK_EQ(st_media_suffix("Tetris.mp4.part", &video), 9);
	CHECK(video);
	CHECK_EQ(st_media_suffix("Tetris.png.sgdb", NULL), 9);
	CHECK_EQ(st_media_suffix("Tetris.png.sgdb.part", NULL), 14);
	CHECK_EQ(st_media_suffix("Tetris.png.new", &video), 8);
	CHECK(!video);
	CHECK_EQ(st_media_suffix("Tetris.png.new.part", NULL), 13);
	CHECK_EQ(st_media_suffix("notes.txt", NULL), 0);
	CHECK_EQ(st_media_suffix(".png", NULL), 0);

	measure_now(true);
	numbers("the first walk counts every part from the card's own files");
	CHECK(st_listed() > 0);
	snprintf(p, sizeof p, "%s/storage.cache", shared);
	CHECK(access(p, R_OK) == 0);

	/* A second start: the cache, and no folder listed again */
	st_reset();
	measure_now(true);
	numbers("a second start reads the cache and says the same");
	if (st_listed() != 0) printf("  (it listed %d folders)\n", st_listed());
	CHECK_EQ(st_listed(), 0);

	/* A game added: its folder alone listed again, and the game sized */
	printf("a game added lists its own folder again and nothing else\n");
	put("Roms/Game Boy/Zelda.gb", 65536);
	settle(3600);
	age("Roms/Game Boy", 1800);
	games(true);
	measure_now(true);
	CHECK_EQ(st_listed(), 1);
	st_snapshot(&c);
	CHECK(sys_of(&c, SYS_GB) && sys_of(&c, SYS_GB)->games ==
	      on("Roms/Game Boy/Tetris.gb") + on("Roms/Game Boy/Zelda.gb") + on("Roms/Game Boy/.cheevos/Tetris.set"));
	{
		st_game_size z;

		CHECK(st_game(SYS_GB, "Zelda.gb", &z) && z.games == on("Roms/Game Boy/Zelda.gb"));
	}

	/* The same walk on its thread, as the page starts it: it ends on its own,
	 * says the same, and a stop asked of it mid-walk returns at once and
	 * leaves a cache the next start still reads */
	printf("the walk on its thread says the same, and stops when asked\n");
	{
		st_paths pp = paths();
		st_systems s = systems();
		int waited;

		st_reset();
		st_refresh(&pp, &s, GAMES, ngames, (long)time(NULL));
		for (waited = 0; waited < 1000; waited++) {
			st_snapshot(&c);
			if (c.measured && !c.walking) break;
			usleep(10000);
		}
		CHECK(c.measured && !c.walking);
		st_stop();
		st_snapshot(&c);
		CHECK(sys_of(&c, SYS_GB) && sys_of(&c, SYS_GB)->games ==
		      on("Roms/Game Boy/Tetris.gb") + on("Roms/Game Boy/Zelda.gb") + on("Roms/Game Boy/.cheevos/Tetris.set"));
		st_reset();
		st_refresh(&pp, &s, GAMES, ngames, (long)time(NULL));
		st_stop();
		st_stop();      /* and a second stop is nothing */
		st_reset();
		measure_now(true);
		st_snapshot(&c);
		CHECK(c.measured);
	}

	/* A cache it cannot read is measured again, not believed */
	printf("a cache it cannot read is measured again, never believed\n");
	if ((f = fopen(p, "w"))) { fputs("zyperos-storage 1\nD nonsense\n", f); fclose(f); }
	st_reset();
	games(false);
	{
		char z[1200];

		snprintf(z, sizeof z, "%s/Roms/Game Boy/Zelda.gb", root);
		unlink(z);
	}
	settle(3600);
	measure_now(true);
	CHECK(st_listed() > 0);
	numbers("and the numbers are the card's again");

	/* The recommendations' work: exactly their files */
	printf("Unused Art deletes the gone game's cover and snap, and nothing beside them\n");
	{
		st_paths pp = paths();
		st_systems s = systems();

		art = on("Roms/Game Boy/.media/Old Game.png") + on("Roms/Game Boy/.media/Old Game.mp4") +
		      on("Roms/Game Boy/.media/.before/Old Game.png");
		given = st_delete_unused_art(&pp, &s, GAMES, ngames, &files);
		CHECK_EQ(given, art);
		CHECK_EQ(files, 3);
		CHECK(!there("Roms/Game Boy/.media/.before/Old Game.png"));
		CHECK(there("Roms/Game Boy/.media/.before/Tetris.png"));
		CHECK(!there("Roms/Game Boy/.media/Old Game.png"));
		CHECK(!there("Roms/Game Boy/.media/Old Game.mp4"));
		CHECK(there("Roms/Game Boy/.media/Tetris.png"));
		CHECK(there("Roms/Game Boy/.media/Tetris.mp4"));
		CHECK(there("Roms/Game Boy/.media/._Tetris.png"));

		printf("a cover of no game that may share its data with a kept file is moved aside, not deleted\n");
		{
			struct timeval t[2] = { { 1000, 0 }, { 1000, 0 } };
			char a[600], b[600];

			put("Roms/Game Boy/.media/Pair.png.new", 4096);
			put("Roms/Game Boy/.media/.Pair.png.new.zyperos-kept", 4096);
			snprintf(a, sizeof a, "%s/Roms/Game Boy/.media/Pair.png.new", root);
			snprintf(b, sizeof b, "%s/Roms/Game Boy/.media/.Pair.png.new.zyperos-kept", root);
			CHECK(!utimes(a, t) && !utimes(b, t));
			st_delete_unused_art(&pp, &s, GAMES, ngames, &files);
			CHECK(!there("Roms/Game Boy/.media/Pair.png.new") && there("Roms/Game Boy/.media/.Pair.png.new.zyperos-kept"));
			CHECK(there("Roms/Game Boy/.media/.Pair.png.new.zyperos-kept2"));
			CHECK(!unlink(b));
			snprintf(b, sizeof b, "%s/Roms/Game Boy/.media/.Pair.png.new.zyperos-kept2", root);
			unlink(b);
		}

		printf("Old Save States deletes the gone game's states, never today's, never a save\n");
		old = on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state") +
		      on(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp");
		given = st_delete_old_states(&pp, &s, GAMES, ngames, (long)time(NULL), &gone_games);
		CHECK_EQ(given, old);
		CHECK_EQ(gone_games, 1);
		CHECK(!there(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.state"));
		CHECK(!there(".userdata/shared/.zyperos/Game Boy/Gone.gb.auto.bmp"));
		CHECK(there(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.state"));
		CHECK(there("Saves/Tetris.srm"));

		/* A game played this year keeps its old states */
		printf("states older than a year stay when their game was played this year\n");
		put(".userdata/shared/.zyperos/Game Boy/Tetris.gb.2.state", 50000);
		age(".userdata/shared/.zyperos/Game Boy/Tetris.gb.2.state", 2L * 365 * 24 * 3600);
		age(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.state", 2L * 365 * 24 * 3600);
		age(".userdata/shared/.zyperos/Game Boy/Tetris.gb.1.bmp", 2L * 365 * 24 * 3600);
		age(".userdata/shared/.zyperos/Game Boy/Tetris.gb.undo.state", 2L * 365 * 24 * 3600);
		GAMES[0].last_played = (long)time(NULL) - 30L * 24 * 3600;
		given = st_delete_old_states(&pp, &s, GAMES, ngames, (long)time(NULL), &gone_games);
		CHECK_EQ(given, 0);
		CHECK(there(".userdata/shared/.zyperos/Game Boy/Tetris.gb.2.state"));
		/* ...and go once it has not been */
		GAMES[0].last_played = (long)time(NULL) - 400L * 24 * 3600;
		given = st_delete_old_states(&pp, &s, GAMES, ngames, (long)time(NULL), &gone_games);
		CHECK(given > 0);
		CHECK(!there(".userdata/shared/.zyperos/Game Boy/Tetris.gb.2.state"));
		CHECK(!there(".userdata/shared/.zyperos/Game Boy/Tetris.gb.undo.state"));
		CHECK(there("Saves/Tetris.srm"));
	}

	printf("a port folder whose script is gone is deleted whole; a port's own and PortMaster's never\n");
	{
		st_paths pp = paths();
		st_systems s = systems();
		unsigned long long want = on("Roms/Ports/gtavc/port.json") + on("Roms/Ports/gtavc/data.img");

		games(false);
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "gtavc"), want);
		CHECK(!there("Roms/Ports/gtavc"));
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "PortMaster"), 0);
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "PortMaster."), 0);
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "portmaster"), 0);
		CHECK(there("Roms/Ports/PortMaster/libs/mono.squashfs"));
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "stardewvalley"), 0);
		CHECK(there("Roms/Ports/stardewvalley/gamedata/Stardew Valley.dll"));
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "celeste"), 0);
		CHECK_EQ(st_delete_port_folder(&pp, &s, GAMES, ngames, "../Game Boy"), 0);
		CHECK(there("Roms/Game Boy/Tetris.gb"));
	}

	media_pages();
	orders();
	cursor_keeps_its_row();
	second_card();
	second_card_links();
	second_card_unread();
	one_shelf_folders();
	one_game_two_folders();

	{
		char cmd[1200];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) {
		printf("storage: %d FAILED\n", failures);
		return 1;
	}
	printf("ok: every part, every game and the bar are the card's own bytes; the cache lists only what moved\n"
	       "and is never believed when it cannot be read; the recommendations delete exactly their files;\n"
	       "the media pages' items come to their folders and delete only themselves; X's orders hold;\n"
	       "the second card is measured from its own tree into its own cache, and Games on Both Cards\n"
	       "takes only the second card's copies; a system's games in two folders are one row's\n");
	return 0;
}
