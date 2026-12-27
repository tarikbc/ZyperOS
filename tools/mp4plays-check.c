/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's record of what was played (src/mp4plays.h): a song started is
 * counted and dated; the record saved is the record loaded; the songs last
 * started come newest first and the songs started most come the most first,
 * a tie to the one started last; a file cut short keeps its whole lines and
 * a foreign one is no record; a song on many lines is in it once, on a large
 * card too; and a record that was not read whole is never written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/mp4plays.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

int main(void)
{
	char file[128];
	mp_plays p = { 0 }, q;
	int out[8], n;
	FILE *f;

	snprintf(file, sizeof file, "/tmp/zyperos-mp4plays-check-%ld.tsv", (long)getpid());
	CHECK(!mp_load(file, &q) && q.n == 0, "a record that is not there was loaded");
	CHECK(mp_bump(&p, "Music/A/one.mp3", 100) && mp_bump(&p, "Music/B/two words.mp3", 200) &&
	      mp_bump(&p, "Music/A/one.mp3", 300) && mp_bump(&p, "Music/C/tr\xc3\xaas.mp3", 250) && p.n == 3,
	      "three songs started: %d in the record", p.n);
	CHECK(p.plays[0].count == 2 && p.plays[0].last == 300, "the song started twice: %d times, last %lld", p.plays[0].count, p.plays[0].last);
	CHECK(!mp_bump(&p, "", 1) && !mp_bump(&p, NULL, 1) && !mp_bump(&p, "Music/a\nb.mp3", 1) && p.n == 3, "no song was counted");
	n = mp_recent(&p, out, 8);
	CHECK(n == 3 && out[0] == 0 && out[1] == 2 && out[2] == 1, "the last started, newest first: %d %d %d", out[0], out[1], out[2]);
	n = mp_most(&p, out, 8);
	CHECK(n == 3 && out[0] == 0 && out[1] == 2 && out[2] == 1, "the most started, a tie to the last: %d %d %d", out[0], out[1], out[2]);
	CHECK(mp_recent(&p, out, 2) == 2 && mp_most(&p, out, 0) == 0, "no more than asked for");
	CHECK(mp_save(file, &p) && mp_load(file, &q) && q.n == 3, "the record saved is not the record loaded");
	if (q.n == 3)
		CHECK(!strcmp(q.plays[1].song, "Music/B/two words.mp3") && q.plays[0].count == 2 && q.plays[2].last == 250,
		      "a line came back changed");
	mp_free(&q);
	/* Cut short: its whole lines stand, the cut one does not */
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\t3\t50\tMusic/A/one.mp3\nplay\t1\t60\tMusic/B/tw", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 1 && q.plays[0].count == 3, "a file cut short: %d lines", q.n);
	mp_free(&q);
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music index 1\nplay\t3\t50\tMusic/A/one.mp3\n", f); fclose(f); }
	CHECK(!mp_load(file, &q) && q.n == 0, "another file was taken for the record");
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\tx\t50\tMusic/A/one.mp3\nplay\t0\t5\tMusic/z.mp3\nplay\t2\t70\t\nplay\t2\t70\tMusic/ok.mp3\n", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 1 && !strcmp(q.plays[0].song, "Music/ok.mp3"), "bad lines are passed over: %d kept", q.n);
	mp_free(&q);
	/* A song on two lines is in the record once */
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\t2\t70\tMusic/a.mp3\nplay\t3\t90\tMusic/a.mp3\nplay\t1\t80\tMusic/b.mp3\n", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 2 && q.plays[0].count == 5 && q.plays[0].last == 90, "a song on two lines: %d in the record", q.n);
	mp_free(&q);
	/* ...at the place of its first line, the others' places kept, however its lines lie among them */
	f = fopen(file, "wb");
	if (f) {
		fputs("ZyperOS music plays 1\nplay\t2\t70\tMusic/m.mp3\nplay\t1\t80\tMusic/z.mp3\nplay\t3\t90\tMusic/m.mp3\n"
		      "play\t4\t10\tMusic/a.mp3\nplay\t2\t95\tMusic/z.mp3\nplay\t1\t60\tMusic/m.mp3\n", f);
		fclose(f);
	}
	CHECK(mp_load(file, &q) && q.n == 3 && !q.part && !strcmp(q.plays[0].song, "Music/m.mp3") && q.plays[0].count == 6 &&
	      q.plays[0].last == 90 && !strcmp(q.plays[1].song, "Music/z.mp3") && q.plays[1].count == 3 && q.plays[1].last == 95 &&
	      !strcmp(q.plays[2].song, "Music/a.mp3") && q.plays[2].count == 4, "songs on lines apart: %d in the record", q.n);
	mp_free(&q);
	/* A large card's record, every song on two lines: each once, in the order of the first */
	f = fopen(file, "wb");
	if (f) {
		int i, pass;

		fputs("ZyperOS music plays 1\n", f);
		for (pass = 0; pass < 2; pass++)
			for (i = 0; i < 20000; i++) fprintf(f, "play\t%d\t%d\tMusic/Artist %d/Album/%05d song.mp3\n", pass + 1, 100 + pass, i % 97, (i * 7919) % 20000);
		fclose(f);
	}
	CHECK(mp_load(file, &q) && q.n == 20000 && !q.part, "twenty thousand songs on two lines each: %d in the record", q.n);
	if (q.n == 20000)
		CHECK(q.plays[0].count == 3 && q.plays[0].last == 101 && strstr(q.plays[0].song, "/00000 song.mp3") &&
		      q.plays[19999].count == 3 && strstr(q.plays[1].song, "/07919 song.mp3"), "their counts or their order: %s %d",
		      q.plays[1].song, q.plays[0].count);
	mp_free(&q);
	/* A line with a byte that is no text, a line of five thousand bytes and a computer's line
	 * ends: the lines after them are in the record all the same */
	f = fopen(file, "wb");
	if (f) {
		static const char DAMAGED[] = "play\t1\t10\tMusic/b\0d.mp3\n";
		char name[5200];

		memset(name, 'x', sizeof name - 1);
		name[sizeof name - 1] = '\0';
		fputs("ZyperOS music plays 1\r\nplay\t2\t70\tMusic/a.mp3\r\n", f);
		fwrite(DAMAGED, 1, sizeof DAMAGED - 1, f);
		fprintf(f, "play\t4\t30\tMusic/%s.mp3\n", name);
		fputs("play\t3\t90\tMusic/c.mp3\n", f);
		fclose(f);
	}
	CHECK(mp_load(file, &q) && !q.part && q.n == 3 && !strcmp(q.plays[0].song, "Music/a.mp3") && q.plays[0].count == 2 &&
	      strlen(q.plays[1].song) == 5199 + 10 && !strcmp(q.plays[2].song, "Music/c.mp3") && q.plays[2].count == 3,
	      "a damaged line among good ones: %d in the record", q.n);
	mp_free(&q);
	/* A count at the most a count can be stays there */
	CHECK(mp_bump(&q, "Music/a.mp3", 5), "a song counted");
	q.plays[0].count = 2147483647;
	CHECK(mp_bump(&q, "Music/a.mp3", 6) && q.plays[0].count == 2147483647 && q.plays[0].last == 6, "a count past the most: %d", q.plays[0].count);
	mp_free(&q);
	/* No file is no record, and one may be written. A file that is there and will not be
	 * read (here a folder of that name) is a record not read whole: never written over */
	unlink(file);
	CHECK(!mp_load(file, &q) && !q.part && mp_bump(&q, "Music/a.mp3", 5) && mp_save(file, &q), "no file: a record could not be begun");
	mp_free(&q);
	unlink(file);
	if (mkdir(file, 0755) == 0) {
		char other[200];

		snprintf(other, sizeof other, "%s.other", file);
		CHECK(!mp_load(file, &q) && q.part && q.n == 0, "a file that will not be read was taken for no record");
		CHECK(mp_bump(&q, "Music/a.mp3", 5) && !mp_save(other, &q) && access(other, F_OK) != 0, "a record not read whole was written");
		mp_free(&q);
		rmdir(file);
	}
	mp_free(&p);
	unlink(file);
	if (fails) { fprintf(stderr, "mp4plays-check: %d failed\n", fails); return 1; }
	printf("mp4plays-check: a song started is counted and dated, saved and loaded, newest first and most first, "
	       "a cut file's whole lines, a foreign file no record, a song on many lines once, twenty thousand songs, "
	       "a record not read whole never written\n");
	return 0;
}
