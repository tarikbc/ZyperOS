/* SPDX-License-Identifier: GPL-3.0-only */
/* Whose run the music index's run is (src/mp4d/index.h): each word of a run
 * says the number it was asked for with; a run under way that is asked for
 * again goes on, as the new asker's; the last word, which a new connection
 * hears first, still says the run it was the end of; and the run asked for
 * after it has its own number and its own end.
 *
 * The run's own code (src/mp4d/index.c) with a stand-in for the tags' reader
 * that holds the run in a song while this says so: each step waits for an
 * event, never for a time. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../src/mp4d/index.h"
#include "../src/mp4d/tags.h"
#include "../src/mp4index.h"

/* Reached only when the event never comes */
#define CEILING_S 60

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  cv = PTHREAD_COND_INITIALIZER;
static bool reading, may_read;
static int  reads;

/* The run has something to say */
static void wake(void)
{
	pthread_mutex_lock(&mu);
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&mu);
}

/* The tags' reader (src/mp4d/tags.h): the run stays in the song until it may
 * read */
int tags_of_song(const char *path, tags_song *out)
{
	(void)path;
	memset(out, 0, sizeof *out);
	snprintf(out->title, sizeof out->title, "A Title");
	pthread_mutex_lock(&mu);
	reading = true;
	reads++;
	pthread_cond_broadcast(&cv);
	while (!may_read) pthread_cond_wait(&cv, &mu);
	reading = false;
	pthread_mutex_unlock(&mu);
	return 1;
}

/* One wait on the condition, mu held; false at the ceiling */
static bool wait_more(const struct timespec *until)
{
	return pthread_cond_timedwait(&cv, &mu, until) != ETIMEDOUT;
}

static struct timespec ceiling(void)
{
	struct timespec t;

	clock_gettime(CLOCK_REALTIME, &t);
	t.tv_sec += CEILING_S;
	return t;
}

/* Until the run is in a song */
static bool in_a_song(void)
{
	const struct timespec until = ceiling();
	bool ok = true;

	pthread_mutex_lock(&mu);
	while (!reading && (ok = wait_more(&until))) {}
	pthread_mutex_unlock(&mu);
	return ok;
}

/* Until the run `run` is over: its last word */
static bool ended(unsigned run, index_status *st)
{
	const struct timespec until = ceiling();
	bool ok = true;

	pthread_mutex_lock(&mu);
	while (!(index_take(st, true) && st->end && st->run == run) && (ok = wait_more(&until))) {}
	pthread_mutex_unlock(&mu);
	return ok;
}

int main(void)
{
	char card[128], cmd[400], file[300];
	index_status st = { 0 };
	mi_index ix;

	snprintf(card, sizeof card, "/tmp/zyperos-indexrun-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s/Music/An Artist/An Album' && echo song > '%s/Music/An Artist/An Album/01 One.mp3'",
	         card, card);
	if (system(cmd)) return 2;
	CHECK(!index_take(&st, true), "a run to tell of before one was asked for");

	/* A launcher asks, with its number, and the run is in its one song */
	index_start(card, 5, wake);
	CHECK(in_a_song(), "the run never read the card's song");
	CHECK(index_take(&st, true) && !st.end && st.run == 5 && st.n == 1 && st.done == 0,
	      "the run under way: run %u, %d of %d, end %d", st.run, st.done, st.n, st.end);
	/* That launcher is gone and the next one asks: the same run goes on,
	 * and is the new asker's */
	index_start(card, 9, wake);
	CHECK(index_take(&st, false) && !st.end && st.run == 9, "asked for again while it goes: the asker is told where it "
	      "stands, with its own number (run %u)", st.run);
	pthread_mutex_lock(&mu);
	may_read = true;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&mu);
	CHECK(ended(9, &st), "the run never ended as the new asker's");
	CHECK(st.changed && st.done == 1 && st.n == 1 && st.songs == 1, "its end: %d of %d read, %d songs, changed %d",
	      st.done, st.n, st.songs, st.changed);
	CHECK(reads == 1, "the song was read %d times: the run did not go on, it began again", reads);
	snprintf(file, sizeof file, "%s/Music/" MI_FILE, card);
	CHECK(mi_load(file, &ix) && ix.n == 1 && !strcmp(ix.songs[0].title, "A Title"), "the index it wrote");
	mi_free(&ix);

	/* What a new connection hears first: that end again, still run 9's.
	 * A launcher that asks with 12 does not take it for its own end. */
	CHECK(index_take(&st, true) && st.end && st.run == 9, "the last word, said again, says another run (%u)", st.run);
	index_start(card, 12, wake);
	CHECK(ended(12, &st), "the run asked for after it never ended");
	CHECK(!st.changed && st.n == 0 && st.songs == 1 && reads == 1,
	      "a card that did not change: %d to read, %d songs, changed %d, %d read", st.n, st.songs, st.changed, reads);
	index_stop();

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "indexrun-check: %d failed\n", fails); return 1; }
	printf("indexrun-check: each word of the music index's run says whose it is, a run asked for again goes on as the "
	       "new asker's, and the last word said again is the old run's\n");
	return 0;
}
