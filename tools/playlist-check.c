/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's playlists (src/playlist.h): .m3u8 files in Music/Playlists. A line
 * is a song by its path from the file's folder, a note and an empty line are
 * passed over, a Windows program's backslashes and its byte order mark are
 * read, and a path that leaves the card is no song; a song is written as the
 * path a computer's player reads; a list written is the list read back; the
 * card's playlists by name, the favorites apart; the names a file can
 * have; the lines that are no song kept in the file through each change; a
 * name in other capitals; and a file not read whole never written. */
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/playlist.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

static void lines(void)
{
	char o[512];

	CHECK(pl_line(PL_DIR, "../Low Tide/First Light/01 First Light.mp3\n", o, sizeof o) &&
	      !strcmp(o, "Music/Low Tide/First Light/01 First Light.mp3"), "a song from the file's folder: %s", o);
	CHECK(pl_line(PL_DIR, "..\\Low Tide\\Blue Hour\\02 Windows Down.flac\r\n", o, sizeof o) &&
	      !strcmp(o, "Music/Low Tide/Blue Hour/02 Windows Down.flac"), "a Windows line: %s", o);
	CHECK(pl_line(PL_DIR, "\xef\xbb\xbf../a/b.mp3", o, sizeof o) && !strcmp(o, "Music/a/b.mp3"), "after a byte order mark: %s", o);
	CHECK(pl_line(PL_DIR, "  ./Mine/x.mp3  ", o, sizeof o) && !strcmp(o, "Music/Playlists/Mine/x.mp3"), "beside the file: %s", o);
	CHECK(pl_line(PL_DIR, "../../Audiobooks/Book/01.mp3", o, sizeof o) && !strcmp(o, "Audiobooks/Book/01.mp3"),
	      "another folder of the card: %s", o);
	CHECK(!pl_line(PL_DIR, "#EXTM3U", o, sizeof o) && !pl_line(PL_DIR, "#EXTINF:236,Low Tide - First Light", o, sizeof o),
	      "a note is a song");
	CHECK(!pl_line(PL_DIR, "", o, sizeof o) && !pl_line(PL_DIR, "   \r\n", o, sizeof o), "an empty line is a song");
	CHECK(!pl_line(PL_DIR, "../../../etc/passwd", o, sizeof o), "a path out of the card is a song");
	CHECK(!pl_line(PL_DIR, "/Music/a/b.mp3", o, sizeof o) && !pl_line(PL_DIR, "C:\\Music\\a.mp3", o, sizeof o),
	      "a path from the top or a drive is a song");
	CHECK(!pl_line(PL_DIR, "../a/b.mp3", o, 8), "a song that does not fit was given");
	CHECK(!pl_line(PL_DIR, "http://host/stream.mp3", o, sizeof o) && !pl_line(PL_DIR, "file:///C:/Music/a.mp3", o, sizeof o) &&
	      !pl_line(PL_DIR, "smb://nas/music/a.flac", o, sizeof o), "an address is a song of the card");
	CHECK(pl_line(PL_DIR, "../http/a.mp3", o, sizeof o) && !strcmp(o, "Music/http/a.mp3"), "a folder named as a scheme is: %s", o);

	CHECK(pl_path_from(PL_DIR, "Music/Low Tide/First Light/01 First Light.mp3", o, sizeof o) &&
	      !strcmp(o, "../Low Tide/First Light/01 First Light.mp3"), "a song's line: %s", o);
	CHECK(pl_path_from(PL_DIR, "Audiobooks/Book/01.mp3", o, sizeof o) && !strcmp(o, "../../Audiobooks/Book/01.mp3"),
	      "another folder's line: %s", o);
	CHECK(pl_path_from(PL_DIR, "Music/Playlists/Mine/x.mp3", o, sizeof o) && !strcmp(o, "Mine/x.mp3"), "beside the file: %s", o);
	CHECK(pl_path_from(PL_DIR, "Music/Playlist/x.mp3", o, sizeof o) && !strcmp(o, "../Playlist/x.mp3"),
	      "a folder that only begins alike: %s", o);
}

static void files(const char *card)
{
	char names[8][PL_NAME], path[600];
	pl_list l = { 0 }, back;
	FILE *f;
	int n;

	CHECK(!pl_read(card, "Road Trip", &back) && back.n == 0, "a playlist that is not there was read");
	CHECK(pl_names(card, names, 8) == 0, "playlists on a card with none");
	CHECK(pl_add(&l, "Music/Low Tide/First Light/01 First Light.mp3") && pl_add(&l, "Music/S\xc3\xa1" "bado Azul/Mar\xc3\xa9 Alta/03 Janela.ogg") &&
	      !pl_add(&l, "Music/Low Tide/First Light/01 First Light.mp3") && !pl_add(&l, "") && l.n == 2, "adding songs: %d", l.n);
	CHECK(pl_write(card, "Road Trip", &l), "a playlist was not written");
	CHECK(pl_read(card, "Road Trip", &back) && back.n == 2 && !strcmp(back.songs[0], l.songs[0]) && !strcmp(back.songs[1], l.songs[1]),
	      "the playlist read back is not the one written (%d songs)", back.n);
	CHECK(pl_find(&back, l.songs[1]) == 1 && pl_find(&back, "Music/x.mp3") == -1, "finding a song");
	CHECK(pl_remove(&back, 0) && back.n == 1 && !strcmp(back.songs[0], l.songs[1]) && !pl_remove(&back, 5), "taking a song out");
	pl_free(&back);
	/* The file as a computer's player wants it */
	snprintf(path, sizeof path, "%s/" PL_DIR "/Road Trip" PL_EXT, card);
	f = fopen(path, "rb");
	CHECK(f != NULL, "the file is not where a playlist is kept");
	if (f) {
		char text[600] = "";

		n = (int)fread(text, 1, sizeof text - 1, f);
		text[n > 0 ? n : 0] = '\0';
		fclose(f);
		CHECK(!strncmp(text, "#EXTM3U\n../Low Tide/First Light/01 First Light.mp3\n", 50), "the file's lines: %s", text);
	}
	/* A computer's own: an .m3u with notes, a song twice and one off the card */
	snprintf(path, sizeof path, "%s/" PL_DIR "/Focus.m3u", card);
	f = fopen(path, "wb");
	if (f) {
		fputs("#EXTM3U\r\n#EXTINF:120,One\r\n..\\A\\one.mp3\r\n../A/one.mp3\r\n\r\n/Users/me/two.mp3\r\n../B/three.mp3", f);
		fclose(f);
	}
	CHECK(pl_read(card, "Focus", &back) && back.n == 2 && !strcmp(back.songs[0], "Music/A/one.mp3") &&
	      !strcmp(back.songs[1], "Music/B/three.mp3"), "a computer's .m3u: %d songs", back.n);
	pl_free(&back);
	/* The favorites are a playlist, and not in the list of them */
	CHECK(pl_write(card, PL_FAVORITES, &l) && pl_read(card, PL_FAVORITES, &back) && back.n == 2, "the favorites");
	pl_free(&back);
	n = pl_names(card, names, 8);
	CHECK(n == 2 && !strcmp(names[0], "Focus") && !strcmp(names[1], "Road Trip"), "the card's %d playlists by name", n);
	/* An empty list is a playlist of no songs */
	pl_free(&l);
	CHECK(pl_write(card, "Empty", &l) && pl_read(card, "Empty", &back) && back.n == 0, "a playlist of no songs");
	pl_free(&back);
}

static void names(void)
{
	CHECK(pl_name_ok("Road Trip") && pl_name_ok("S\xc3\xa1" "bado") && pl_name_ok("90s"), "a good name refused");
	CHECK(!pl_name_ok("") && !pl_name_ok(NULL) && !pl_name_ok(".hidden") && !pl_name_ok("a/b") && !pl_name_ok("a\\b") &&
	      !pl_name_ok("what?") && !pl_name_ok("x:y") && !pl_name_ok("end.") && !pl_name_ok("end ") && !pl_name_ok(" start"),
	      "a name a file cannot have was taken");
	CHECK(!pl_name_ok("Favorites") && !pl_name_ok("favorites"), "the favorites' name was taken for a playlist");
	{
		char longest[PL_NAME + 8];

		memset(longest, 'a', sizeof longest - 1);
		longest[sizeof longest - 1] = '\0';
		CHECK(!pl_name_ok(longest), "a name too long was taken");
	}
}

/* A playlist's songs put in another order, and the playlist under another
 * name or gone, its songs untouched */
static void edits(const char *card)
{
	pl_list l = { 0 }, back = { 0 };
	char names[8][PL_NAME];

	CHECK(pl_add(&l, "Music/A/one.mp3") && pl_add(&l, "Music/A/two.mp3") && pl_add(&l, "Music/B/three.mp3") &&
	      pl_add(&l, "Music/B/four.mp3"), "a list of four");
	CHECK(pl_move(&l, 0, 2) && !strcmp(l.songs[0], "Music/A/two.mp3") && !strcmp(l.songs[1], "Music/B/three.mp3") &&
	      !strcmp(l.songs[2], "Music/A/one.mp3") && !strcmp(l.songs[3], "Music/B/four.mp3"), "a song moved down two places");
	CHECK(pl_move(&l, 3, 0) && !strcmp(l.songs[0], "Music/B/four.mp3") && !strcmp(l.songs[1], "Music/A/two.mp3") &&
	      !strcmp(l.songs[3], "Music/A/one.mp3") && l.n == 4, "the last song moved to the top");
	CHECK(!pl_move(&l, 1, 1) && !pl_move(&l, -1, 2) && !pl_move(&l, 0, 4), "a move to nowhere was made");
	CHECK(pl_write(card, "Mix", &l) && pl_exists(card, "Mix") && !pl_exists(card, "Mixed"), "the list written");
	CHECK(pl_write(card, "Other", &l), "a second list");
	CHECK(!pl_rename(card, "Mix", "Other") && pl_exists(card, "Mix"), "renamed over a playlist the card has");
	CHECK(!pl_rename(card, "Mix", "a/b") && !pl_rename(card, "Mix", "") && !pl_rename(card, "Mix", PL_FAVORITES) &&
	      pl_exists(card, "Mix"), "renamed to a name no playlist can have");
	CHECK(!pl_rename(card, "None", "Else") && !pl_exists(card, "Else"), "a playlist that is not there was renamed");
	CHECK(pl_rename(card, "Mix", "Long Drive") && !pl_exists(card, "Mix") && pl_read(card, "Long Drive", &back) &&
	      back.n == 4 && !strcmp(back.songs[0], "Music/B/four.mp3") && !strcmp(back.songs[3], "Music/A/one.mp3"),
	      "a playlist renamed keeps its songs in their order");
	pl_free(&back);
	CHECK(pl_delete(card, "Long Drive") && !pl_exists(card, "Long Drive") && !pl_delete(card, "Long Drive") &&
	      pl_exists(card, "Other"), "a playlist deleted, and no other");
	CHECK(pl_delete(card, "Other") && pl_names(card, names, 8) >= 0, "the second one deleted");
	pl_free(&l);
}

/* The whole text of a playlist's file */
static const char *text_of(const char *card, const char *file)
{
	static char text[2048];
	char path[600];
	FILE *f;
	size_t n = 0;

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s", card, file);
	if ((f = fopen(path, "rb"))) {
		n = fread(text, 1, sizeof text - 1, f);
		fclose(f);
	}
	text[n] = '\0';
	return text;
}

static void put(const char *card, const char *file, const char *text, size_t n)
{
	char path[600];
	FILE *f;

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s", card, file);
	if (!(f = fopen(path, "wb"))) { CHECK(0, "%s was not made", file); return; }
	fwrite(text, 1, n, f);
	fclose(f);
}

/* A computer's player wrote the file: what is no song here (the file's own
 * notes, a song's notes, a song on the computer's disk) is in the file still
 * after each change made on the handheld, in its place; a song taken out
 * takes its own notes; a file not read whole is never written */
static void kept(const char *card)
{
	static const char drive[] =
		"\xef\xbb\xbf#EXTM3U\r\n"
		"#PLAYLIST:Drive\r\n"
		"#EXTINF:120,Artist - One\r\n"
		"../A/one.mp3\r\n"
		"\r\n"
		"#EXTINF:200,Elsewhere\r\n"
		"/Users/me/Music/two.mp3\r\n"
		"#EXTINF:90,Three\r\n"
		"#EXTVLCOPT:start-time=5\r\n"
		"..\\B\\three.mp3\r\n"
		"C:\\Music\\four.mp3";
	static const char whole[] =
		"#EXTM3U\n"
		"#PLAYLIST:Drive\n"
		"#EXTINF:120,Artist - One\n"
		"../A/one.mp3\n"
		"#EXTINF:200,Elsewhere\n"
		"/Users/me/Music/two.mp3\n"
		"#EXTINF:90,Three\n"
		"#EXTVLCOPT:start-time=5\n"
		"../B/three.mp3\n"
		"C:\\Music\\four.mp3\n";
	static const char moved[] =
		"#EXTM3U\n"
		"#PLAYLIST:Drive\n"
		"#EXTINF:90,Three\n"
		"#EXTVLCOPT:start-time=5\n"
		"../B/three.mp3\n"
		"#EXTINF:120,Artist - One\n"
		"../A/one.mp3\n"
		"#EXTINF:200,Elsewhere\n"
		"/Users/me/Music/two.mp3\n"
		"C:\\Music\\four.mp3\n";
	static const char less[] =
		"#EXTM3U\n"
		"#PLAYLIST:Drive\n"
		"#EXTINF:90,Three\n"
		"#EXTVLCOPT:start-time=5\n"
		"../B/three.mp3\n"
		"#EXTINF:200,Elsewhere\n"
		"/Users/me/Music/two.mp3\n"
		"C:\\Music\\four.mp3\n";
	static const char more[] =
		"#EXTM3U\n"
		"#PLAYLIST:Drive\n"
		"#EXTINF:90,Three\n"
		"#EXTVLCOPT:start-time=5\n"
		"../B/three.mp3\n"
		"#EXTINF:200,Elsewhere\n"
		"/Users/me/Music/two.mp3\n"
		"C:\\Music\\four.mp3\n"
		"../C/five.mp3\n";
	static const char none[] =
		"#EXTM3U\n"
		"#PLAYLIST:Drive\n"
		"#EXTINF:200,Elsewhere\n"
		"/Users/me/Music/two.mp3\n"
		"C:\\Music\\four.mp3\n";
	static const char cut[] = "#EXTM3U\n../A/one.mp3\n\0../B/three.mp3\n";
	char names[8][PL_NAME], *big;
	pl_list l = { 0 };
	const char *t;
	size_t at;
	int n, i;

	put(card, "Drive.m3u8", drive, sizeof drive - 1);
	CHECK(pl_read(card, "Drive", &l) && l.n == 2 && !l.part && !strcmp(l.songs[0], "Music/A/one.mp3") &&
	      !strcmp(l.songs[1], "Music/B/three.mp3"), "a computer's file: %d songs", l.n);
	CHECK(pl_write(card, "Drive", &l), "the file was not written again");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, whole), "written again with no change, the file lost lines:\n%s", t);
	CHECK(pl_move(&l, 1, 0) && pl_write(card, "Drive", &l), "a song moved up");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, moved), "a song moved: its notes go with it, the rest stays:\n%s", t);
	CHECK(pl_remove(&l, 1) && pl_write(card, "Drive", &l), "a song taken out");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, less), "a song taken out takes its own notes and no other line:\n%s", t);
	CHECK(pl_add(&l, "Music/C/five.mp3") && pl_write(card, "Drive", &l), "a song added");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, more), "a song added is the last line:\n%s", t);
	pl_free(&l);
	/* Read back, the lines are the same ones: every song out, they stay */
	CHECK(pl_read(card, "Drive", &l) && l.n == 2 && pl_remove(&l, 1) && pl_remove(&l, 0) && l.n == 0 &&
	      pl_write(card, "Drive", &l), "every song taken out");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, none), "a list of no songs keeps the file's other lines:\n%s", t);
	pl_free(&l);
	CHECK(pl_read(card, "Drive", &l) && l.n == 0 && pl_write(card, "Drive", &l), "a file with no song of the card");
	t = text_of(card, "Drive.m3u8");
	CHECK(!strcmp(t, none), "a file with no song of the card, written again:\n%s", t);
	pl_free(&l);
	/* Under another name the lines go along */
	CHECK(pl_rename(card, "Drive", "Night Drive") && !pl_exists(card, "Drive"), "the file renamed");
	t = text_of(card, "Night Drive.m3u8");
	CHECK(!strcmp(t, none), "a playlist renamed keeps the file's other lines:\n%s", t);
	CHECK(pl_delete(card, "Night Drive"), "the renamed file deleted");

	/* Another name in capitals only: one name on the card after it, the new
	 * one, on a card that tells capitals apart and on one that does not */
	CHECK(pl_add(&l, "Music/A/one.mp3") && pl_write(card, "late mix", &l), "a list in small letters");
	pl_free(&l);
	CHECK(pl_rename(card, "late mix", "Late Mix"), "a name with other capitals was refused");
	for (i = 0, at = 0, n = pl_names(card, names, 8); i < n; i++)
		if (!strcasecmp(names[i], "late mix")) { at++; CHECK(!strcmp(names[i], "Late Mix"), "the name after it: %s", names[i]); }
	CHECK(at == 1, "%d playlists of that name after a change of capitals", (int)at);
	CHECK(pl_read(card, "Late Mix", &l) && l.n == 1 && !strcmp(l.songs[0], "Music/A/one.mp3"), "its songs after it: %d", l.n);
	pl_free(&l);
	CHECK(!pl_exists(card, "Late Mix.renaming"), "the name it went by is on the card still");
	CHECK(pl_delete(card, "Late Mix"), "that list deleted");

	/* The power cut between the two steps of that rename: the list is whole
	 * under the name between, and gets its own when the lists are named */
	CHECK(pl_add(&l, "Music/A/one.mp3") && pl_add(&l, "Music/B/two.mp3") && pl_write(card, "Cut Short.renaming", &l), "a list left under the name between");
	pl_free(&l);
	for (i = 0, at = 0, n = pl_names(card, names, 8); i < n; i++) {
		if (!strcmp(names[i], "Cut Short")) at++;
		CHECK(strcmp(names[i], "Cut Short.renaming"), "a name between is listed as a playlist");
	}
	CHECK(at == 1 && !pl_exists(card, "Cut Short.renaming"), "a rename that a power cut stopped was not finished");
	CHECK(pl_read(card, "Cut Short", &l) && l.n == 2 && !strcmp(l.songs[1], "Music/B/two.mp3"), "its songs after it: %d", l.n);
	/* Cut a step later: the list has its own name, and the one between goes */
	CHECK(pl_write(card, "Cut Short.renaming", &l), "the name between again");
	pl_free(&l);
	pl_names(card, names, 8);
	CHECK(pl_exists(card, "Cut Short") && !pl_exists(card, "Cut Short.renaming"), "a name between stayed beside the list's own");
	CHECK(pl_delete(card, "Cut Short"), "that list deleted");
	/* A folder of such a name is no list cut short, and one that cannot be
	 * taken away does not hold the listing */
	{
		char dir[600];

		snprintf(dir, sizeof dir, "%s/" PL_DIR "/Not A List.renaming.m3u8", card);
		CHECK(mkdir(dir, 0755) == 0, "a folder with a list's name was not made");
		n = pl_names(card, names, 8);
		CHECK(n >= 0 && access(dir, F_OK) == 0, "a folder with the name between was taken for a list");
		rmdir(dir);
	}

	/* A file not read whole (not text; past 8 MB) shows what was read and
	 * is never written: the file is as it was */
	put(card, "Cut.m3u8", cut, sizeof cut - 1);
	CHECK(pl_read(card, "Cut", &l) && l.part, "a file with a byte that is no text was read whole");
	CHECK(pl_add(&l, "Music/C/five.mp3") && !pl_write(card, "Cut", &l), "a list not read whole was written");
	pl_free(&l);
	t = text_of(card, "Cut.m3u8");
	CHECK(!memcmp(t, cut, sizeof cut - 1), "the file not read whole has changed");
	CHECK(pl_delete(card, "Cut"), "that file deleted");
	/* An address among the songs (a radio, a file on the computer) is no song, and is in
	 * the file as it was after a song is added: read as a path, it came back with a slash less */
	{
		static const char radio[] = "#EXTM3U\nhttp://host/stream.mp3\n../A/one.mp3\nfile:///C:/Music/a.mp3\n";

		put(card, "Radio.m3u8", radio, sizeof radio - 1);
		CHECK(pl_read(card, "Radio", &l) && l.n == 1 && !l.part && !strcmp(l.songs[0], "Music/A/one.mp3"), "a list with addresses: %d songs", l.n);
		CHECK(pl_add(&l, "Music/C/five.mp3") && pl_write(card, "Radio", &l), "a song added to it");
		t = text_of(card, "Radio.m3u8");
		CHECK(!strcmp(t, "#EXTM3U\nhttp://host/stream.mp3\n../A/one.mp3\nfile:///C:/Music/a.mp3\n../C/five.mp3\n"),
		      "the addresses after a song was added:\n%s", t);
		pl_free(&l);
		CHECK(pl_delete(card, "Radio"), "that list deleted");
	}
	/* A computer's large playlist: five thousand songs of the card, each with its note, and
	 * five thousand on the computer's own disk between them. Read, and written back the same */
	{
		const size_t cap = 10000 * 80 + 64;
		char *text = malloc(cap), *back = malloc(cap), path[600];
		size_t len = 0, got = 0;
		FILE *f;

		if (text && back) {
			len += (size_t)snprintf(text + len, cap - len, "#EXTM3U\n");
			for (i = 0; i < 5000; i++)
				len += (size_t)snprintf(text + len, cap - len, "C:\\Music\\Far\\%04d.mp3\n#EXTINF:%d,Song %d\n../Near/%04d.mp3\n", i, 100 + i, i, i);
			put(card, "Large.m3u8", text, len);
			CHECK(pl_read(card, "Large", &l) && l.n == 5000 && !l.part && !strcmp(l.songs[4999], "Music/Near/4999.mp3"),
			      "a large list: %d songs", l.n);
			CHECK(pl_write(card, "Large", &l), "the large list written again");
			pl_free(&l);
			snprintf(path, sizeof path, "%s/" PL_DIR "/Large.m3u8", card);
			if ((f = fopen(path, "rb"))) { got = fread(back, 1, cap, f); fclose(f); }
			CHECK(got == len && !memcmp(text, back, len), "the large list written again is not the file read (%zu bytes for %zu)", got, len);
			CHECK(pl_delete(card, "Large"), "that list deleted");
		}
		free(text);
		free(back);
	}
	/* More playlists than a page lists: the first of them by name, not any of them, and
	 * one name with both ends once */
	{
		char name[PL_NAME + 8], many[64][PL_NAME];
		pl_list none = { 0 };

		for (i = 0; i < 70; i++) {
			snprintf(name, sizeof name, "0 List %02d", 69 - i);
			CHECK(pl_write(card, name, &none), "list %d of seventy", i);
		}
		put(card, "0 List 05.m3u", "#EXTM3U\n", 8);
		n = pl_names(card, many, 64);
		CHECK(n == 64 && !strcmp(many[0], "0 List 00") && !strcmp(many[5], "0 List 05") && !strcmp(many[6], "0 List 06") &&
		      !strcmp(many[63], "0 List 63"), "seventy playlists, sixty-four listed: %d, the first %s, the last %s", n, many[0],
		      many[n > 0 ? n - 1 : 0]);
		for (i = 0; i < 70; i++) {
			snprintf(name, sizeof name, "0 List %02d", i);
			pl_delete(card, name);
		}
	}
	/* A file the card has and will not give (here a folder of its name) is a list not
	 * read: a song added to what was read of it is never written in its place */
	{
		char path[600];

		snprintf(path, sizeof path, "%s/" PL_DIR "/Stuck.m3u8", card);
		if (mkdir(path, 0755) == 0) {
			pl_read(card, "Stuck", &l);
			CHECK(l.part && l.n == 0, "a file that will not be read was taken for a playlist of no songs");
			CHECK(pl_add(&l, "Music/C/five.mp3") && !pl_write(card, "Stuck", &l), "a list that was not read was written");
			pl_free(&l);
			rmdir(path);
		}
	}
	if ((big = malloc((8u << 20) + 64))) {
		static const char line[] = "../A/one.mp3\n";
		struct stat st;
		char path[600];

		for (at = 0; at < (8u << 20) + 32; at += sizeof line - 1) memcpy(big + at, line, sizeof line - 1);
		put(card, "Big.m3u8", big, at);
		free(big);
		CHECK(pl_read(card, "Big", &l) && l.part && l.n == 1, "a file past 8 MB was read whole (%d songs)", l.n);
		CHECK(!pl_write(card, "Big", &l), "a file past 8 MB was written");
		pl_free(&l);
		snprintf(path, sizeof path, "%s/" PL_DIR "/Big.m3u8", card);
		CHECK(stat(path, &st) == 0 && (size_t)st.st_size == at, "the file past 8 MB has changed");
		CHECK(pl_delete(card, "Big"), "that file deleted");
	}
}

int main(void)
{
	char card[128], cmd[300];

	snprintf(card, sizeof card, "/tmp/zyperos-playlist-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s/Music'", card);
	if (system(cmd)) return 2;
	lines();
	files(card);
	names();
	edits(card);
	kept(card);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "playlist-check: %d failed\n", fails); return 1; }
	printf("playlist-check: a line as a song and a song as its line, a list written and read back, a computer's "
	       ".m3u, the favorites apart, the names a playlist can have, a song moved, a playlist renamed and deleted, "
	       "a computer's lines kept through each change, an address no song, a large list read and written the same, "
	       "the first sixty-four of seventy by name, a name in other capitals, a file not read whole left alone\n");
	return 0;
}
