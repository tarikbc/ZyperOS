/* SPDX-License-Identifier: GPL-3.0-only */
/* Get Lyrics' run (src/lyrrun.h) against a network that answers by script,
 * as check-mp4art's does: words found are written beside the song as its
 * .lrc; a 404 and an instrumental are songs with none, said to the caller
 * and no failure; a song that has its file already is asked about by nobody;
 * requests keep their gap; a 429 is given its time once and stops the run
 * the second time; three failures in a row stop it as no network; a song's
 * job is made when its turn comes and not before; and a song gone from the
 * library since the run was listed is passed over. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/lyrrun.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* What the stub network says, request by request: a status (0: nothing
 * answered), and with 200 a body */
typedef struct { int http; const char *body; } answer;
static answer   g_script[16];
static int      g_nscript, g_at, g_http = 200, g_nurls;
static char     g_path[1024], g_urls[16][600];
static unsigned g_when[16], g_now;

bool net_get_async(const char *url, const char *path, int timeout_s)
{
	(void)timeout_s;
	if (g_nurls < 16) {
		snprintf(g_urls[g_nurls], sizeof g_urls[0], "%s", url);
		g_when[g_nurls++] = g_now;
	}
	snprintf(g_path, sizeof g_path, "%s", path);
	return true;
}

int net_async_poll(void)
{
	answer a = g_at < g_nscript ? g_script[g_at] : (answer){ 0, NULL };
	FILE *f;

	g_at++;
	g_http = a.http;
	if (a.http != 200) return -1;
	if ((f = fopen(g_path, "wb"))) { fputs(a.body ? a.body : "", f); fclose(f); }
	return 1;
}

int net_async_http(void) { return g_http; }
void net_async_abort(void) { }

static char g_dir[200];

static void job(lyrrun_job *j, const char *name)
{
	memset(j, 0, sizeof *j);
	snprintf(j->song, sizeof j->song, "Music/A/B/%s.mp3", name);
	snprintf(j->title, sizeof j->title, "%s", name);
	snprintf(j->artist, sizeof j->artist, "Low Tide");
	snprintf(j->album, sizeof j->album, "First Light");
	j->seconds = 236;
	snprintf(j->lrc, sizeof j->lrc, "%s/%s.lrc", g_dir, name);
	remove(j->lrc);
}

/* The check's library: the songs a run may be over, and how many jobs were
 * made of them */
static lyrrun_job *g_lib;
static int         g_nlib, g_made;

/* A song's job when its turn comes (lyrrun_job_fn): false for one that is
 * no song of the library */
static bool job_of(const char *song, lyrrun_job *out)
{
	int i;

	for (i = 0; i < g_nlib; i++)
		if (!strcmp(g_lib[i].song, song)) {
			*out = g_lib[i];
			g_made++;
			return true;
		}
	return false;
}

/* A run over the first `n` of `j`, by their paths, as the launcher begins one */
static bool begin(lyrrun_job *j, int n, const char *reply, const char *base, const char *no_network, const char *busy)
{
	lyrrun_list l = { 0 };
	bool ok;
	int i;

	g_lib = j;
	g_nlib = n;
	g_made = 0;
	for (i = 0; i < n; i++)
		if (!lyrrun_list_add(&l, j[i].song)) return false;
	ok = lyrrun_begin(&l, job_of, reply, base, no_network, busy);
	CHECK(l.n == 0 && !l.song, "the list is the caller's still after a run was begun over it");
	return ok;
}

static void script(const answer *a, int n)
{
	memcpy(g_script, a, sizeof *a * (size_t)n);
	g_nscript = n;
	g_at = g_nurls = 0;
}

/* The run to its end on a clock that goes on `step` ms a pass; the songs it
 * said have no words, joined with a comma */
static void run(lyrrun_status *st, unsigned step, char *none, size_t nn)
{
	int guard = 0;

	none[0] = '\0';
	for (;;) {
		int going = lyrrun_step(g_now);

		lyrrun_status_get(st);
		if (st->none[0]) { strncat(none, st->none, nn - strlen(none) - 1); strncat(none, ",", nn - strlen(none) - 1); }
		if (!going || ++guard > 100000) break;
		g_now += step;
	}
}

static bool file_has(const char *path, const char *want)
{
	char text[400] = "";
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(text, 1, sizeof text - 1, f);
	text[n] = '\0';
	fclose(f);
	return !strcmp(text, want);
}

int main(void)
{
	static const char SYNCED[] = "{\"instrumental\":false,\"plainLyrics\":\"Kettle on\\n\",\"syncedLyrics\":\"[00:08.00] Kettle on\"}";
	static const char PLAIN[] = "{\"instrumental\":false,\"plainLyrics\":\"Map is folded\\n\",\"syncedLyrics\":null}";
	static const char INSTR[] = "{\"instrumental\":true,\"plainLyrics\":null,\"syncedLyrics\":null}";
	lyrrun_job j[5];
	lyrrun_status st;
	char reply[260], cmd[300], none[600];
	FILE *f;

	snprintf(g_dir, sizeof g_dir, "/tmp/zyperos-lyrrun-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s'", g_dir);
	if (system(cmd)) return 2;
	snprintf(reply, sizeof reply, "%s/reply.json", g_dir);

	/* Five songs: found with times, found plain, not in LRCLIB, an
	 * instrumental, and one that has its file already */
	job(&j[0], "First Light"); job(&j[1], "Open Road"); job(&j[2], "Home Again"); job(&j[3], "Seedling"); job(&j[4], "Salt Air");
	if ((f = fopen(j[4].lrc, "wb"))) { fputs("[00:01.00] Mine\n", f); fclose(f); }
	script((answer[]){ { 200, SYNCED }, { 200, PLAIN }, { 404, NULL }, { 200, INSTR } }, 4);
	g_now = 1000;
	CHECK(begin(j, 5, reply, "http://lrclib.test/api/get", "no network", "busy"), "a run of five did not begin");
	run(&st, 50, none, sizeof none);
	CHECK(st.done == 5 && st.n == 5 && st.found == 2 && st.missing == 2 && st.failed == 0 && st.had == 1 && !st.problem[0],
	      "five songs: %d done, %d found, %d missing, %d failed, %d had, '%s'", st.done, st.found, st.missing, st.failed, st.had, st.problem);
	CHECK(file_has(j[0].lrc, "[00:08.00] Kettle on\n"), "the synced words were not written as the song's .lrc");
	CHECK(file_has(j[1].lrc, "Map is folded\n"), "the plain words were not written");
	CHECK(access(j[2].lrc, F_OK) != 0 && access(j[3].lrc, F_OK) != 0, "a song with no words got a file");
	CHECK(file_has(j[4].lrc, "[00:01.00] Mine\n"), "a song's own file was written over");
	CHECK(!strcmp(none, "Music/A/B/Home Again.mp3,Music/A/B/Seedling.mp3,"), "the songs with no words, said once each: %s", none);
	CHECK(g_nurls == 4, "%d requests for four songs to ask about", g_nurls);
	CHECK(strstr(g_urls[0], "http://lrclib.test/api/get?track_name=First%20Light&artist_name=Low%20Tide&album_name=First%20Light&duration=236"),
	      "the first request: %s", g_urls[0]);
	CHECK(g_when[1] - g_when[0] >= LR_GAP_MS && g_when[2] - g_when[1] >= LR_GAP_MS && g_when[3] - g_when[2] >= LR_GAP_MS,
	      "requests closer than their gap: %u %u %u", g_when[1] - g_when[0], g_when[2] - g_when[1], g_when[3] - g_when[2]);
	CHECK(access(reply, F_OK) != 0, "a reply was left behind");

	/* Asked to slow down once: given its time, then the same song again */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 429, NULL }, { 200, SYNCED }, { 200, PLAIN } }, 3);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(st.found == 2 && st.failed == 0 && !st.problem[0] && g_nurls == 3, "a 429 once: %d found, %d requests, '%s'", st.found, g_nurls, st.problem);
	CHECK(g_when[1] - g_when[0] >= LR_BUSY_MS, "asked again %u ms after a 429", g_when[1] - g_when[0]);
	/* ...twice for one song: the run stops and says so */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 429, NULL }, { 429, NULL }, { 200, PLAIN } }, 3);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "busy") && st.found == 0 && g_nurls == 2, "a 429 twice: '%s', %d requests", st.problem, g_nurls);

	/* Three with no answer in a row: the network has gone */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C"); job(&j[3], "D");
	script((answer[]){ { 0, NULL }, { 500, NULL }, { 0, NULL }, { 200, SYNCED } }, 4);
	CHECK(begin(j, 4, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "no network") && st.failed == 3 && st.done == 3 && g_nurls == 3 && !none[0],
	      "three failures: '%s', %d failed, %d requests", st.problem, st.failed, g_nurls);
	/* A failure between answers is one failure, and the run goes on */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 0, NULL }, { 404, NULL }, { 200, SYNCED } }, 3);
	CHECK(begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!st.problem[0] && st.failed == 1 && st.missing == 1 && st.found == 1, "one failure in three: %d %d %d", st.failed, st.missing, st.found);
	/* A reply that is none of LRCLIB's (a network's own page) is no answer: a failure,
	 * and the song is not said to have no words */
	job(&j[0], "A"); job(&j[1], "B");
	script((answer[]){ { 200, "<html>Sign in to this network</html>" }, { 200, SYNCED } }, 2);
	CHECK(begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(st.failed == 1 && st.found == 1 && st.missing == 0 && !none[0] && access(j[0].lrc, F_OK) != 0,
	      "another page for a reply: %d failed, %d missing, said none: '%s'", st.failed, st.missing, none);
	/* A song with no artist is asked about by nobody */
	job(&j[0], "A");
	j[0].artist[0] = '\0';
	script((answer[]){ { 200, SYNCED } }, 1);
	CHECK(begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(g_nurls == 0 && st.missing == 1 && st.done == 1, "a song with no artist: %d requests", g_nurls);
	CHECK(!begin(j, 0, reply, "x", "", ""), "a run of no songs began");
	lyrrun_cancel();

	/* A job is made when its song's turn comes, one at a time: none as the
	 * run begins, and none for a song the run was stopped before */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 200, SYNCED }, { 200, PLAIN }, { 200, SYNCED } }, 3);
	CHECK(begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy") && g_made == 0, "%d jobs made as the run began", g_made);
	lyrrun_step(g_now);
	CHECK(g_made == 1, "%d jobs made at the first song's turn", g_made);
	while (lyrrun_step(g_now += 500)) {
		lyrrun_status_get(&st);
		if (st.done >= 2) break;
	}
	CHECK(g_made == 2, "%d jobs made with two songs done", g_made);
	lyrrun_cancel();
	lyrrun_status_get(&st);
	CHECK(g_made == 2 && access(j[2].lrc, F_OK) != 0, "a job made, or words written, for a song after the run was stopped");
	/* A song gone from the library since the run was listed is passed over:
	 * asked about by nobody, and no failure */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 200, SYNCED }, { 200, PLAIN } }, 2);
	{
		lyrrun_list l = { 0 };

		g_lib = j;
		g_nlib = 3;
		g_made = 0;
		CHECK(lyrrun_list_add(&l, j[0].song) && lyrrun_list_add(&l, "Music/A/B/Gone.mp3") && lyrrun_list_add(&l, j[2].song) && l.n == 3,
		      "a list of three");
		CHECK(lyrrun_begin(&l, job_of, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	}
	run(&st, 500, none, sizeof none);
	CHECK(st.done == 3 && st.n == 3 && st.found == 2 && !st.missing && !st.failed && !st.had && !st.problem[0] && g_nurls == 2 && !none[0],
	      "a song gone from the library: %d done, %d found, %d missing, %d failed, %d requests", st.done, st.found, st.missing, st.failed, g_nurls);
	{
		lyrrun_list l = { 0 };

		CHECK(lyrrun_list_add(&l, j[0].song) && !lyrrun_begin(&l, NULL, reply, "x", "", "") && l.n == 0 && !l.song,
		      "a run with nobody to make its jobs began, or kept no hold of its list");
		lyrrun_list_free(&l);
	}

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "lyrrun-check: %d failed\n", fails); return 1; }
	printf("lyrrun-check: words written as the song's .lrc, a 404 and an instrumental said and no failure, a song's own "
	       "file left alone, the gap kept, a 429 waited for once, three failures stop the run, a job made at its song's turn, "
	       "a song gone from the library passed over\n");
	return 0;
}
