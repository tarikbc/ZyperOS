/* SPDX-License-Identifier: GPL-3.0-only */
/* mp4d: the engine half of MP4, ZyperOS's media player
 * (once the audio player Muse, before it played video).
 *
 * A daemon over a Unix socket - the Diatom relationship again, and for the
 * same reason: an engine that does one thing, with the policy in the launcher.
 * This half decodes, plays, seeks and says where it is. It knows files and
 * transport and nothing else: not what an album is, not what a book is, not
 * what should play next. Those are zyperos.elf's, because that is where the
 * screen and the frame loop are.
 *
 * Separate from the launcher so that music survives the launcher restarting,
 * which is the one argument for a second process that did not go stale when
 * the launcher grew worker threads.
 *
 * THE PROTOCOL, one line each way, tab-separated key=value after a verb:
 *
 *   in   PLAY    path=  [at=]  [speed=]   open and play, from `at` seconds;
 *                [paused=1]                  or open there and hold it, paused,
 *                                            no sound (MP4's resume, 11.67)
 *                [sound=]  [subs=]           the streams to hear and to read the
 *                                            words of, -1 or none said for the
 *                                            file's own first sound and no words
 *        SOUND   stream=                     another sound track of what is open,
 *        SUBS    stream=                     another text track, or -1
 *        PAUSE | RESUME | STOP
 *        SEEK    at=
 *        SPEED   x=                          0.5-2.0, pitch preserved
 *        WIND    x=                          a video rewound (below 0) or run
 *                                            forward, x of its seconds a second,
 *                                            with no sound; 0 plays or holds on
 *                                            from there
 *        STEP    by=1|-1                     paused: the picture after, or before
 *        SINK    device=                     an ALSA name; "default" is dmix
 *        CHANNELS mode=                      stereo | mono | left | right
 *        EQ      bands=  live=1|0            the equalizer's five bands, dB
 *                                            ("5,2,0,0,1"; all 0 flat), and
 *                                            whether its page is open
 *        STATUS
 *        VIDEO   show=1|0                    whether anyone is watching: frames
 *                                            are decoded only while one is
 *        BANDS   on=1|0                      whether anyone is looking at bars:
 *                                            the sound is measured only while
 *                                            one is (bands.h)
 *        COVER   path=  base=                write path's picture to base.jpg|png
 *        ARTIST  dir=                        who a folder of tracks is by
 *        LENGTH  dir=                        how long a folder of tracks plays
 *        INDEX   card=  run=                 read every song's tags (index.h);
 *                                            run is the asker's number for it
 *        INDEX   stop=1                      stop that run
 *   out  READY   proto=12                    3 added CHANNELS, 4 VIDEO, 5 EQ, 6 BANDS,
 *                                            7 PLAY paused=1, 8 INDEX's run,
 *                                            9 SOUND and SUBS, 10 PLAY's optional
 *                                            play= echoed in STATE, ERROR and END,
 *                                            12 WIND and STEP (11 is given, and not here)
 *        INDEX   done= n= songs= end= changed= run= videos=
 *                                            where the run stands; the last one
 *                                            again to each new connection
 *        CHANNELS mode=                      the mix in force, after each CHANNELS
 *        STATE   state=playing|paused|stopped  path=
 *        META    title= artist= album= len= chapters= video=WxH|0
 *        CHAPTER i= at= title=                 one per chapter, after META
 *        POS     at= len=                      about once a second while playing
 *        BANDS   v=                            32 levels of what is heard, two hex
 *                                              digits each, 30 times a second
 *                                              while playing and asked for
 *        SUB     path=  stream=  at=  for=  text=       words of the text track, as the
 *                                              picture reaches them (some again
 *                                              after a seek); 0x1f for a line's
 *                                              end, `for` 0 when not said
 *        END     path=                         the file ran out by itself
 *        SINK    device=                       the one in use, after each SINK
 *                                              and on STATUS; "default" when a
 *                                              device would not open
 *        ERROR   why= path=                    it would not open, or could not be
 *                                              read to its end (a card pulled out)
 *        COVER   base=  file=                  what was written; "" if nothing
 *        ARTIST  dir=  name=                   from the tags; "" if no clear
 *                                              answer (tags.h)
 *        LENGTH  dir=  s=                      its tracks' lengths summed, 0 if
 *                                              none could be read (tags.h)
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "bands.h"
#include "cover.h"
#include "dec.h"
#include "far.h"
#include "index.h"
#include "../eqdsp.h"
#include "pcm.h"
#include "../mixbus.h"
#include "tags.h"
#include "vid.h"
#include "snap.h"

#define SOCK_PATH "/tmp/mp4d.sock"
#define PATH_MAX_ 1024
#define CHUNK     1024                   /* frames per write: ~21 ms */

typedef enum { ST_STOPPED, ST_PLAYING, ST_PAUSED } st;
typedef enum { C_NONE, C_PLAY, C_PAUSE, C_RESUME, C_STOP, C_SEEK, C_SPEED,
               C_SINK, C_SOUND, C_SUBS, C_WIND, C_STEP } cmd;

/* Everything the two threads share, under one lock. The player thread owns
 * the decoder and the output; the main thread owns the socket. Neither
 * touches the other's. */
static struct {
	pthread_mutex_t mu;
	pthread_cond_t  cv;

	st     state;
	unsigned play;                    /* the launcher's identifier for this PLAY */
	char   path[PATH_MAX_];
	double heard, len, speed;
	double wind;                      /* the rate a video winds at, 0 none */
	bool   step;                      /* a STEP whose picture is not out yet */
	int    sound;                     /* the stream asked for, -1 the file's first */
	int    heard_si;                  /* ...and the one that plays */
	/* What the file says about itself, copied out when it opens so the
	 * socket thread never reaches into the decoder the player thread is
	 * using. 256 chapters is more than any book this card will carry. */
	char   title[256], artist[256], album[256];
	int    nch;
	int    vw, vh;                    /* the picture's size; 0 for sound alone */
	double ch_at[256];
	char   ch_title[256][96];
	bool   at_place;    /* a PLAY that started part way, nothing given yet */
	bool   client;               /* a launcher listens */
	bool   opening;              /* a PLAY of a file far away, not open yet (reopen) */
	int    ev_meta, ev_end, ev_state, ev_sink, ev_at;   /* for the main thread to announce */
	char   ev_err[160];
	char   sink[128];                 /* g_dev, for the main thread to report */
} S = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER,
        .sink = "default", .sound = -1 };

/* Commands waiting for the player thread, in order.
 *
 * A QUEUE, and not the single slot this started as. The slot let a second
 * command replace the first before the player had taken it, which was meant
 * for the case where it is right - two seeks, only the last matters - and was
 * wrong for every other pair: PLAY then SPEED sent together lost the PLAY, and
 * the book never started. Found by doing exactly that on 2026-09-18.
 *
 * So repeats of the SAME verb still merge, where the newest is the only one
 * that means anything - SEEK, SPEED, SINK, SOUND, SUBS - and everything else waits its turn. */
#define QCAP 16
typedef struct { cmd c; char path[PATH_MAX_]; char dev[128]; double at, speed; bool paused; int sound, subs; unsigned play; } qcmd;
static qcmd Q[QCAP];
static int  q_head, q_len;               /* under S.mu */

static void q_push(const qcmd *in)
{
	int last = (q_head + q_len - 1) % QCAP;

	if (q_len > 0 && Q[last].c == in->c &&
	    (in->c == C_SEEK || in->c == C_SPEED || in->c == C_SINK || in->c == C_SOUND || in->c == C_SUBS || in->c == C_WIND)) {
		Q[last] = *in;
		return;
	}
	if (q_len == QCAP) { q_head = (q_head + 1) % QCAP; q_len--; }  /* drop the oldest */
	Q[(q_head + q_len) % QCAP] = *in;
	q_len++;
}

static int   g_wake[2] = { -1, -1 };   /* player -> main: something to say */
static dec  *g_dec;                    /* player thread only */
static char  g_dev[128] = "default";   /* player thread only */
static volatile sig_atomic_t g_quit;
/* Whether the launcher is showing bars: BANDS on=1. Set by the socket
 * thread and read by it; nothing is measured while it is 0. */
static int g_bands_on;

/* Which ears hear what, for a listener who hears with one: CHANNELS, as
 * Diatom has it. Set by the socket thread, read by the player once a chunk;
 * one int, so nothing tears. The launcher decides per output and never asks
 * a speaker for one side. */
enum { CH_STEREO, CH_MONO, CH_LEFT, CH_RIGHT, CH_COUNT };
static const char *const CHANNELS_NAME[CH_COUNT] = { "stereo", "mono", "left", "right" };
static volatile sig_atomic_t g_channels = CH_STEREO;

/* Each output channel a mix of the two inputs, out_l = m[0] * l + m[1] * r
 * and out_r = m[2] * l + m[3] * r. Mono is the average, not the sum, which
 * would clip. A change walks the weights over 10 ms rather than jumping:
 * stereo to one side otherwise cuts the other off in a sample, a click in
 * that ear, mid-song. */
static const float CHANNEL_MIX[CH_COUNT][4] = {
	[CH_STEREO] = { 1.0f, 0.0f, 0.0f, 1.0f },
	[CH_MONO]   = { 0.5f, 0.5f, 0.5f, 0.5f },
	[CH_LEFT]   = { 0.5f, 0.5f, 0.0f, 0.0f },
	[CH_RIGHT]  = { 0.0f, 0.0f, 0.5f, 0.5f },
};
#define MIX_STEP (1.0f / (DEC_RATE / 100))    /* a whole step in 10 ms */

static int16_t clamp16(float v)
{
	return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)v;
}

/* `n` frames of `buf`, mixed in place. Player thread only. In stereo with no
 * change still under way, it leaves the samples as they are. */
static void mix_channels(int16_t *buf, int n)
{
	static float mix[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
	int c = g_channels, i, k;
	const float *target = CHANNEL_MIX[c >= 0 && c < CH_COUNT ? c : CH_STEREO];

	if (c == CH_STEREO && !memcmp(mix, target, sizeof mix)) return;
	for (i = 0; i < n; i++) {
		float l = buf[i * 2], r = buf[i * 2 + 1];

		for (k = 0; k < 4; k++) {
			if (mix[k] > target[k]) {
				mix[k] -= MIX_STEP;
				if (mix[k] < target[k]) mix[k] = target[k];
			} else if (mix[k] < target[k]) {
				mix[k] += MIX_STEP;
				if (mix[k] > target[k]) mix[k] = target[k];
			}
		}
		buf[i * 2]     = clamp16(mix[0] * l + mix[1] * r);
		buf[i * 2 + 1] = clamp16(mix[2] * l + mix[3] * r);
	}
}

/* The equalizer (src/eqdsp.h): the bands EQ last gave, set by the socket
 * thread and taken by the player at its next chunk, where the gains move to
 * them over 20 ms; flat is no filter at all. Five bytes and a count the
 * socket thread bumps after writing them, so the player never takes a half
 * written set: it reads the count, the bands, and the count again. */
static int8_t g_eq_want[EQ_BANDS];
static volatile unsigned g_eq_gen;
static int g_gain_want;            /* the volume boost's gain, dB: the socket writes, the player reads */
/* While the Equalizer page is open the player keeps only about this much
 * queued, so a step is heard in under a tenth of a second (EQ live=1); the
 * 200 ms the device holds otherwise is for a busy game, and no game runs
 * while the page is up */
static volatile sig_atomic_t g_eq_live;
#define EQ_LIVE_FRAMES (DEC_RATE * 60 / 1000)

static void eq_follow(eq_state *e, int16_t *buf, int n)
{
	static unsigned took = (unsigned)-1;
	unsigned a = __atomic_load_n(&g_eq_gen, __ATOMIC_ACQUIRE);

	/* Odd: the socket thread is writing them; taken at the next chunk */
	if (a != took && !(a & 1)) {
		int8_t db[EQ_BANDS];

		memcpy(db, g_eq_want, sizeof db);
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&g_eq_gen, __ATOMIC_RELAXED) == a) {
			eq_set(e, db);
			took = a;
		}
	}
	{
		/* One output for the game and the music: the boost goes on the two
		 * together there (src/mixbus.c), and on neither before */
		const int db = __atomic_load_n(&g_gain_want, __ATOMIC_RELAXED);

		eq_gain(e, pcm_boost(db) ? 0 : legacy_db(db));
	}
	eq_run(e, buf, n);
}

/* The page open: no more than EQ_LIVE_FRAMES queued before the next chunk
 * goes in, waited for in steps of 5 ms, never more than the queue's own
 * length; the lock is not held */
static void eq_live_wait(void)
{
	int waited = 0;

	while (g_eq_live && !g_quit && waited < 200 && pcm_queued() > EQ_LIVE_FRAMES) {
		struct timespec ts = { 0, 5 * 1000000L };

		nanosleep(&ts, NULL);
		waited += 5;
	}
}

static void wake(void)
{
	char b = 1;
	if (write(g_wake[1], &b, 1) < 0) { /* full is fine: a wake is pending */ }
}

static void say(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "mp4d: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

/* ---- the player thread -------------------------------------------------- */

/* The queue thrown away, and the bars' copy of it with it (bands.h): what
 * was written before a pause or a seek is never heard, so never measured */
static void drop(void)
{
	pcm_drop();
	bands_drop();
}

/* ...and the music with it: a pause, a stop */
static void rest(void)
{
	drop();
	pcm_rest();
}

/* A game stays at Game Volume between songs, even if the player must
 * skip a broken track. A video, or a player without a launcher to ask
 * for the next track, has no such handover. */
static void finish(void)
{
	if (S.vw || !S.client) pcm_rest();
	S.state = ST_STOPPED;
	S.ev_state = 1;
}

static void fail(const char *why)
{
	snprintf(S.ev_err, sizeof S.ev_err, "%s", why);
	finish();
	wake();
}

/* A file from far away (far.h) waits for the network, and a command that came
 * meanwhile does not wait behind it: the read ends (g_cut), the command has
 * its turn, and what still plays then is opened again at its place. A PLAY
 * that is not open yet is ended by another or a STOP alone, since a PAUSE of
 * what does not play yet says nothing. Read with no lock: a word late is the
 * next look, five milliseconds on. */
static bool g_cut, g_first;              /* player thread only */
/* A PLAY whose sound waits for its picture (vid_ready). The sound opened first
 * and went on alone, and the picture began behind it: a file this CPU just
 * keeps up with, 1080p, showed a few pictures a second until it had caught up,
 * seconds later. A seek does not wait: it has the pictures on its way. */
static bool g_await;                     /* player thread only */
static bool cut_now(void *ctx)
{
	const int n = __atomic_load_n(&q_len, __ATOMIC_RELAXED);

	(void)ctx;
	if (g_quit) return g_cut = true;
	for (int i = 0; i < n; i++) {
		const cmd c = Q[(q_head + i) % QCAP].c;

		if (!g_first || c == C_PLAY || c == C_STOP) return g_cut = true;
	}
	return false;
}

/* Open S.path at `at`, replacing whatever is open. Called with the lock held;
 * opening is a few milliseconds and nothing else is waiting on it. One that
 * is far away takes as long as its network does, so the lock is let go. */
static int reopen(double at)
{
	const bool away = far_is(S.path);
	char err[160], path[PATH_MAX_];

	dec_close(g_dec);
	g_dec = NULL;
	g_cut = false;
	snprintf(path, sizeof path, "%s", S.path);
	S.opening = away && g_first;
	if (away) pthread_mutex_unlock(&S.mu);
	g_dec = dec_open(path, at, S.speed, S.sound, err, sizeof err);
	if (away) pthread_mutex_lock(&S.mu);
	S.opening = false;
	if (g_cut) {
		dec_close(g_dec);
		g_dec = NULL;
		S.heard = at;
		return 0;
	}
	if (!g_dec) { vid_close(); fail(err); return 0; }
	S.len = dec_len(g_dec);
	S.heard = at;
	S.heard_si = dec_sound(g_dec);
	/* The picture to the same place. vid_sync leaves a picture alone that is
	 * already there, so a pause and resume, which reopens the sound, does
	 * not make the video seek. */
	if (dec_video(g_dec, &S.vw, &S.vh)) vid_sync(S.path, at, S.play);
	else                                vid_close();
	return 1;
}

static void snapshot(void)
{
	int i;

	snprintf(S.title, sizeof S.title, "%s", dec_tag(g_dec, "title"));
	snprintf(S.artist, sizeof S.artist, "%s", dec_tag(g_dec, "artist"));
	/* The album's artist when the track has none of its own, which is how
	 * every rip on the first card was tagged: TPE2 filled, TPE1 empty. On a
	 * compilation the two differ and the track's own wins, as it should. */
	if (!S.artist[0])
		snprintf(S.artist, sizeof S.artist, "%s", dec_tag(g_dec, "album_artist"));
	snprintf(S.album, sizeof S.album, "%s", dec_tag(g_dec, "album"));
	S.nch = dec_chapters(g_dec);
	if (S.nch > 256) S.nch = 256;
	for (i = 0; i < S.nch; i++) {
		S.ch_at[i] = dec_chapter_at(g_dec, i);
		snprintf(S.ch_title[i], sizeof S.ch_title[i], "%s",
		         dec_chapter_title(g_dec, i));
	}
}

/* The shared output has this player: connected before, or now. Without one
 * the output is the player's own, open since it started. A connection is
 * made again when a failed output cut it, or its worker ended; to the worker
 * a new one is a reason to try a failed device again. */
static bool out_ready(void)
{
	if (!mix_enabled() || (pcm_is_open() && !pcm_lost())) return true;
	return pcm_open(g_dev);
}

static void handle(const qcmd *q)
{
	static const char *const names[] = { "none", "PLAY", "PAUSE", "RESUME", "STOP",
	                                     "SEEK", "SPEED", "SINK", "SOUND", "SUBS", "WIND", "STEP" };

	if (q->c != C_NONE)
		pcm_note("%s%s%s", names[q->c], q->c == C_SINK ? " " : "",
		         q->c == C_SINK ? q->dev : "");
	S.step = false;
	/* A winding ends where it is, with whatever is asked that moves or
	 * holds the film */
	if (S.wind != 0 && q->c != C_WIND && q->c != C_SINK && q->c != C_SUBS) {
		S.heard = vid_wind_at();
		S.wind = 0;
		vid_wind(0, S.heard, S.len);
	}
	switch (q->c) {
	case C_NONE:
		break;
	case C_WIND:
		if (S.state == ST_STOPPED || !S.vw || q->speed == S.wind) break;
		if (q->speed != 0) {
			/* As a jump: nothing waits for the place a PLAY began at */
			S.at_place = g_await = false;
			if (S.wind == 0) rest();
			vid_wind(q->speed, S.heard, S.len > 1 ? S.len - 1 : 0);
			S.wind = q->speed;
			break;
		}
		S.heard = vid_wind_at();
		S.wind = 0;
		vid_wind(0, S.heard, S.len);
		if (S.state == ST_PLAYING) {
			if (!out_ready()) say("%s", pcm_error());
			drop();
			reopen(S.heard);
		} else {
			vid_sync(S.path, S.heard, S.play);
		}
		S.ev_at = 1;
		wake();
		break;
	case C_STEP:
		if (S.state != ST_PAUSED || !S.vw) break;
		vid_step(q->at > 0 ? 1 : -1);
		S.step = true;
		break;
	case C_PLAY:
		/* Retire the previous file's unsent answers before any operation
		 * that can fail, for local files as well as remote ones. */
		S.ev_end = S.ev_state = S.ev_meta = 0;
		S.ev_err[0] = '\0';
		S.play = q->play;
		snprintf(S.path, sizeof S.path, "%s", q->path);
		/* The daemon may be up for metadata before the first draw. The
		 * launcher establishes a shared route immediately before PLAY. */
		if (!out_ready()) {
			fail(pcm_error());
			break;
		}
		/* A PLAY with no speed means normal speed. It used to mean "whatever
		 * the last one was", and speed is a property of a book, not of the
		 * daemon: a 1.5x set for one audiobook played every song after it
		 * rushed. Found on the device 2026-09-18, the first time the launcher
		 * rather than a test drove it. */
		S.speed = q->speed > 0 ? q->speed : 1.0;
		/* The file's own streams: as the speed, never the last file's */
		S.sound = q->sound;
		vid_subs(q->subs);
		drop();
		g_first = true;
		if (reopen(q->at)) {
			g_first = false;
			g_await = true;
			snapshot();
			S.at_place = q->at > 0;
			/* Held where it opened, nothing written to the device: a
			 * RESUME plays from S.heard, which reopen set to `at`, and a
			 * video's first picture there goes out paused as after a
			 * seek (vid.c) - MP4 back after a power-off (11.67) */
			S.state = q->paused ? ST_PAUSED : ST_PLAYING;
			if (q->paused) pcm_rest();
			S.ev_meta = S.ev_state = 1;
			wake();
		}
		break;
	case C_PAUSE:
		if (S.state != ST_PLAYING) break;
		/* What has been HEARD, not what the decoder reached: the queue is
		 * thrown away, so resuming from the decoder's position would skip
		 * the 200 ms that never played - a word, in an audiobook. */
		rest();
		S.state = ST_PAUSED;
		S.ev_state = 1;
		wake();
		break;
	case C_RESUME:
		if (S.state != ST_PAUSED) break;
		if (!out_ready()) say("%s", pcm_error());
		/* Ended by the next command, it plays all the same: that one has its
		 * turn, and the player opens it again */
		if (reopen(S.heard) || g_cut) { S.state = ST_PLAYING; S.ev_state = 1; wake(); }
		break;
	case C_SEEK:
		if (S.state == ST_STOPPED) break;
		S.at_place = false;
		g_await = false;
		drop();
		if (!reopen(q->at)) break;
		wake();
		break;
	case C_SPEED:
		if (q->speed < 0.5 || q->speed > 2.0) break;
		S.speed = q->speed;
		if (S.state == ST_STOPPED) break;
		drop();
		reopen(S.heard);
		break;
	case C_SOUND:
		if (q->sound == S.sound) break;
		S.sound = q->sound;
		if (S.state == ST_STOPPED) break;
		drop();
		reopen(S.heard);
		break;
	case C_SUBS:
		/* The picture's thread reads the words. Its turn is after the PLAY it
		 * was sent behind, whose own track would undo it. */
		vid_subs(q->subs);
		break;
	case C_SINK: {
		/* Tried for up to a second before falling back, because a headset
		 * is handed over rather than shared. bluealsa 3.1 gives an A2DP PCM
		 * to one client at a time - measured 2026-09-25, a second open fails
		 * in hw_params - so MP4 can only have it once Diatom has let go,
		 * and the launcher tells Diatom first but cannot see when it has.
		 * `default` is dmix and always opens, so it is tried once. */
		int tries = strcmp(q->dev, "default") ? 10 : 1, i;
		struct timespec t0, t1;

		/* Already there: reported, and nothing reopened. The launcher resends
		 * a headset that came back under the same name, and a reopen here
		 * would put a gap in a song that never left it. Diatom's port does
		 * the same for the same reason. */
		if (!strcmp(q->dev, g_dev) && pcm_is_open() && !pcm_lost()) {
			S.ev_sink = 1;
			wake();
			break;
		}
		clock_gettime(CLOCK_MONOTONIC, &t0);
		snprintf(g_dev, sizeof g_dev, "%s", q->dev);
		for (i = 0; i < tries; i++) {
			if (pcm_open(g_dev)) break;
			/* Only busy is worth a wait - Diatom letting go. Anything else
			 * fails the same way ten times: a rate the device would not take
			 * spent the whole second before falling back, 2026-09-25. */
			if (!pcm_busy()) { i = tries; break; }
			if (i + 1 < tries) {
				/* Unlocked while it waits, so the socket thread can still
				 * take commands and answer STATUS. */
				pthread_mutex_unlock(&S.mu);
				usleep(100000);
				pthread_mutex_lock(&S.mu);
			}
		}
		clock_gettime(CLOCK_MONOTONIC, &t1);
		if (i == tries) {
			say("%s; falling back to default", pcm_error());
			snprintf(g_dev, sizeof g_dev, "default");
			pcm_open(g_dev);
		} else {
			/* Logged every time: it happens only at a handover, and how long
			 * the other side took to let go is the number worth having. */
			say("sink %s after %ld ms, %d tr%s", g_dev,
			    (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000,
			    i + 1, i ? "ies" : "y");
		}
		snprintf(S.sink, sizeof S.sink, "%s", g_dev);
		S.ev_sink = 1;
		wake();
		if (S.state == ST_PLAYING) reopen(S.heard);
		break;
	}
	case C_STOP:
		rest();
		dec_close(g_dec);
		g_dec = NULL;
		vid_close();
		S.state = ST_STOPPED;
		S.ev_state = 1;
		wake();
		break;
	}
}

static void *player(void *arg)
{
	static int16_t buf[CHUNK * DEC_CHANNELS];
	static eq_state eq;

	(void)arg;
	eq_init(&eq, DEC_RATE);
	if (!mix_enabled() && !pcm_open(g_dev)) say("%s", pcm_error());
	dec_stop = cut_now;
	pthread_mutex_lock(&S.mu);
	while (!g_quit) {
		int n;
		bool lost = false;

		/* A song whose output's worker ended waits here too, where it was
		 * heard last: the launcher starts another and says so with a SINK */
		while (q_len == 0 && S.wind == 0 && !S.step && (S.state != ST_PLAYING || (mix_enabled() && !pcm_is_open())) && !g_quit)
			pthread_cond_wait(&S.cv, &S.mu);
		if (q_len > 0) {
			qcmd q = Q[q_head];

			q_head = (q_head + 1) % QCAP;
			q_len--;
			handle(&q);
			vid_clock(S.heard, S.state == ST_PLAYING, S.speed);
			continue;
		}
		/* The picture alone moves: where it is, said as it goes */
		if (S.wind != 0 || S.step) {
			struct timespec ts = { 0, (S.step ? 4 : 50) * 1000000L };

			if (S.wind != 0) { S.heard = vid_wind_at(); wake(); }
			else if (vid_stepped(&S.heard)) { S.step = false; S.ev_at = 1; wake(); continue; }
			pthread_mutex_unlock(&S.mu);
			nanosleep(&ts, NULL);
			pthread_mutex_lock(&S.mu);
			continue;
		}
		/* A command ended a read, and it still plays */
		if (g_cut && S.state == ST_PLAYING) { drop(); reopen(S.heard); continue; }
		if (S.state != ST_PLAYING || !g_dec) continue;
		if (g_await && !vid_ready()) {
			struct timespec ts = { 0, 5 * 1000000L };

			pthread_mutex_unlock(&S.mu);
			nanosleep(&ts, NULL);
			pthread_mutex_lock(&S.mu);
			continue;
		}
		g_await = false;

		/* Decode and write WITHOUT the lock: the write blocks for as long as
		 * the device takes to drain, and a command arriving meanwhile must
		 * not wait behind it. */
		pthread_mutex_unlock(&S.mu);
		eq_live_wait();
		n = dec_read(g_dec, buf, CHUNK);
		/* The equalizer on the stereo the file is, then the ears' mix */
		if (n > 0) eq_follow(&eq, buf, n);
		if (n > 0) mix_channels(buf, n);
		if (n > 0 && !pcm_write(buf, n)) { n = -1; lost = true; }
		/* The bars' copy, with what is still ahead of the listener: a
		 * copy of 1024 frames, measured or not (bands.h) */
		if (n > 0) bands_feed(buf, n, pcm_queued());
		pthread_mutex_lock(&S.mu);
		if (g_cut) continue;

		/* A headset that went away mid-song: the default, and on from what was
		 * heard, the way Diatom's port falls back when its sink dies. Reported
		 * as an ERROR this was read as a track that would not open, so every
		 * write that failed skipped one: a headset switched off ran through the
		 * album, measured 2026-09-25. SINK says where it went, and the launcher
		 * sends the headset back when it reconnects. */
		if (lost && mix_enabled() && g_dec) {
			const bool gone = pcm_lost();

			if (gone) drop();
			else      rest();
			pcm_close();
			if (gone) {
				say("the shared output ended; waiting for the next");
				if (pcm_open(g_dev)) reopen(S.heard);
				continue;
			}
			/* A route failure belongs to the whole mix. Keep the track
			 * at the last heard position instead of skipping the album. */
			say("%s; pausing shared playback", pcm_error());
			S.state = ST_PAUSED;
			S.ev_state = 1;
			wake();
			continue;
		}
		if (lost && strcmp(g_dev, "default") && g_dec) {
			say("%s; the headset went, falling back to default", pcm_error());
			snprintf(g_dev, sizeof g_dev, "default");
			pcm_open(g_dev);
			snprintf(S.sink, sizeof S.sink, "%s", g_dev);
			S.ev_sink = 1;
			wake();
			reopen(S.heard);
			continue;
		}

		if (n > 0) {
			double h = dec_pos(g_dec) - (double)pcm_queued() * S.speed / DEC_RATE;

			S.at_place = false;
			S.heard = h > 0 ? h : 0;
			vid_clock(S.heard, true, S.speed);
			continue;
		}
		/* The place a PLAY was to start from is past the file's end: another
		 * file has its name now, a shorter one. From its beginning, or it
		 * was over before it was seen, marked watched, and the next began.
		 * By what the file gives and not by its length, which is a guess
		 * for some, and a book's place past a guess is a true one. */
		if (n == 0 && S.at_place && !dec_gave(g_dec)) {
			say("nothing at the place asked for: from the start");
			S.at_place = false;
			/* The exhausted seek released the first wait. A fresh
			 * picture at zero must precede this PLAY's first sound. */
			if (reopen(0)) g_await = S.vw > 0;
			continue;
		}
		/* The file opened and gave no sound at all, well before its length (its
		 * data cut off, on a card that was full): no end of a song. As an end
		 * it was played again at once under Repeat One, for ever, and counted
		 * as no failure, which the launcher stops at after a few in a row. */
		if (n == 0 && !dec_gave(g_dec) && (dec_len(g_dec) <= 0 || dec_pos(g_dec) < dec_len(g_dec) - 2.0)) n = -1;
		if (n == 0) {
			/* The end of the file. What is queued plays out on its own; the
			 * launcher hears END and decides what comes next. But not before
			 * what is decoded ahead (pcm.h) has gone to the output: the next
			 * PLAY drops the queue, and would cut the song's last half
			 * second. A command meanwhile ends the wait. */
			int waited = 0;

			while (pcm_ahead() > 0 && q_len == 0 && !g_quit && waited < 1000) {
				struct timespec ts = { 0, 10 * 1000000L };
				double h = dec_pos(g_dec) - (double)pcm_queued() * S.speed / DEC_RATE;

				S.heard = h > 0 ? h : 0;
				pthread_mutex_unlock(&S.mu);
				nanosleep(&ts, NULL);
				pthread_mutex_lock(&S.mu);
				waited += 10;
			}
			/* It is what plays on that decides: a next one asked for here is
			 * the end of nothing, or the launcher took END for the one it had
			 * just asked for, and an episode was skipped and marked watched.
			 * After a command that lets this one play on the end comes again */
			if (q_len > 0 && !g_quit) continue;
			finish();
			S.ev_end = 1;
			dec_close(g_dec);
			g_dec = NULL;
			vid_clock(S.heard, false, S.speed);
			wake();
			continue;
		}
		if (mix_enabled()) pcm_drop();
		fail(pcm_error()[0] ? pcm_error() : "the file stopped decoding");
		dec_close(g_dec);
		g_dec = NULL;
	}
	pthread_mutex_unlock(&S.mu);
	pcm_close();
	return NULL;
}

/* ---- the socket ---------------------------------------------------------- */

/* A value from `line`, or "" - `key=` up to the next tab. */
static void arg(const char *line, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = line;

	out[0] = '\0';
	while ((p = strchr(p, '\t'))) {
		p++;
		if (!strncmp(p, key, kl) && p[kl] == '=') {
			size_t len = strcspn(p + kl + 1, "\t\r\n");

			if (len >= n) len = n - 1;
			memcpy(out, p + kl + 1, len);
			out[len] = '\0';
			return;
		}
	}
}

/* A stream's number: -1 for none said, as for one that says so */
static int arg_stream(const char *line, const char *key)
{
	char v[16];

	arg(line, key, v, sizeof v);
	return v[0] ? atoi(v) : -1;
}

/* A value going OUT, with the two characters the protocol uses as structure
 * taken out of it. A tag is somebody else's text. */
static const char *clean(const char *s, char *buf, size_t n)
{
	size_t i;

	for (i = 0; s[i] && i + 1 < n; i++)
		buf[i] = (s[i] == '\t' || s[i] == '\n' || s[i] == '\r') ? ' ' : s[i];
	buf[i] = '\0';
	return buf;
}

/* A client that did not take a line whole: it has gone, or its socket has no
 * room because it does not read. MP4's follower beside your PICO-8 is such a
 * client while MENU or the lock is up: portkeys stops it, its socket stays
 * open, and a line a second fills the socket in a few minutes. The write then
 * waited for room, on this thread and with the player's lock held (announce),
 * so the player stopped at its next lock and the music went silent in the
 * middle of a long track; no new client was let in either, and TERM did not
 * end the daemon.
 *
 * No write waits. The socket's loop lets go a client that did not take a
 * line (client_let_go): when it reads again it finds the socket closed,
 * connects again, and is told everything, as a client that has just come is. */
static int g_client_stuck;

static void send_line(int fd, const char *fmt, ...)
{
	char line[2048];
	va_list ap;
	int n;

	if (fd < 0 || g_client_stuck) return;
	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line - 1, fmt, ap);
	va_end(ap);
	if (n < 0) return;
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	line[n++] = '\n';
	/* Half a line is no line to the client's reader: let go then too */
	if (send(fd, line, (size_t)n, MSG_NOSIGNAL | MSG_DONTWAIT) != (ssize_t)n) g_client_stuck = 1;
}

/* The socket's loop, after anything was said: a client that did not take a
 * line is let go. True when it was. */
static bool client_let_go(int *cfd, size_t *have)
{
	if (!g_client_stuck) return false;
	g_client_stuck = 0;
	if (*cfd < 0) return false;
	say("the client does not read, or has gone: let go");
	snap_play(NULL, 0, false, 0);       /* nobody is looking at a snap */
	g_bands_on = 0;                  /* and at no bars */
	close(*cfd);
	*cfd = -1;
	*have = 0;
	return true;
}

static const char *st_name(st s)
{
	return s == ST_PLAYING ? "playing" : s == ST_PAUSED ? "paused" : "stopped";
}

static void announce(int fd, int all)
{
	char a[PATH_MAX_], b[256], c[256];

	pthread_mutex_lock(&S.mu);
	/* The path is the new file's and the rest is the last one's: whatever
	 * was said now would be taken for the answer to the PLAY. Where the sound
	 * goes is neither's, and a launcher that connects waits to hear it. */
	if (S.opening) {
		if (S.ev_sink || all) send_line(fd, "SINK\tdevice=%s", clean(S.sink, a, sizeof a));
		S.ev_sink = 0;
		pthread_mutex_unlock(&S.mu);
		return;
	}
	if (S.ev_meta || (all && S.state != ST_STOPPED)) {
		int i;

		send_line(fd, "META\ttitle=%s\tartist=%s\talbum=%s\tlen=%.1f\tchapters=%d\tvideo=%dx%d\tsound=%d",
		          clean(S.title, a, sizeof a), clean(S.artist, b, sizeof b),
		          clean(S.album, c, sizeof c), S.len, S.nch, S.vw, S.vh, S.heard_si);
		for (i = 0; i < S.nch; i++)
			send_line(fd, "CHAPTER\ti=%d\tat=%.1f\ttitle=%s", i, S.ch_at[i],
			          clean(S.ch_title[i], a, sizeof a));
	}
	if (S.ev_err[0]) {
		send_line(fd, "ERROR\twhy=%s\tpath=%s\tplay=%u", clean(S.ev_err, b, sizeof b),
		          clean(S.path, a, sizeof a), S.play);
		say("error: %s", S.ev_err);
	}
	if (S.ev_end) send_line(fd, "END\tpath=%s\tplay=%u", clean(S.path, a, sizeof a), S.play);
	if (S.ev_state || all)
		send_line(fd, "STATE\tstate=%s\tpath=%s\tplay=%u", st_name(S.state),
		          clean(S.path, a, sizeof a), S.play);
	if (all || S.state == ST_PLAYING || S.wind != 0 || S.ev_at)
		send_line(fd, "POS\tat=%.1f\tlen=%.1f", S.heard, S.len);
	if (S.ev_sink || all) send_line(fd, "SINK\tdevice=%s", clean(S.sink, a, sizeof a));
	S.ev_meta = S.ev_end = S.ev_state = S.ev_sink = S.ev_at = 0;
	S.ev_err[0] = '\0';
	pthread_mutex_unlock(&S.mu);
}

/* The index run's progress, to the client: what moved since it was last
 * told, or where it stands for a client that has just come (`all`) */
static void index_say(int fd, int all)
{
	index_status st;

	if (index_take(&st, all != 0))
		send_line(fd, "INDEX\tdone=%d\tn=%d\tsongs=%d\tend=%d\tchanged=%d\trun=%u\tvideos=%d", st.done, st.n, st.songs,
		          st.end ? 1 : 0, st.changed ? 1 : 0, st.run, st.videos);
}

/* The words the picture's thread has read since it was last asked */
static void subs_say(int fd)
{
	static vid_sub s;
	char *p, a[PATH_MAX_ + 8];

	while (vid_sub_take(&s)) {
		for (p = s.text; *p; p++)
			if (*p == '\n') *p = 0x1f;
			else if (*p == '\t' || *p == '\r') *p = ' ';
		send_line(fd, "SUB\tpath=%s\tstream=%d\tat=%.3f\tfor=%.3f\ttext=%s", clean(s.path, a, sizeof a), s.stream, s.at, s.dur, s.text);
	}
}

static void command(int fd, const char *line)
{
	static qcmd q;
	char v[64];

	memset(&q, 0, sizeof q);
	if (!strncmp(line, "COVER", 5)) {
		/* On this thread and not the player's. A picture is read from the
		 * file's header in milliseconds and has nothing to do with what is
		 * playing, and queued behind the player it would wait for a seek.
		 * The answer goes straight back, because this thread owns the
		 * socket. */
		char base[PATH_MAX_], file[PATH_MAX_ + 8], a[PATH_MAX_ + 8];

		arg(line, "path", q.path, sizeof q.path);
		arg(line, "base", base, sizeof base);
		if (!q.path[0] || !base[0]) return;
		if (cover_extract(q.path, base, file, sizeof file) < 0)
			say("no cover from %s", q.path);
		send_line(fd, "COVER\tbase=%s\tfile=%s", clean(base, a, sizeof a), file);
		return;
	}
	if (!strncmp(line, "CHANNELS", 8)) {
		/* Here too: an int the player reads at its next chunk, so nothing to
		 * queue behind a seek. A name it does not know changes nothing - the
		 * answer says what is still in force. */
		char m[16];
		int c;

		arg(line, "mode", m, sizeof m);
		for (c = 0; c < CH_COUNT; c++)
			if (!strcmp(m, CHANNELS_NAME[c])) { g_channels = c; break; }
		send_line(fd, "CHANNELS\tmode=%s", CHANNELS_NAME[g_channels]);
		return;
	}
	if (!strncmp(line, "GAIN", 4) && (line[4] == '\t' || !line[4])) {
		/* The volume boost past the top (the launcher's src/levels.c):
		 * the player takes it at its next chunk, after the equalizer,
		 * with the limiter (src/eqdsp.h). Anything out of range is none. */
		char v[8];
		long d;
		char *end;

		bool local = local_levels() && strstr(line, "\tred=");
		arg(line, local ? "red" : "db", v, sizeof v);
		d = strtol(v, &end, 10);
		__atomic_store_n(&g_gain_want, end != v && !*end && d > 0 && d <= (local ? LOCAL_STEPS : EQ_GAIN_MAX) ?
		                 (local ? local_value((int)d) : (int)d) : 0,
		                 __ATOMIC_RELAXED);
		return;
	}
	if (!strncmp(line, "EQ", 2) && (line[2] == '\t' || !line[2])) {
		/* As CHANNELS: bytes the player takes at its next chunk, nothing
		 * queued behind a seek. Anything but five whole numbers changes
		 * nothing. */
		char v[48], lv[4];
		int8_t db[EQ_BANDS];
		int b, ok = 1;
		const char *p = v;

		arg(line, "bands", v, sizeof v);
		arg(line, "live", lv, sizeof lv);
		for (b = 0; b < EQ_BANDS && ok; b++) {
			char *end;
			long d = strtol(p, &end, 10);

			ok = end != p && d >= EQ_DB_MIN && d <= EQ_DB_MAX &&
			     (b == EQ_BANDS - 1 ? *end == '\0' : *end == ',');
			db[b] = (int8_t)d;
			p = end + 1;
		}
		if (ok) {
			__atomic_store_n(&g_eq_gen, g_eq_gen + 1, __ATOMIC_RELAXED);
			__atomic_thread_fence(__ATOMIC_RELEASE);
			memcpy(g_eq_want, db, sizeof db);
			__atomic_store_n(&g_eq_gen, g_eq_gen + 1, __ATOMIC_RELEASE);
		}
		g_eq_live = !strcmp(lv, "1");
		return;
	}
	if (!strncmp(line, "SNAP", 4)) {
		/* A game's video snap on the shelf (snap.h): its own thread and
		 * frames, nothing to do with what is playing. Empty path stops. */
		char p[PATH_MAX_], h[8], request[16];

		arg(line, "path", p, sizeof p);
		arg(line, "vol", v, sizeof v);
		arg(line, "hold", h, sizeof h);
		arg(line, "request", request, sizeof request);
		snap_play(p, atoi(v), atoi(h) != 0, (unsigned)strtoul(request, NULL, 10));
		return;
	}
	if (!strncmp(line, "BANDS", 5)) {
		/* Here too: this thread's own flag, nothing to queue */
		arg(line, "on", v, sizeof v);
		g_bands_on = atoi(v) != 0;
		return;
	}
	if (!strncmp(line, "VIDEO", 5)) {
		/* Here too: a flag the video thread reads, nothing to queue. */
		arg(line, "show", v, sizeof v);
		vid_show(atoi(v) != 0);
		return;
	}
	if (!strncmp(line, "ARTIST", 6)) {
		/* Here too, for COVER's reason: headers only, a few milliseconds a
		 * track, nothing to do with what is playing. */
		char dir[PATH_MAX_], name[256], a[PATH_MAX_ + 8], b[300];

		arg(line, "dir", dir, sizeof dir);
		if (!dir[0]) return;
		tags_folder_artist(dir, name, sizeof name);
		send_line(fd, "ARTIST\tdir=%s\tname=%s", clean(dir, a, sizeof a),
		          clean(name, b, sizeof b));
		return;
	}
	if (!strncmp(line, "LENGTH", 6)) {
		/* As ARTIST: headers only, nothing to do with what is playing */
		char dir[PATH_MAX_], a[PATH_MAX_ + 8];

		arg(line, "dir", dir, sizeof dir);
		if (!dir[0]) return;
		send_line(fd, "LENGTH\tdir=%s\ts=%.1f", clean(dir, a, sizeof a), tags_folder_length(dir));
		return;
	}
	if (!strncmp(line, "LYRICS", 6)) {
		/* As COVER: read from the file's header, written where the
		 * launcher asks, answered at once */
		char file[PATH_MAX_], a[PATH_MAX_ + 8];

		arg(line, "path", q.path, sizeof q.path);
		arg(line, "file", file, sizeof file);
		if (!q.path[0] || !file[0]) return;
		send_line(fd, "LYRICS\tpath=%s\tok=%d", clean(q.path, a, sizeof a), tags_lyrics_to(q.path, file) > 0 ? 1 : 0);
		return;
	}
	if (!strncmp(line, "INDEX", 5)) {
		/* The music index's run (index.h): started or stopped here, done
		 * on a thread of its own, and told of by index_say */
		char card[PATH_MAX_];

		arg(line, "stop", v, sizeof v);
		if (atoi(v)) { index_stop(); return; }
		arg(line, "card", card, sizeof card);
		arg(line, "run", v, sizeof v);
		if (card[0]) index_start(card, (unsigned)strtoul(v, NULL, 10), wake);
		return;
	}
	if (!strncmp(line, "PLAY", 4)) {
		arg(line, "play", v, sizeof v); q.play = (unsigned)strtoul(v, NULL, 10);
		arg(line, "path", q.path, sizeof q.path);
		arg(line, "at", v, sizeof v);    q.at = atof(v);
		arg(line, "speed", v, sizeof v); q.speed = atof(v);
		arg(line, "paused", v, sizeof v); q.paused = v[0] == '1';
		q.sound = arg_stream(line, "sound");
		q.subs = arg_stream(line, "subs");
		if (q.path[0]) q.c = C_PLAY;
	} else if (!strncmp(line, "PAUSE", 5))  q.c = C_PAUSE;
	else if (!strncmp(line, "RESUME", 6))   q.c = C_RESUME;
	else if (!strncmp(line, "STOP", 4))     q.c = C_STOP;
	else if (!strncmp(line, "SEEK", 4)) {
		arg(line, "at", v, sizeof v);
		q.at = atof(v);
		q.c = C_SEEK;
	} else if (!strncmp(line, "SPEED", 5)) {
		arg(line, "x", v, sizeof v);
		q.speed = atof(v);
		q.c = C_SPEED;
	} else if (!strncmp(line, "WIND", 4)) {
		arg(line, "x", v, sizeof v);
		q.speed = atof(v);
		if (q.speed >= -64 && q.speed <= 64) q.c = C_WIND;
	} else if (!strncmp(line, "STEP", 4)) {
		arg(line, "by", v, sizeof v);
		q.at = atof(v);
		q.c = C_STEP;
	} else if (!strncmp(line, "SOUND", 5)) {
		q.sound = arg_stream(line, "stream");
		q.c = C_SOUND;
	} else if (!strncmp(line, "SUBS", 4)) {
		q.subs = arg_stream(line, "stream");
		q.c = C_SUBS;
	} else if (!strncmp(line, "SINK", 4)) {
		arg(line, "device", q.dev, sizeof q.dev);
		if (q.dev[0]) q.c = C_SINK;
	}
	if (q.c != C_NONE) {
		pthread_mutex_lock(&S.mu);
		q_push(&q);
		pthread_cond_signal(&S.cv);
		pthread_mutex_unlock(&S.mu);
	}

	if (!strncmp(line, "STATUS", 6)) announce(fd, 1);
}

static void on_term(int sig) { (void)sig; g_quit = 1; }

static long mono_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* The bars' levels, BANDS_PERIOD apart while playing and asked for: what is
 * heard at this moment (bands_now), as 64 hex digits. `playing` is the
 * state as this thread last read it - with trylock, as watch reads it, so a
 * player that holds its lock while it opens a file does not hold this
 * thread too. Returns the poll's timeout: the time to the next, or 250. */
#define BANDS_PERIOD 33
static int bands_tick(int fd)
{
	static long due;
	static bool playing;
	long now = mono_ms();
	uint8_t lv[BANDS_N];
	char hex[BANDS_N * 2 + 1];
	int i;

	if (pthread_mutex_trylock(&S.mu) == 0) {
		playing = S.state == ST_PLAYING;
		pthread_mutex_unlock(&S.mu);
	}
	if (!g_bands_on || !playing || fd < 0) { due = 0; return 250; }
	if (due && now < due) return (int)(due - now);
	/* Late by more than a period (a long poll, a busy thread): from now,
	 * rather than a burst to catch up */
	due = due && now - due < BANDS_PERIOD ? due + BANDS_PERIOD : now + BANDS_PERIOD;
	if (bands_now(lv)) {
		for (i = 0; i < BANDS_N; i++) snprintf(hex + i * 2, 3, "%02x", lv[i]);
		send_line(fd, "BANDS\tv=%s", hex);
	}
	return (int)(due - now);
}

/* Evidence for #42, and only that: nothing here changes what plays. */

/* A copy of the system log - bluetoothd's transport states and owners,
 * bluealsa's errors - which is otherwise a ring in memory that the next
 * reboot loses; stall #2's went that way. Once per stall, so a fork of this
 * process is fine; SIGCHLD is ignored, so nothing has to reap it. */
static void save_syslog(void)
{
	const char *dir = getenv("LOGS_PATH");
	char path[512], cmd[600];
	time_t now = time(NULL);
	struct tm tm;

	localtime_r(&now, &tm);
	snprintf(path, sizeof path, "%s/mp4d-stall-%04d%02d%02d-%02d%02d%02d.txt",
	         dir && *dir ? dir : "/tmp", tm.tm_year + 1900, tm.tm_mon + 1,
	         tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	snprintf(cmd, sizeof cmd, "logread > '%s' 2>&1", path);
	if (fork() == 0) {
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
	say("system log saved to %s", path);
}

static void stalled(const char *why)
{
	long writing = pcm_in_write_ms();

	if (writing)
		pcm_note("STALLED, inside a write for %ld ms: %s", writing, why);
	else
		pcm_note("STALLED, not in a write: %s", why);
	say("STALLED: %s; %s; the last output calls:", why,
	    writing ? "a write has not returned" : "no write in progress");
	fflush(stderr);
	pcm_trail_dump(2);
	save_syslog();
}

/* Once a second. Playing with a position that has not moved for five seconds
 * is a stall; so is a player that has held the lock for five, which would
 * otherwise freeze this thread in the lock along with it and make MP4 look
 * dead to the launcher. Reported once each, and never acted on. Returns
 * whether the lock was free, so the caller does not wait on it either. */
static bool watch(void)
{
	static double last_heard = -1;
	static time_t since;
	static int    misses, reported;
	time_t now = time(NULL);
	char   why[256];
	bool   playing;
	double heard;

	if (pthread_mutex_trylock(&S.mu) != 0) {
		if (++misses == 5 && !far_waits()) stalled("the player has held its lock for 5 s");
		return false;
	}
	misses = 0;
	playing = S.state == ST_PLAYING;
	heard = S.heard;
	snprintf(why, sizeof why, "playing on %s, stuck at %.1f s for 5 s", S.sink, heard);
	pthread_mutex_unlock(&S.mu);

	if (!playing || heard != last_heard || far_waits()) {
		last_heard = heard;
		since = now;
		reported = 0;
	} else if (!reported && now - since >= 5) {
		reported = 1;
		stalled(why);
	}
	return true;
}

/* A fatal signal leaves one line and the record, then dies the same way. Only
 * write(): MP4 B's predecessor vanished mid-song on 2026-09-25 with nothing
 * in the log at all. */
static void on_fatal(int sig)
{
	char line[80] = "mp4d: fatal signal ";
	size_t n = strlen(line);
	const char *tail = "; the last output calls:\n";

	if (sig >= 10) line[n++] = (char)('0' + sig / 10);
	line[n++] = (char)('0' + sig % 10);
	memcpy(line + n, tail, strlen(tail) + 1);
	if (write(2, line, strlen(line)) < 0) { /* nowhere left to say it */ }
	pcm_trail_dump(2);
	raise(sig);                         /* SA_RESETHAND: the default this time */
}

int main(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	pthread_t th;
	int lfd, cfd = -1;
	char buf[4096];
	size_t have = 0;
	time_t last_pos = 0;

	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	signal(SIGCHLD, SIG_IGN);             /* save_syslog's child */
	openlog("mp4d", LOG_PID, LOG_USER);
	{
		static const int fatal[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
		struct sigaction sa;
		size_t i;

		memset(&sa, 0, sizeof sa);
		sa.sa_handler = on_fatal;
		sa.sa_flags = SA_RESETHAND;
		for (i = 0; i < sizeof fatal / sizeof fatal[0]; i++)
			sigaction(fatal[i], &sa, NULL);
	}
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s", SOCK_PATH);

	/* One MP4. A second one started by a launcher that did not know the
	 * first was alive finds it answering and leaves. */
	lfd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (connect(lfd, (struct sockaddr *)&sa, sizeof sa) == 0) {
		say("already running");
		return 0;
	}
	close(lfd);
	unlink(SOCK_PATH);
	lfd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (bind(lfd, (struct sockaddr *)&sa, sizeof sa) < 0 || listen(lfd, 2) < 0) {
		say("cannot listen on %s: %s", SOCK_PATH, strerror(errno));
		return 1;
	}
	if (pipe(g_wake) < 0) return 1;
	fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
	fcntl(g_wake[1], F_SETFL, O_NONBLOCK);

	S.speed = 1.0;
	if (!vid_init(wake)) say("no video: sound only");
	if (!snap_init()) say("no video snaps");
	pthread_create(&th, NULL, player, NULL);
	say("listening on %s", SOCK_PATH);

	while (!g_quit) {
		/* Whoever would have asked for the next song has gone: it is over */
		if (S.client != (cfd >= 0)) {
			pthread_mutex_lock(&S.mu);
			S.client = cfd >= 0;
			if (!S.client && S.state == ST_STOPPED) {
				q_push(&(qcmd){ .c = C_STOP });
				pthread_cond_signal(&S.cv);
			}
			pthread_mutex_unlock(&S.mu);
		}
		struct pollfd p[3] = {
			{ lfd, POLLIN, 0 }, { g_wake[0], POLLIN, 0 }, { cfd, POLLIN, 0 },
		};
		int r = poll(p, cfd >= 0 ? 3 : 2, bands_tick(cfd));

		if (r < 0 && errno != EINTR) break;
		/* The bars' line, or a line of the pass before this one, was not
		 * taken: that client is let go, and what poll said of its socket
		 * is of a socket that is closed */
		if (client_let_go(&cfd, &have)) p[2].revents = 0;

		if (p[0].revents & POLLIN) {
			/* The launcher, again: it restarted, and the newest connection is
			 * the one that is alive. */
			int n = accept(lfd, NULL, NULL);

			if (n >= 0) {
				if (cfd >= 0) close(cfd);
				cfd = n;
				have = 0;
				g_bands_on = 0;           /* until this one asks */
				g_client_stuck = 0;       /* the one before it, if it was */
				send_line(cfd, "READY\tproto=12");
				announce(cfd, 1);
				index_say(cfd, 1);
			}
		}
		if (p[1].revents & POLLIN) {
			while (read(g_wake[0], buf, sizeof buf) > 0) { }
			announce(cfd, 0);
			index_say(cfd, 0);
			subs_say(cfd);
		}
		if (cfd >= 0 && (p[2].revents & (POLLIN | POLLHUP | POLLERR))) {
			ssize_t got = recv(cfd, buf + have, sizeof buf - have - 1, 0);

			if (got <= 0) {
				/* The launcher gone: nobody is looking at a snap */
				snap_play(NULL, 0, false, 0);
				g_bands_on = 0;           /* and at no bars */
				close(cfd); cfd = -1; have = 0; continue;
			}
			have += (size_t)got;
			buf[have] = '\0';
			for (;;) {
				char *nl = memchr(buf, '\n', have);
				size_t used;

				if (!nl) break;
				*nl = '\0';
				command(cfd, buf);
				used = (size_t)(nl - buf) + 1;
				memmove(buf, nl + 1, have - used);
				have -= used;
			}
			if (have >= sizeof buf - 1) have = 0;   /* a line with no end */
		}
		if (time(NULL) != last_pos) {
			last_pos = time(NULL);
			/* Not the blocking lock it was: a player stuck while holding it
			 * would stop this thread too - see watch. */
			if (!watch()) continue;
			pthread_mutex_lock(&S.mu);
			r = S.state == ST_PLAYING;
			pthread_mutex_unlock(&S.mu);
			if (r) announce(cfd, 0);
		}
	}

	pthread_mutex_lock(&S.mu);
	g_quit = 1;
	pthread_cond_signal(&S.cv);
	pthread_mutex_unlock(&S.mu);
	pthread_join(th, NULL);
	vid_quit();
	snap_quit();
	if (cfd >= 0) close(cfd);
	close(lfd);
	unlink(SOCK_PATH);
	return 0;
}
