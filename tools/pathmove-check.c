/* SPDX-License-Identifier: GPL-3.0-only */
/* "This path is now that path" (src/pathmove.h) and MP4's files that
 * listen to it (src/mp4moved.h), on a card made here. An album straight in
 * Music/ goes under its artist, and the playlists, the favorites, the plays
 * and the queue kept for the next start name its songs where they are after
 * it, a computer's own lines and the other songs as they were. The power is
 * cut at each step in turn, and the next start leaves the folder and every
 * store on one side: all as before, or all as after. A listener that cannot
 * write and a card that refuses leave everything as before. A move the card
 * has already is said, said twice, and kept for the next start while a
 * listener cannot write, five starts at the most. Nothing is written over,
 * and a song that goes to another card keeps its line. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/mp4hand.h"
#include "../src/mp4moved.h"
#include "../src/mp4plays.h"
#include "../src/mp4resume.h"
#include "../src/pathmove.h"
#include "../src/playlist.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

#define FROM   "Music/Trompe Le Monde"
#define TO     "Music/Pixies/Trompe Le Monde"
#define COVER  "Music/.media/Trompe Le Monde.jpg"
#define COVER2 "Music/Pixies/.media/Trompe Le Monde.jpg"
#define S1     "01 Planet of Sound.mp3"
#define S2     "02 Alec Eiffel.mp3"
/* A folder whose name begins as the album's does, and is another */
#define NEAR   "Music/Trompe Le Monde 2/01 Other.mp3"
#define OTHER  "Music/Low Tide/First Light/01 First Light.mp3"

#define NOTE   ".zyperos/paths-moved"

/* A playlist as a computer's player wrote it: its own notes, a song of the
 * album with a note, a song on the computer's disk, and two other songs */
static const char ROAD[] =
	"#EXTM3U\n"
	"#PLAYLIST:Road\n"
	"#EXTINF:227,Pixies - Planet of Sound\n"
	"../Trompe Le Monde/" S1 "\n"
	"/Users/me/Music/elsewhere.mp3\n"
	"../Trompe Le Monde 2/01 Other.mp3\n"
	"../Low Tide/First Light/01 First Light.mp3\n";
static const char FAVS[]  = "#EXTM3U\n../Trompe Le Monde/" S2 "\n../Low Tide/First Light/01 First Light.mp3\n";
static const char QUIET[] = "#EXTM3U\n../Low Tide/First Light/01 First Light.mp3\n";

static void file(const char *card, const char *rel, const char *text)
{
	char path[1200], *slash;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", card, rel);
	for (slash = path + strlen(card) + 1; (slash = strchr(slash, '/')); slash++) {
		*slash = '\0';
		mkdir(path, 0755);
		*slash = '/';
	}
	if (!(f = fopen(path, "wb"))) { CHECK(0, "%s was not made", rel); return; }
	fputs(text, f);
	fclose(f);
}

static bool there(const char *card, const char *rel)
{
	char path[1200];

	snprintf(path, sizeof path, "%s/%s", card, rel);
	return access(path, F_OK) == 0;
}

/* The file's text, at most `n - 1` bytes of it; "" for none */
static const char *text(const char *card, const char *rel, char *out, size_t n)
{
	char path[1200];
	size_t got = 0;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", card, rel);
	if ((f = fopen(path, "rb"))) { got = fread(out, 1, n - 1, f); fclose(f); }
	out[got] = '\0';
	return out;
}

static void plays_file(const char *card, char *out, size_t n) { snprintf(out, n, "%s/Music/%s", card, MP_FILE); }

/* A card with the album straight in Music/ and every store naming its songs */
static void card_make(char *card, size_t n)
{
	char path[1200];
	mp_plays p = { 0 };
	mp4hand h;

	static char note[1200], kept[64];

	snprintf(card, n, "/tmp/zyperos-pathmove-XXXXXX");
	if (!mkdtemp(card)) { CHECK(0, "no folder for the card"); exit(1); }
	/* The card these listeners' files are on, and where the note is kept */
	snprintf(kept, sizeof kept, "%s", card);
	mp4moved_card(kept);
	pm_root(NULL);
	pm_root(kept);
	file(card, ".zyperos/here", "");
	snprintf(note, sizeof note, "%s/" NOTE, card);
	pm_note_at(note);
	file(card, FROM "/" S1, "one");
	file(card, FROM "/" S2, "two");
	file(card, NEAR, "near");
	file(card, OTHER, "other");
	file(card, COVER, "cover");
	file(card, PL_DIR "/Road.m3u8", ROAD);
	file(card, PL_DIR "/Favorites.m3u8", FAVS);
	file(card, PL_DIR "/Quiet.m3u8", QUIET);

	plays_file(card, path, sizeof path);
	mp_bump(&p, FROM "/" S1, 1000);
	mp_bump(&p, FROM "/" S1, 2000);
	mp_bump(&p, OTHER, 1500);
	mp_bump(&p, NEAR, 500);
	CHECK(mp_save(path, &p), "the plays were not written");
	mp_free(&p);

	memset(&h, 0, sizeof h);
	h.state = MH_PAUSED;
	h.speed = 1.0;
	h.n = 3;
	h.pos = 1;
	h.order = malloc(3 * sizeof *h.order);
	h.track = malloc(3 * sizeof *h.track);
	h.order[0] = 0; h.order[1] = 1; h.order[2] = 2;
	h.track[0] = strdup(OTHER);
	h.track[1] = strdup(FROM "/" S2);
	h.track[2] = strdup(NEAR);
	snprintf(h.root, sizeof h.root, "%s", card);
	snprintf(path, sizeof path, "%s/%s", card, MP4RESUME_LIST);
	CHECK(mp4hand_write(path, &h), "the queue kept for the next start was not written");
	mp4hand_free(&h);
}

static void card_drop(const char *card)
{
	char cmd[1300];

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
	if (system(cmd) != 0) fprintf(stderr, "note: %s was left\n", card);
}

/* Which side one store is on: 1 it names the album's songs at `TO`, 0 at
 * `FROM`, -1 neither or both. `what` names it in a failure. */
static int side(bool at_from, bool at_to, const char *what, const char *when)
{
	if (at_from != at_to) return at_to ? 1 : 0;
	CHECK(0, "%s: %s names the album's songs %s", when, what, at_from ? "in both places" : "in neither place");
	return -1;
}

/* The card's side: 1 the folder and every store after the move, 0 all
 * before it; -1 (and failures said) when they are not on one side, a song or
 * line that is not the album's changed, or the move is still written down. */
static int card_side(const char *card, const char *when)
{
	char path[1200], buf[4096];
	const int folder = side(there(card, FROM "/" S1), there(card, TO "/" S1), "the card", when);
	int got[5], i, all = folder;
	pl_list l = { 0 };
	mp_plays p = { 0 };
	mp4hand h;
	bool a = false, b = false;

	/* Road: its second line of a song is the album's; the rest as written */
	CHECK(pl_read(card, "Road", &l) && l.n == 3 && !l.part, "%s: Road has %d songs", when, l.n);
	got[0] = l.n == 3 ? side(!strcmp(l.songs[0], FROM "/" S1), !strcmp(l.songs[0], TO "/" S1), "Road", when) : -1;
	CHECK(l.n == 3 && !strcmp(l.songs[1], NEAR) && !strcmp(l.songs[2], OTHER), "%s: Road's other songs changed", when);
	pl_free(&l);
	text(card, PL_DIR "/Road.m3u8", buf, sizeof buf);
	CHECK(strstr(buf, "#PLAYLIST:Road\n#EXTINF:227,Pixies - Planet of Sound\n../") &&
	      strstr(buf, S1 "\n/Users/me/Music/elsewhere.mp3\n../Trompe Le Monde 2/01 Other.mp3\n"),
	      "%s: Road lost a line that is no song of the card:\n%s", when, buf);

	CHECK(pl_read(card, PL_FAVORITES, &l) && l.n == 2, "%s: the favorites have %d songs", when, l.n);
	got[1] = l.n == 2 ? side(!strcmp(l.songs[0], FROM "/" S2), !strcmp(l.songs[0], TO "/" S2), "the favorites", when) : -1;
	CHECK(l.n == 2 && !strcmp(l.songs[1], OTHER), "%s: the favorites' other song changed", when);
	pl_free(&l);

	CHECK(!strcmp(text(card, PL_DIR "/Quiet.m3u8", buf, sizeof buf), QUIET), "%s: a playlist with no song of the album changed", when);

	plays_file(card, path, sizeof path);
	CHECK(mp_load(path, &p) && p.n == 3, "%s: the plays have %d songs", when, p.n);
	for (i = 0; i < p.n; i++) {
		if (!strcmp(p.plays[i].song, FROM "/" S1)) a = true;
		if (!strcmp(p.plays[i].song, TO "/" S1)) b = true;
		if (!strcmp(p.plays[i].song, FROM "/" S1) || !strcmp(p.plays[i].song, TO "/" S1))
			CHECK(p.plays[i].count == 2 && p.plays[i].last == 2000, "%s: the song's plays are %d, last %lld", when,
			      p.plays[i].count, p.plays[i].last);
	}
	got[2] = side(a, b, "the plays", when);
	mp_free(&p);

	snprintf(path, sizeof path, "%s/%s", card, MP4RESUME_LIST);
	if (mp4hand_read(path, &h) && h.n == 3) {
		got[3] = side(!strcmp(h.track[1], FROM "/" S2), !strcmp(h.track[1], TO "/" S2), "the queue kept", when);
		CHECK(!strcmp(h.track[0], OTHER) && !strcmp(h.track[2], NEAR) && h.pos == 1 && h.state == MH_PAUSED,
		      "%s: the queue kept changed where it is not the album's", when);
	} else {
		CHECK(0, "%s: the queue kept for the next start is not read", when);
		got[3] = -1;
	}
	mp4hand_free(&h);

	got[4] = side(there(card, COVER), there(card, COVER2), "the cover", when);
	for (i = 0; i < 5; i++)
		if (got[i] != folder) {
			static const char *const NAME[] = { "Road", "the favorites", "the plays", "the queue kept", "the cover" };

			if (got[i] >= 0 && folder >= 0)
				CHECK(0, "%s: the folder is %s the move and %s is %s it", when, folder ? "after" : "before", NAME[i],
				      got[i] ? "after" : "before");
			all = -1;
		}
	CHECK(!there(card, NOTE), "%s: the move is still written down", when);
	CHECK(there(card, NEAR) && there(card, OTHER), "%s: another folder's song is gone", when);
	return all;
}

static bool card_rename(const char *card, const char *from, const char *to)
{
	char a[1200], b[1200];

	snprintf(a, sizeof a, "%s/%s", card, from);
	snprintf(b, sizeof b, "%s/%s", card, to);
	return rename(a, b) == 0;
}

static bool song_is(const char *card, const char *list, int i, const char *song)
{
	pl_list l = { 0 };
	bool is;

	pl_read(card, list, &l);
	is = i < l.n && !strcmp(l.songs[i], song);
	pl_free(&l);
	return is;
}

/* The album's move as a go: the folder, then its cover. `back` turns it
 * round. The paths are whole, in `buf`. */
static int album_go(const char *card, pm_pair go[2], char buf[4][1200], bool back)
{
	snprintf(buf[0], 1200, "%s/%s", card, back ? TO : FROM);
	snprintf(buf[1], 1200, "%s/%s", card, back ? FROM : TO);
	snprintf(buf[2], 1200, "%s/%s", card, back ? COVER2 : COVER);
	snprintf(buf[3], 1200, "%s/%s", card, back ? COVER : COVER2);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[2], buf[3] };
	return 2;
}

static int album_move(const char *card, bool back)
{
	char buf[4][1200];
	pm_pair go[2];

	return pm_move(go, album_go(card, go, buf, back));
}

/* The move, whole */
static void whole(void)
{
	char card[64];

	card_make(card, sizeof card);
	CHECK(card_side(card, "a card made") == 0, "the card made here is not all before the move");
	CHECK(pm_recover(), "a card with no move written down has one");
	CHECK(album_move(card, false) == 2, "the album was not moved");
	CHECK(card_side(card, "after the move") == 1, "the move left the card on two sides");
	CHECK(there(card, TO "/" S2) && !there(card, FROM), "the album's folder is not whole in its new place");
	/* Again: there is no such folder now, and nothing changes */
	CHECK(album_move(card, false) == 0 && card_side(card, "asked again") == 1, "a second move changed something");
	/* And back, which is the same call turned round */
	CHECK(album_move(card, true) == 2 && card_side(card, "moved back") == 0, "the move back left the card on two sides");
	card_drop(card);
}

/* The power cut at each step in turn: the next start settles it */
static void cuts(void)
{
	int at, before = 0, after = 0;

	for (at = 1; at < 64; at++) {
		char card[64], when[64];
		int r, s;

		card_make(card, sizeof card);
		snprintf(when, sizeof when, "cut at step %d", at);
		pm_cut = at;
		r = album_move(card, false);
		pm_cut = 0;
		if (r != -2) {
			/* Past its last step: the move ran whole */
			CHECK(r == 2 && at > 4, "the move has %d steps to cut at", at - 1);
			card_drop(card);
			break;
		}
		CHECK(pm_recover(), "%s: the next start did not settle the move", when);
		s = card_side(card, when);
		CHECK(s >= 0, "%s: the card is on two sides after the next start", when);
		if (s == 0) before++;
		if (s == 1) after++;
		/* Settled twice is settled */
		CHECK(pm_recover() && card_side(card, when) == s, "%s: a second start changed it", when);
		/* A move taken back can be made after it */
		if (s == 0)
			CHECK(album_move(card, false) == 2 && card_side(card, when) == 1, "%s: the move could not be made after it", when);
		card_drop(card);
	}
	CHECK(before >= 2 && after >= 1, "the cuts gave %d cards before the move and %d after it", before, after);
}

/* A move the card has, said, and the power cut at each step of the saying:
 * the next start says the rest, and nothing twice that matters */
static void told_cuts(void)
{
	int at, done = 0;

	for (at = 1; at < 64; at++) {
		char card[64], when[64], buf[4][1200], dir[1200];
		pm_pair go[2];
		int r;

		card_make(card, sizeof card);
		snprintf(when, sizeof when, "a said move cut at step %d", at);
		album_go(card, go, buf, false);
		mkdir((snprintf(dir, sizeof dir, "%s/Music/Pixies", card), dir), 0755);
		mkdir((snprintf(dir, sizeof dir, "%s/Music/Pixies/.media", card), dir), 0755);
		CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
		pm_cut = at;
		r = pm_moved(go, 2);
		pm_cut = 0;
		if (r != -2) {
			CHECK(r == 2 && at > 1, "a said move has %d steps to cut at", at - 1);
			CHECK(card_side(card, when) == 1, "a said move left the card on two sides");
			card_drop(card);
			break;
		}
		CHECK(pm_recover() && card_side(card, when) == 1, "%s: the next start did not finish it", when);
		done++;
		card_drop(card);
	}
	CHECK(done >= 1, "a said move was cut at no step");
}

/* A listener of the check's own, told after MP4's files. While `g_refuse`
 * it says no to a go whose first pair leaves FROM; while `g_refuse_all`, to
 * every go. It keeps where each go it took was going, in order. */
static bool g_refuse, g_refuse_all, g_refuse_back, g_lost;
static int  g_asked, g_nheard, g_gone;
static char g_heard[8][1200];
/* Its own store: two whole paths, each moved by a go it takes as a
 * playlist's line is */
static char g_kept[2][1200];
static bool stubborn(const pm_pair *p, int n)
{
	const size_t fl = strlen(p[0].from), el = strlen(FROM);
	char now[2][1200];
	int i;

	g_asked++;
	if (g_refuse_all || (g_refuse && fl >= el && !strcmp(p[0].from + fl - el, FROM))) return false;
	/* A go that brings the album back to FROM */
	if (g_refuse_back && strlen(p[0].to) >= el && !strcmp(p[0].to + strlen(p[0].to) - el, FROM)) return false;
	if (g_nheard < 8) snprintf(g_heard[g_nheard++], sizeof g_heard[0], "%s", p[0].to);
	/* The whole go at once: both by what they were before it */
	for (i = 0; i < 2; i++)
		if (!pm_path(p, n, g_kept[i], now[i], sizeof now[i])) snprintf(now[i], sizeof now[i], "%s", g_kept[i]);
	for (i = 0; i < 2; i++) snprintf(g_kept[i], sizeof g_kept[i], "%s", now[i]);
	return true;
}
static bool stubborn_gone(const char *const *path, int n)
{
	int i;

	g_gone += n;
	/* What it keeps for a place that is gone goes with it */
	for (i = 0; i < 2; i++)
		if (pm_in(path, n, g_kept[i])) g_kept[i][0] = '\0';
	return true;
}
static bool stubborn_lost(void) { return g_lost; }
static const pm_listener STUBBORN = { .name = "a listener of the check's", .moved = stubborn, .removed = stubborn_gone,
                                      .lost = stubborn_lost };

/* What stops a move leaves everything as it was */
static void refused(void)
{
	char card[64], path[1200], buf[4][1200];
	pm_pair go[2];

	/* A listener that cannot write, asked after the card's own */
	card_make(card, sizeof card);
	g_refuse = true;
	g_asked = 0;
	CHECK(album_move(card, false) == 0 && g_asked == 2, "a listener said no and the move went on (asked %d times)", g_asked);
	CHECK(card_side(card, "a listener that says no") == 0, "a listener said no and something changed");
	g_refuse = false;
	CHECK(album_move(card, false) == 2 && card_side(card, "the listener says yes") == 1, "the move after it failed");
	card_drop(card);

	/* The card refuses: the artist's name is a file's */
	card_make(card, sizeof card);
	file(card, "Music/Pixies", "a file");
	CHECK(album_move(card, false) == 0, "an album moved into a file");
	CHECK(card_side(card, "a card that refuses") == 0, "the card refused and something changed");
	card_drop(card);

	/* A playlist that is not text (a computer's) has the album's song in
	 * what was read. Nothing ever writes such a file, so it is passed over:
	 * the album moves, every other list follows, that file is as it was,
	 * and nothing is kept for a later time. Answered as "could not be
	 * written", it kept every later move from every list, for ever. */
	card_make(card, sizeof card);
	snprintf(path, sizeof path, "%s/" PL_DIR "/Broken.m3u8", card);
	{
		static const char broken[] = "../Trompe Le Monde/" S1 "\n\0../Low Tide/x.mp3\n";
		char got[sizeof broken];
		FILE *f = fopen(path, "wb");
		size_t len = 0;

		if (f) { fwrite(broken, 1, sizeof broken - 1, f); fclose(f); }
		CHECK(album_move(card, false) == 2 && pm_owed() == 0, "a playlist that is never written held the album's move");
		CHECK(card_side(card, "a playlist not read whole") == 1, "the other lists did not follow past a playlist that is never written");
		if ((f = fopen(path, "rb"))) { len = fread(got, 1, sizeof got, f); fclose(f); }
		CHECK(len == sizeof broken - 1 && !memcmp(got, broken, len), "a playlist that was not read whole was written");
		/* A song of it renamed on the page: said, taken by all, nothing kept */
		CHECK(card_rename(card, TO "/" S2, TO "/Renamed.mp3"), "the check could not rename a song");
		snprintf(buf[0], 1200, "%s/" TO "/" S2, card);
		snprintf(buf[1], 1200, "%s/" TO "/Renamed.mp3", card);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(pm_moved(go, 1) == 1 && pm_owed() == 0, "a playlist that is never written kept a go for ever");
	}
	card_drop(card);

	/* A playlist that is there and cannot be opened now may be read later:
	 * the go is kept for the playlists, and taken when the file opens.
	 * (Nothing refuses root a file, so there this row is passed over.) */
	if (geteuid() != 0) {
		card_make(card, sizeof card);
		snprintf(path, sizeof path, "%s/" PL_DIR "/Road.m3u8", card);
		CHECK(chmod(path, 0) == 0, "the check could not close a playlist");
		CHECK(card_rename(card, FROM "/" S1, FROM "/Renamed.mp3"), "the check could not rename a song");
		snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
		snprintf(buf[1], 1200, "%s/" FROM "/Renamed.mp3", card);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "a go was not kept for a playlist that could not be opened");
		CHECK(chmod(path, 0644) == 0 && pm_recover() && pm_owed() == 0, "the kept go was not taken when the playlist opened");
		CHECK(song_is(card, "Road", 0, FROM "/Renamed.mp3"), "a playlist that could not be opened lost the go");
		card_drop(card);
	} else {
		printf("skipped: a playlist that cannot be opened, root opens any\n");
	}

	/* The same for the other files: a record of plays and a kept queue that
	 * are not what they should be hold nothing */
	card_make(card, sizeof card);
	file(card, MP4RESUME_LIST, "not a queue at all\n");
	file(card, "Music/" MP_LYR_ASKED, "not a record\nplay\tx\n");
	CHECK(album_move(card, false) == 2 && pm_owed() == 0 && there(card, TO "/" S1), "a kept queue or a record that is not one held the album's move");
	CHECK(song_is(card, "Road", 0, TO "/" S1) && song_is(card, PL_FAVORITES, 0, TO "/" S2), "the lists did not follow past them");
	card_drop(card);

	/* Where it is going is there, it is not there, it goes into itself */
	card_make(card, sizeof card);
	file(card, TO "/x.mp3", "x");
	CHECK(album_move(card, false) == 0 && there(card, FROM "/" S1), "an album moved over another");
	snprintf(buf[0], 1200, "%s/Music/None", card);
	snprintf(buf[1], 1200, "%s/Music/Pixies/None", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_move(go, 1) == 0, "a folder that is not there moved");
	snprintf(buf[0], 1200, "%s/" FROM, card);
	snprintf(buf[1], 1200, "%s/" FROM "/Inside", card);
	snprintf(buf[2], 1200, "%s/Music/TROMPE LE MONDE/In", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[0], buf[2] };
	CHECK(pm_move(go, 1) == 0 && pm_move(go + 1, 1) == 0 && there(card, FROM "/" S1), "a folder moved into itself");
	go[0] = (pm_pair){ "Music/x", "Music/y" };
	CHECK(pm_move(go, 1) == 0 && pm_moved(go, 1) == -1, "a path that is not whole was taken");
	CHECK(!there(card, NOTE), "a move that never began is written down");
	card_drop(card);

	/* A note that was never written whole: nothing had begun */
	card_make(card, sizeof card);
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/" FROM "\t%s/" TO "\n", card, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && card_side(card, "a note cut short") == 0, "a note cut short changed the card");
	/* A note of a move whose folders the card no longer has */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/Gone\t%s/Music/Away/Gone\nend\n", card, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && card_side(card, "a note of folders that are gone") == 0, "a note of other folders changed the card");
	card_drop(card);
}

/* A move the card has already: said, and the listeners follow */
static void told(void)
{
	char card[64], other[64], buf[4][1200], line[1200], text_[4096];
	pm_pair go[2];
	mp_plays p = { 0 };
	int i, tries;

	card_make(card, sizeof card);
	album_go(card, go, buf, false);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies", card), line), 0755);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies/.media", card), line), 0755);
	CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
	CHECK(pm_moved(go, 2) == 2 && card_side(card, "a move that was said") == 1, "a move that was said left the card on two sides");
	/* Said twice is said once */
	CHECK(pm_moved(go, 2) == 2 && card_side(card, "said twice") == 1, "a move said twice changed something");
	/* A pair whose last place is not on the card is left out */
	snprintf(buf[0], 1200, "%s/" OTHER, card);
	snprintf(buf[1], 1200, "%s/Music/Nowhere/01.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 0 && card_side(card, "a pair with no last place") == 1, "a pair with no last place was said");
	card_drop(card);

	/* A listener that cannot write: the go is kept, said again at each
	 * start, and given up after PM_TRIES of them */
	card_make(card, sizeof card);
	album_go(card, go, buf, false);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies", card), line), 0755);
	mkdir((snprintf(line, sizeof line, "%s/Music/Pixies/.media", card), line), 0755);
	CHECK(rename(go[0].from, go[0].to) == 0 && rename(go[1].from, go[1].to) == 0, "the check could not move the album itself");
	g_refuse = true;
	/* Said, and kept for the one that could not write: the answer is the
	 * pairs said, and pm_owed says that a go is kept */
	CHECK(pm_moved(go, 2) == 2 && there(card, NOTE) && pm_owed() == 1, "a go a listener could not write is not kept");
	/* A move of the system's own says what is kept again and is no start:
	 * six of them, as one scan with loose songs makes, give nothing up,
	 * also for a store that is lost */
	g_lost = true;
	for (tries = 0; tries < 6; tries++) CHECK(album_move(card, true) == 0, "a move was made while a go is kept");
	CHECK(pm_owed() == 1 && there(card, NOTE), "a kept go was given up by moves that are no start");
	g_lost = false;
	/* A store that is there and cannot be written is asked at every start,
	 * for as many starts as it takes */
	for (tries = 1; tries < PM_TRIES + 3; tries++)
		CHECK(!pm_recover() && there(card, NOTE), "start %d: a go was given up for a store that is there", tries);
	/* One whose store is lost is given up, the starts counted */
	g_lost = true;
	g_asked = 0;
	CHECK(pm_recover() && !there(card, NOTE) && g_asked == 1 && pm_owed() == 0, "a go is kept for ever for a store that is lost");
	g_lost = false;
	g_refuse = false;
	/* MP4's files heard it each time, the first too */
	CHECK(card_side(card, "a go given up") == 1, "the listeners that could write did not follow the move");
	card_drop(card);

	/* Nothing is written over: a song the plays have at its new path too
	 * keeps both lines as they were */
	card_make(card, sizeof card);
	plays_file(card, line, sizeof line);
	mp_load(line, &p);
	mp_bump(&p, TO "/" S1, 3000);
	CHECK(mp_save(line, &p), "the plays were not written");
	mp_free(&p);
	CHECK(album_move(card, false) == 2, "the album was not moved");
	mp_load(line, &p);
	for (i = 0; i < p.n; i++) {
		if (!strcmp(p.plays[i].song, FROM "/" S1)) CHECK(p.plays[i].count == 2, "the old line's plays changed");
		if (!strcmp(p.plays[i].song, TO "/" S1)) CHECK(p.plays[i].count == 1 && p.plays[i].last == 3000, "the new place's own line was written over");
	}
	CHECK(p.n == 4, "the plays have %d songs where two lines were to stay", p.n);
	mp_free(&p);
	card_drop(card);

	/* A song that goes to another card: the card's lists cannot name it,
	 * and its lines stay as they are */
	card_make(card, sizeof card);
	snprintf(other, sizeof other, "/tmp/zyperos-pathmove-XXXXXX");
	if (mkdtemp(other)) {
		pm_root(other);
		snprintf(buf[0], 1200, "%s/Music/Low Tide", card);
		snprintf(buf[1], 1200, "%s/Low Tide", other);
		go[0] = (pm_pair){ buf[0], buf[1] };
		CHECK(rename(buf[0], buf[1]) == 0 || 1, "moved to the other card");
		mkdir(buf[1], 0755);
		CHECK(pm_moved(go, 1) == 1, "a pair that crosses the cards was not said");
		CHECK(!strcmp(text(card, PL_DIR "/Quiet.m3u8", text_, sizeof text_), QUIET) &&
		      !strcmp(text(card, PL_DIR "/Road.m3u8", text_, sizeof text_), ROAD),
		      "a song that left the card lost or changed its line");
		card_drop(other);
	}
	card_drop(card);
}

static int plays_of(const char *card, const char *song)
{
	char file[1200];
	mp_plays p = { 0 };
	int i, n = -1;

	plays_file(card, file, sizeof file);
	mp_load(file, &p);
	for (i = 0; i < p.n; i++)
		if (!strcmp(p.plays[i].song, song)) n = p.plays[i].count;
	mp_free(&p);
	return n;
}

/* A go is told to each listener once, and the goes in their order. Road's
 * first song is the album's first, and the favorites' first is its second. */
static void order(void)
{
	char card[64], buf[4][1200], line[1200];
	pm_pair go[2];
	mp_plays p = { 0 };

	/* The second song gets a new name, then the first takes the second's
	 * old name; a listener can write neither. When it can, the two goes
	 * are said to it alone, in their order: MP4's files, which took both,
	 * are not told the first again, which would send the first song's
	 * lines (at the second's old path by then) after the second song */
	card_make(card, sizeof card);
	g_refuse_all = true;
	g_nheard = 0;
	CHECK(card_rename(card, FROM "/" S2, FROM "/03 New.mp3"), "the check could not rename a song");
	snprintf(buf[0], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[1], 1200, "%s/" FROM "/03 New.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "the first go was not said and kept");
	CHECK(card_rename(card, FROM "/" S1, FROM "/" S2), "the check could not rename a song");
	snprintf(buf[2], 1200, "%s/" FROM "/" S1, card);
	go[1] = (pm_pair){ buf[2], buf[0] };
	CHECK(pm_moved(go + 1, 1) == 1 && pm_owed() == 2, "the second go was not said and kept");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/03 New.mp3"),
	      "the lists did not follow the two renames");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0, "the two goes were not said to the listener that could not write");
	CHECK(g_nheard == 2 && !strcmp(g_heard[0], buf[1]) && !strcmp(g_heard[1], buf[0]), "the listener did not take the two goes in their order");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/03 New.mp3"),
	      "a go said again moved another song's lines");
	card_drop(card);

	/* A go kept, and the same file renamed again, and again: the listener
	 * that is owed takes the three in their order, and its line is at the
	 * last name. Six goes on the page count no start: none is given up. */
	card_make(card, sizeof card);
	g_refuse_all = true;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S2, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S1, card);
	{
		static const char *const NAME[] = { S2, "B.mp3", "C.mp3", "D.mp3" };
		int step;

		for (step = 0; step < 3; step++) {
			char a[200], b[200];

			snprintf(a, sizeof a, FROM "/%s", NAME[step]);
			snprintf(b, sizeof b, FROM "/%s", NAME[step + 1]);
			CHECK(card_rename(card, a, b), "the check could not rename a song");
			snprintf(buf[0], 1200, "%s/%s", card, a);
			snprintf(buf[1], 1200, "%s/%s", card, b);
			go[0] = (pm_pair){ buf[0], buf[1] };
			CHECK(pm_moved(go, 1) == 1 && pm_owed() == step + 1, "rename %d of a chain was not said and kept", step + 1);
		}
	}
	CHECK(song_is(card, PL_FAVORITES, 0, FROM "/D.mp3"), "the favorites did not follow a song renamed three times");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0, "the chain was not said to the listener that could not write");
	snprintf(line, sizeof line, "%s/" FROM "/D.mp3", card);
	CHECK(!strcmp(g_kept[0], line), "a kept go was dropped when a later go moved its file on: the line is at %s", g_kept[0]);
	CHECK(song_is(card, PL_FAVORITES, 0, FROM "/D.mp3") && song_is(card, "Road", 0, FROM "/" S1), "the chain said again moved a line");
	card_drop(card);

	/* Two songs swapped by three renames (A to T, B to A, T to B), the
	 * listener failing at the first two: A's line is at B and B's at A */
	card_make(card, sizeof card);
	g_refuse_all = true;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S1, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S2, card);
	{
		static const char *const STEP[3][2] = { { S1, "T.mp3" }, { S2, S1 }, { "T.mp3", S2 } };
		int step;

		for (step = 0; step < 3; step++) {
			char a[200], b[200];

			snprintf(a, sizeof a, FROM "/%s", STEP[step][0]);
			snprintf(b, sizeof b, FROM "/%s", STEP[step][1]);
			CHECK(card_rename(card, a, b), "the check could not rename a song");
			snprintf(buf[0], 1200, "%s/%s", card, a);
			snprintf(buf[1], 1200, "%s/%s", card, b);
			go[0] = (pm_pair){ buf[0], buf[1] };
			/* It cannot write the first two; with the third it can, and
			 * takes the two it is owed before it */
			if (step == 2) g_refuse_all = false;
			CHECK(pm_moved(go, 1) == 1, "rename %d of a swap was not said", step + 1);
			CHECK(pm_owed() == (step < 2 ? step + 1 : 0), "after rename %d of a swap %d goes are kept", step + 1, pm_owed());
		}
	}
	CHECK(pm_recover() && pm_owed() == 0, "the swap was not said to the listener that could not write");
	snprintf(buf[2], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[3], 1200, "%s/" FROM "/" S1, card);
	CHECK(!strcmp(g_kept[0], buf[2]) && !strcmp(g_kept[1], buf[3]), "the listener's two lines did not swap: %s and %s", g_kept[0], g_kept[1]);
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1), "the lists' two lines did not swap");
	card_drop(card);

	/* Two songs swap their paths in one go: their lines and their plays swap */
	card_make(card, sizeof card);
	plays_file(card, line, sizeof line);
	mp_load(line, &p);
	mp_bump(&p, FROM "/" S2, 3000);
	mp_bump(&p, FROM "/" S2, 3001);
	mp_bump(&p, FROM "/" S2, 3002);
	CHECK(mp_save(line, &p), "the plays were not written");
	mp_free(&p);
	CHECK(card_rename(card, FROM "/" S1, FROM "/t") && card_rename(card, FROM "/" S2, FROM "/" S1) &&
	      card_rename(card, FROM "/t", FROM "/" S2), "the check could not swap two songs");
	snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
	snprintf(buf[1], 1200, "%s/" FROM "/" S2, card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	go[1] = (pm_pair){ buf[1], buf[0] };
	CHECK(pm_moved(go, 2) == 2 && pm_owed() == 0, "the swap was not said");
	CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1), "the two songs' lines did not swap");
	CHECK(plays_of(card, FROM "/" S2) == 2 && plays_of(card, FROM "/" S1) == 3, "the two songs' plays did not swap: %d and %d",
	      plays_of(card, FROM "/" S2), plays_of(card, FROM "/" S1));
	card_drop(card);

	/* A delete waits its turn: the listener is owed "S2 to B", then B is
	 * deleted. Said at once, the delete finds nothing (its line is still at
	 * S2) and the move, said late, puts the line on the place of a file
	 * that is gone. In their order the line goes with the file. */
	card_make(card, sizeof card);
	g_refuse_all = true;
	g_gone = 0;
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S2, card);
	snprintf(g_kept[1], sizeof g_kept[1], "%s/" FROM "/" S1, card);
	CHECK(card_rename(card, FROM "/" S2, FROM "/B.mp3"), "the check could not rename a song");
	snprintf(buf[0], 1200, "%s/" FROM "/" S2, card);
	snprintf(buf[1], 1200, "%s/" FROM "/B.mp3", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 1, "the go was not said and kept");
	unlink(buf[1]);
	CHECK(pm_removed(&(const char *){ buf[1] }, 1) == 1 && g_gone == 0 && pm_owed() == 2, "a delete was said before the move it is behind");
	g_refuse_all = false;
	CHECK(pm_recover() && pm_owed() == 0 && g_gone == 1, "the move and the delete were not said to the listener");
	CHECK(!g_kept[0][0] && g_kept[1][0], "a line was left on the place of a file that is gone: %s", g_kept[0]);
	card_drop(card);

	/* A move of the system's own taken back, and a listener that took it
	 * cannot write the turning back; then the album gets another name. The
	 * turning back is owed as it was said, and is heard before the rename */
	card_make(card, sizeof card);
	snprintf(g_kept[0], sizeof g_kept[0], "%s/" FROM "/" S1, card);
	file(card, "Music/Pixies", "a file");
	g_refuse_back = true;
	CHECK(album_move(card, false) == 0 && pm_owed() == 1, "a move taken back that a listener could not write is not kept");
	g_refuse_back = false;
	CHECK(card_rename(card, FROM, "Music/Renamed"), "the check could not rename the album");
	snprintf(buf[0], 1200, "%s/" FROM, card);
	snprintf(buf[1], 1200, "%s/Music/Renamed", card);
	go[0] = (pm_pair){ buf[0], buf[1] };
	CHECK(pm_moved(go, 1) == 1 && pm_owed() == 0, "the rename was not said");
	snprintf(line, sizeof line, "%s/Music/Renamed/" S1, card);
	CHECK(!strcmp(g_kept[0], line), "a move taken back was dropped when its album was renamed: the line is at %s", g_kept[0]);
	CHECK(song_is(card, "Road", 0, "Music/Renamed/" S1), "the lists did not follow the album");
	card_drop(card);

	/* Two songs swap in one go, the power cut at each step of the saying:
	 * each listener swaps once */
	{
		int at, cuts_ = 0;

		for (at = 1; at < 64; at++) {
			int r;

			card_make(card, sizeof card);
			CHECK(card_rename(card, FROM "/" S1, FROM "/t") && card_rename(card, FROM "/" S2, FROM "/" S1) &&
			      card_rename(card, FROM "/t", FROM "/" S2), "the check could not swap two songs");
			snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
			snprintf(buf[1], 1200, "%s/" FROM "/" S2, card);
			snprintf(g_kept[0], sizeof g_kept[0], "%s", buf[0]);
			snprintf(g_kept[1], sizeof g_kept[1], "%s", buf[1]);
			go[0] = (pm_pair){ buf[0], buf[1] };
			go[1] = (pm_pair){ buf[1], buf[0] };
			pm_cut = at;
			r = pm_moved(go, 2);
			pm_cut = 0;
			if (r == -2) { cuts_++; CHECK(pm_recover(), "a swap cut at step %d was not finished", at); }
			CHECK(song_is(card, "Road", 0, FROM "/" S2) && song_is(card, PL_FAVORITES, 0, FROM "/" S1),
			      "a swap cut at step %d: the lists' lines are not swapped once", at);
			CHECK(plays_of(card, FROM "/" S2) == 2, "a swap cut at step %d: the plays are not swapped once", at);
			CHECK(!strcmp(g_kept[0], buf[1]) && !strcmp(g_kept[1], buf[0]), "a swap cut at step %d: a listener swapped twice", at);
			card_drop(card);
			if (r != -2) break;
		}
		CHECK(cuts_ >= 4, "a swap in one go was cut at %d steps", cuts_);
	}

	/* Gone for good: said once the card has it no more */
	card_make(card, sizeof card);
	snprintf(buf[0], 1200, "%s/" FROM "/" S1, card);
	g_gone = 0;
	CHECK(pm_removed(&(const char *){ buf[0] }, 1) == 0 && g_gone == 0, "a file that is on the card was said gone");
	unlink(buf[0]);
	CHECK(pm_removed(&(const char *){ buf[0] }, 1) == 1 && g_gone == 1, "a file that is gone was not said");
	CHECK(pm_removed(&(const char *){ "Music/x" }, 1) == -1 && g_gone == 1, "a path that is no path of a card was said gone");
	CHECK(pm_in(&(const char *){ buf[0] }, 1, buf[0]) && !pm_in(&(const char *){ buf[0] }, 1, buf[1]), "what is in a place that is gone");
	/* The lists keep the line of a song they do not find */
	CHECK(song_is(card, "Road", 0, FROM "/" S1), "a playlist lost the line of a song that is gone");
	card_drop(card);
}

/* The note is a file of a card, and a card can be written by other hands:
 * a note that names a path off the cards, a path spelled with "..", or a
 * link on the way, moves nothing */
static void forged(void)
{
	char card[64], other[64], path[2600], victim[1200];

	card_make(card, sizeof card);
	snprintf(other, sizeof other, "/tmp/zyperos-pathmove-XXXXXX");
	if (!mkdtemp(other)) { card_drop(card); return; }
	file(other, "victim/file", "mine");
	snprintf(victim, sizeof victim, "%s/victim", other);

	/* A go of no pairs */
	file(card, NOTE, "ZPM2\nmove\t0\nend\n");
	CHECK(pm_recover() && !there(card, NOTE), "a note with a go of no pairs was kept");
	/* A folder that is on no card, asked onto the card */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s\t%s/Music/Taken\nend\n", victim, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note moved a folder that is on no card");
	/* The same, spelled from the card with ".." */
	snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/../../%s/victim\t%s/Music/Taken\nend\n", card,
	         strrchr(other, '/') + 1, card);
	file(card, NOTE, path);
	CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note with .. moved a folder off the card");
	/* A link on the card that leads off it: its second pair would be moved
	 * after the first, which is at its new place */
	snprintf(path, sizeof path, "%s/Music/Door", card);
	if (symlink(other, path) == 0) {
		file(card, "Music/Moved/x.mp3", "x");
		snprintf(path, sizeof path, "ZPM2\nmove\t0\n%s/Music/Was\t%s/Music/Moved\n%s/Music/Door/victim\t%s/Music/Taken\nend\n",
		         card, card, card, card);
		file(card, NOTE, path);
		CHECK(pm_recover() && there(other, "victim/file") && !there(card, "Music/Taken"), "a note moved a folder through a link");
	}
	CHECK(card_side(card, "notes of other hands") == 0, "a note of other hands changed the card's lists");
	card_drop(other);
	card_drop(card);
}

/* How long a start takes: with nothing written down, and with a go of
 * PM_MAX pairs to say again. This computer's disk, not a handheld's card. */
static void measure(void)
{
	static char from[PM_MAX][96];
	char card[64], to[1200], note[1200 + PM_MAX * 8];
	pm_pair *go = calloc(PM_MAX, sizeof *go);
	struct timespec a, b;
	FILE *f;
	int i;

	if (!go) return;
	card_make(card, sizeof card);
	clock_gettime(CLOCK_MONOTONIC, &a);
	for (i = 0; i < 1000; i++) pm_recover();
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a start with nothing written down: %.1f microseconds\n",
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e3 / 1000);

	/* A told go of PM_MAX pairs, all to a place that is there */
	snprintf(to, sizeof to, "%s/Music/Low Tide", card);
	snprintf(note, sizeof note, "%s/" NOTE, card);
	if ((f = fopen(note, "w"))) {
		fputs("ZPM2\nmoved\t0\n", f);
		for (i = 0; i < PM_MAX; i++) {
			snprintf(from[i], sizeof from[i], "%s/Music/Gone %04d", card, i);
			go[i] = (pm_pair){ from[i], to };
			fprintf(f, "%s\t%s\n", from[i], to);
		}
		fputs("end\n", f);
		fclose(f);
	}
	clock_gettime(CLOCK_MONOTONIC, &a);
	CHECK(pm_recover() && !there(card, NOTE), "a go of %d pairs was not said at the start", PM_MAX);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a start that says a go of %d pairs again to MP4's files: %.1f ms\n", PM_MAX,
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6);
	clock_gettime(CLOCK_MONOTONIC, &a);
	CHECK(pm_moved(go, PM_MAX) == PM_MAX, "a go of %d pairs was not said", PM_MAX);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("measure: a go of %d pairs said, with its note: %.1f ms\n", PM_MAX,
	       ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6);
	CHECK(card_side(card, "a go of other folders") == 0, "a go of folders nobody knows changed the card");
	free(go);
	card_drop(card);
}

static void paths(void)
{
	static const pm_pair go[] = { { "/c/" FROM "/" S2, "/c/Music/Pixies/Alec.mp3" }, { "/c/" FROM, "/c/" TO } };
	char o[64];

	CHECK(pm_path(go, 2, "/c/" FROM "/" S1, o, sizeof o) && !strcmp(o, "/c/" TO "/" S1), "a song in the folder: %s", o);
	CHECK(pm_path(go, 2, "/c/" FROM, o, sizeof o) && !strcmp(o, "/c/" TO), "the folder itself: %s", o);
	CHECK(pm_path(go, 2, "/c/" FROM "/" S2, o, sizeof o) && !strcmp(o, "/c/Music/Pixies/Alec.mp3"),
	      "a file with a pair of its own before its folder's: %s", o);
	CHECK(!pm_path(go, 2, "/c/" NEAR, o, sizeof o), "a folder whose name begins the same is in it");
	CHECK(!pm_path(go, 2, "/c/" OTHER, o, sizeof o), "another folder's song is in it");
	CHECK(!pm_path(go, 2, "/c/" FROM "/" S1, o, 20), "a path that does not fit was given");
	CHECK(mp4moved_rel("/c", go, 2, FROM "/" S1, o, sizeof o) == 1 && !strcmp(o, TO "/" S1), "a path from the card: %s", o);
	CHECK(mp4moved_rel("/c", go, 2, OTHER, o, sizeof o) == 0, "a path no pair holds was moved");
	CHECK(mp4moved_rel("/d", go, 2, "x", o, sizeof o) == 0, "another card's path was moved");
}

int main(void)
{
	int i;

	for (i = 0; i < MP4MOVED_N; i++) pm_listen(&MP4MOVED[i]);
	pm_listen(&STUBBORN);
	paths();
	whole();
	cuts();
	told_cuts();
	refused();
	told();
	order();
	forged();
	measure();
	if (fails) { fprintf(stderr, "check-pathmove: %d failed\n", fails); return 1; }
	printf("check-pathmove: a path that moves takes its playlists, favorites, plays and kept queue, or nothing moves\n");
	return 0;
}
