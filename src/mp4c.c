/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4c.h. The protocol is src/mp4d/mp4d.c's. */
#include "mp4c.h"
#include "locallevel.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "mp4lib.h"
#include "mp4queue.h"
#include "platform.h"

#define MP4_SOCK "/tmp/mp4d.sock"

/* The daemon's socket: its own, or $ZYPEROS_MP4_SOCKET's for a check on a
 * computer, which talks to a stand-in daemon there (as
 * ZYPEROS_DIATOM_SOCKET does Diatom's) */
static const char *sock_path(void)
{
	const char *v = getenv("ZYPEROS_MP4_SOCKET");

	return v && *v ? v : MP4_SOCK;
}

static char    g_bin[256], g_root[256];
static int     g_fd = -1;
static char    g_in[4096];
static size_t  g_have;
static unsigned g_spawned_ms;
static int     g_spawned;

/* Covers the daemon has answered about and nobody has taken yet. A handful:
 * they are asked for one screen at a time, and one dropped here is asked for
 * again by a caller whose answer never came - see mp4c_cover_ask. */
#define COVER_RING 8
static struct { char base[LIB_PATH * 2], file[LIB_PATH * 2 + 8]; } g_cov[COVER_RING];
static int     g_cov_head, g_cov_n;

/* Who folders are by, answered and not yet taken, the same way. */
#define ARTIST_RING 8
static struct { char dir[LIB_PATH * 2], name[256]; } g_art[ARTIST_RING];
#define LENGTH_RING 4
static struct { char dir[LIB_PATH * 2]; double s; } g_len[LENGTH_RING];
static int g_len_head, g_len_n;
static int     g_art_head, g_art_n;

static int     g_show = -1;         /* VIDEO show= last sent, -1 none yet */
static bool    g_show_want;         /* what it should be */
static int     g_bands_sent = -1;   /* BANDS on= last sent, -1 none yet */
static bool    g_bands_want;        /* what it should be */
static unsigned g_bands_until;      /* ...until then, if no frame keeps it */
static uint8_t g_bands[MP4C_BANDS];  /* the last levels, and when they came */
static unsigned g_bands_ms;
static bool    g_names_each;        /* the queue names each track's own; see mp4c_names_by */
static void  (*g_names_fn)(const char *, char *, size_t, char *, size_t);
static char  **g_q;                 /* the queue, relative paths, ours */
static unsigned g_qleft;            /* mp4c_queue_left */
static int     g_qn;
static muq     g_order;             /* which of them plays when: the mode */
static muq_mode g_mode = MUQ_IN_ORDER;
static int      g_aside_mode = -1;     /* the mode of the songs beside the queue as they start, -1 none */
static muq_mode g_video_mode = MUQ_IN_ORDER;   /* videos' own: no shuffle */
static int     g_pending;           /* a PLAY waiting for the connection */
static bool    g_advanced;          /* the next track is asked for; see event() */
static int     g_skips;             /* consecutive tracks that would not open */
static char    g_artist[128], g_album[128];
static mu_now  g_now;
static bool    g_book;              /* the queue is a book: in order, always */
static bool    g_videos;            /* or videos: in order too */
static bool    g_videos_call;       /* inside mp4c_play_videos */
static double  g_start_at;          /* where the first PLAY of a queue starts */
static double  g_began;             /* where the last one sent did, see mp4c_began_at */
static double (*g_place_fn)(const char *track);   /* see mp4c_places_by */
static double (*g_speed_fn)(const char *track);   /* see mp4c_speeds_by */
static bool    g_start_held;        /* and that it opens held, paused (mp4c_hold_next) */
static bool    g_held_sent;         /* a held PLAY sent and not yet answered */
static bool    g_ran_out;           /* see mp4c_take_ran_out */
static bool    g_stop_at_end;       /* see mp4c_stop_at_end */
static bool    g_over;              /* see mp4c_take_over */
static bool    g_failed;            /* see mp4c_take_failed */
static char    g_ended[LIB_PATH];   /* the last file that played out, see mp4c_take_ended */
static bool    g_unnamed;           /* a PLAY whose file the daemon has not named yet */
static bool    g_told;              /* a META since the file was asked for */
/* The files of the last PLAY and of the one before it */
static char    g_played[LIB_PATH], g_before[LIB_PATH];
static unsigned g_play_id;         /* the PLAY whose answers still apply */
static bool     g_again;           /* the next PLAY is another round of the same video */
static unsigned g_round;           /* see mp4c_round_of */
/* The path the player was given for the track that plays, when the queue's
 * has changed since (the file was moved on the card, mp4c_tracks_moved): the
 * player names the track by this one. "" when they are the same. */
static char    g_said_as[LIB_PATH];
static double  g_speed = 1.0;       /* see mp4c_set_speed */
/* A queue handed over (mp4c_hand_in) and waiting for the daemon's word on
 * it: what the hand said, playing or paused, or 0 */
static int     g_adopt;
/* The playing file's chapters, from the daemon's CHAPTER lines. */
#define MAX_CHAPTERS 256
static double  g_ch_at[MAX_CHAPTERS];
static char    g_ch_title[MAX_CHAPTERS][96];
static int     g_nch;
/* A seek on its way: where to, and when it was asked for. See seek_to. */
static bool    g_seeking;
static double  g_seek_to;
static double  g_wind;              /* the rate a video winds at, 0 none */
static unsigned g_seek_ms;
/* When g_now.at was last said, for mp4c_at_live */
static unsigned g_at_ms;

/* The output, which MP4 holds for its whole life and has to be HANDED a
 * headset: see mp4c_sink in mp4c.h. */
static char     g_sink_sent[128];   /* what it was last asked for, "" unknown */
static char     g_sink_said[128];   /* what it last reported, "" not yet */
static unsigned g_sink_ms;          /* when the ask went */
static bool     g_sink_waiting;     /* asked, and no answer yet */
static char     g_chan_sent[8];     /* the channels last asked for, "" none yet */
/* The equalizer last asked for, as EQ carries it ("5,2,0,0,1 live=1"); ""
 * none yet */
static char     g_eq_sent[40];
static int      g_gain_sent = -1;   /* the boost's gain last sent, dB */
static bool     g_asked;            /* PLAY or RESUME sent, not yet answered */
static void   (*g_before_heard)(void);

static void seek_to(double t);
static void line_file(const char *line, char *out, size_t n);
static void index_unsent(void);
static unsigned run_new(void);

void mp4c_init(const char *mp4_bin, const char *root)
{
	snprintf(g_bin, sizeof g_bin, "%s", mp4_bin);
	snprintf(g_root, sizeof g_root, "%s", root);
}

/* What was last asked of the daemon's snap, so a frame loop's every pass
 * sends nothing; forgotten with the connection (drop), since a new daemon
 * has no snap playing. */
static char g_snap_sent[1024], g_snap_want[1024];
static int  g_snap_vol, g_snap_want_vol;
static bool g_snap_hold, g_snap_want_hold;
static unsigned g_snap_request, g_snap_want_request;

/* A connection lost with a track on: its state and the second it was heard
 * at. The next connection's first word says whether the daemon is the one
 * that plays it still, or one started anew because that one died (a daemon
 * that plays nothing names no file): then the track goes on from that
 * second, held if it was paused. Before, the queue stood stopped with no
 * word, A began the file at 0:00, and a book's place was written over with
 * that.
 *
 * The second is one file's: `file` is the track it was heard in, and it is
 * given to no other. A file the daemon dies on again within a minute of
 * being started so is not started a third time: the queue stands stopped,
 * as it did before, where a file that takes the daemon with it would
 * otherwise be played from the same second for ever. */
#define LOST_AGAIN_MS 60000
static struct {
	bool live; mu_state state; double at;
	char file[LIB_PATH];
	bool again;                 /* started anew once already, at `again_ms` */
	unsigned again_ms;
} g_lost;

/* The track playing gave sound: its second moved on from where its PLAY put
 * it. Until then it is a file that opened, and no more. */
static bool   g_gave;
static double g_play_from;

/* `why` is logged when a live connection ends: it is when "MP4 vanished"
 * happened, which on 2026-09-25 could only be inferred afterwards - #42. */
static void drop(const char *why, int err)
{
	if (g_fd >= 0 && g_qn > 0 && (g_now.state == MU_PLAYING || g_now.state == MU_PAUSED)) {
		const int t = muq_current(&g_order);
		const char *file = t >= 0 && t < g_qn ? g_q[t] : "";

		/* Another file, or the same one long after: a first time again */
		if (strcmp(file, g_lost.file) || plat_now_ms() - g_lost.again_ms > LOST_AGAIN_MS) g_lost.again = false;
		snprintf(g_lost.file, sizeof g_lost.file, "%s", file);
		g_lost.live = true;
		g_lost.state = g_now.state;
		g_lost.at = g_now.state == MU_PLAYING ? mp4c_at_live() : g_now.at;
	}
	if (g_fd >= 0) {
		fprintf(stderr, "mp4: connection lost: %s%s%s (state %s, sink %s)\n", why,
		        err ? ", " : "", err ? strerror(err) : "",
		        g_now.state == MU_PLAYING ? "playing" : g_now.state == MU_PAUSED ? "paused" : "stopped",
		        g_sink_said[0] ? g_sink_said : "?");
		close(g_fd);
	}
	g_fd = -1;
	g_have = 0;
	if (g_now.state != MU_OFF) g_now.state = MU_OFF;
	/* A new connection may be a new daemon, so its output is not known
	 * until it says; its READY announcement does. */
	g_sink_sent[0] = g_sink_said[0] = '\0';
	g_sink_waiting = g_asked = false;
	/* Nor what it plays: its first word says */
	g_unnamed = false;
	g_snap_sent[0] = '\0';
	g_wind = 0;
	/* And it starts in stereo, so whatever was asked of the old one has to
	 * be asked again. */
	g_chan_sent[0] = '\0';
	/* And flat, so the equalizer is asked again too */
	g_eq_sent[0] = '\0';
	/* And with no boost */
	g_gain_sent = -1;
	/* And with nobody watching, or looking at bars. */
	g_show = -1;
	g_bands_sent = -1;
	g_bands_ms = 0;
	/* Nor does it know of a run of the music index */
	index_unsent();
}

static void sendf(const char *fmt, ...);

static void show_send(void)
{
	if (g_fd >= 0 && g_bands_sent != (int)g_bands_want) {
		g_bands_sent = g_bands_want;
		sendf("BANDS\ton=%d", g_bands_sent);
	}
	if (g_fd < 0 || g_show == (int)g_show_want) return;
	g_show = g_show_want;
	sendf("VIDEO\tshow=%d", g_show);
}

static void sendf(const char *fmt, ...)
{
	char line[1400];
	va_list ap;
	int n;

	if (g_fd < 0) return;
	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line - 1, fmt, ap);
	va_end(ap);
	/* Not sent at all rather than sent cut short: a PLAY cut short plays a
	 * file nobody asked for, and a COVER cut short writes a picture under a
	 * name nobody will look for. Nothing the launcher builds is this long -
	 * two paths of LIB_PATH each - so this is a guard, not a case. */
	if (n < 0 || n > (int)sizeof line - 2) {
		fprintf(stderr, "mp4: a line too long to send\n");
		return;
	}
	line[n++] = '\n';
	if (send(g_fd, line, (size_t)n, MSG_NOSIGNAL | MSG_DONTWAIT) < 0 &&
	    errno != EAGAIN)
		drop("send failed", errno);      /* it went away; the next poll starts it */
}

/* Connected, or on the way. The daemon is started at most once every two
 * seconds, so an MP4 that cannot start does not become a fork a frame. */
static int connected(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	int fd;

	if (g_fd >= 0) return 1;
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s", sock_path());
	/* Non-blocking by fcntl rather than SOCK_NONBLOCK, which is Linux's: the
	 * host build compiles this too, and a Unix-socket connect either answers
	 * at once or fails at once either way. */
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd >= 0) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	if (fd >= 0 && connect(fd, (struct sockaddr *)&sa, sizeof sa) == 0) {
		g_fd = fd;
		g_have = 0;
		if (g_now.state == MU_OFF) g_now.state = MU_STOPPED;
		return 1;
	}
	if (fd >= 0) close(fd);
	if (!g_bin[0]) return 0;
	if (!g_spawned || plat_now_ms() - g_spawned_ms > 2000) {
		char *argv[] = { g_bin, NULL };

		plat_spawn_detached(argv, NULL, NULL);
		g_spawned = 1;
		g_spawned_ms = plat_now_ms();
		fprintf(stderr, "mp4: started %s\n", g_bin);
	}
	return 0;
}

static bool (*g_title_fn)(const char *track, char *title, size_t n);

static void (*g_tracks_fn)(const char *, int *, int *);
static void (*g_subs_fn)(const char *, int, double, double, const char *);
static int g_sound_now = -1;

void mp4c_tracks_by(void (*fn)(const char *track, int *sound, int *subs)) { g_tracks_fn = fn; }
void mp4c_subs_by(void (*fn)(const char *track, int stream, double at, double dur, const char *text)) { g_subs_fn = fn; }
int  mp4c_sound_now(void) { return g_sound_now; }

void mp4c_sound(int stream)
{
	g_sound_now = stream;
	sendf("SOUND\tstream=%d", stream);
}

void mp4c_subs(int stream) { sendf("SUBS\tstream=%d", stream); }

void mp4c_titles_by(bool (*fn)(const char *track, char *title, size_t n)) { g_title_fn = fn; }

/* A video's title as the library has it; false for anything else */
static bool video_title_of(const char *q, char *title, size_t n)
{
	return g_videos && g_title_fn && q && g_title_fn(q, title, n);
}

void mp4c_name_of(const char *q, char *title, size_t n)
{
	if (!video_title_of(q, title, n))
		ml_track_name(strrchr(q, '/') ? strrchr(q, '/') + 1 : q, title, (int)n);
}

/* What Now Playing shows of track `q`, the queue's current, before the
 * daemon has said a word of it: its file's name until META, the queue's
 * names, where it starts */
/* A name as one line: a control byte in it is a space */
static void one_line(char *s)
{
	for (; *s; s++)
		if ((unsigned char)*s < 0x20 || *s == 0x7f) *s = ' ';
}

static void now_for(const char *q)
{
	mp4c_name_of(q, g_now.title, sizeof g_now.title);
	if (g_names_each && g_names_fn) {
		g_names_fn(q, g_now.artist, sizeof g_now.artist, g_now.album, sizeof g_now.album);
	} else {
		snprintf(g_now.artist, sizeof g_now.artist, "%s", g_artist);
		snprintf(g_now.album, sizeof g_now.album, "%s", g_album);
	}
	g_now.vw = g_now.vh = 0;            /* until META says it has a picture */
	g_told = false;
	g_now.at = g_start_at;
	g_now.speed = g_speed;
	g_now.len = 0;
	g_now.index = g_order.pos;
	g_now.count = g_qn;
}

static void play_current(void)
{
	int t = muq_current(&g_order), sound = -1, subs = -1;
	char tracks[48] = "";
	const char *q;
	const unsigned last = g_play_id;
	const bool again = g_again;

	g_again = false;
	if (t < 0 || t >= g_qn) return;
	q = g_q[t];
	g_round = 0;
	g_stop_at_end = g_over = g_failed = false;
	/* Until the daemon names this file, a second it reports is the one of
	 * the file before, sent as this PLAY was on its way */
	g_unnamed = true;
	g_said_as[0] = '\0';
	g_gave = false;
	g_play_from = g_start_at > 0 ? g_start_at : 0;
	/* Held until the daemon has said which output it is on - its READY
	 * announcement ends with SINK - or the route below has nothing to go by
	 * and the first track of a fresh daemon starts on the speaker. */
	if (!connected() || !g_sink_said[0]) {
		g_pending = 1;
		/* The player's screen is up already: this file's name and place,
		 * not the last one's */
		now_for(q);
		return;
	}
	g_pending = 0;
	/* Routed BEFORE the PLAY goes, so the track starts where it is heard
	 * rather than on the speaker for however long the route takes. The
	 * daemon runs its commands in order, so a SINK sent now lands first. */
	g_asked = true;
	if (g_before_heard) g_before_heard();
	/* Only the queue's first PLAY starts part way: every track after it is
	 * one the queue moved on to, from its beginning. */
	if (g_videos && g_tracks_fn) g_tracks_fn(q, &sound, &subs);
	if (sound >= 0 || subs >= 0) snprintf(tracks, sizeof tracks, "\tsound=%d\tsubs=%d", sound, subs);
	g_play_id = run_new();
	g_wind = 0;                    /* a new file begins at its own pace */
	sendf("PLAY\tpath=%s/%s\tat=%.1f\tspeed=%.2f%s%s\tplay=%u", g_root, q, g_start_at, g_speed,
	      g_start_held ? "\tpaused=1" : "", tracks, g_play_id);
	if (again && !strcmp(q, g_played)) g_round = last;
	snprintf(g_before, sizeof g_before, "%s", g_played);
	snprintf(g_played, sizeof g_played, "%s", q);
	g_sound_now = sound;
	g_nch = 0;                     /* the new file says its own */
	/* Until META says otherwise, the name the file has. */
	now_for(q);
	if (g_start_held) g_now.state = MU_PAUSED;
	g_held_sent = g_start_held;
	g_began = g_start_at;
	g_start_at = 0;
	g_start_held = false;
	g_seeking = false;
}

/* The queue has moved on from track `was`: a video goes on from the place it
 * was left at, as one that is picked does. The same one again (Repeat One) and
 * a song start at their beginning. */
static void play_on(int was)
{
	const int t = muq_current(&g_order);
	const bool other = g_videos && t >= 0 && t < g_qn && t != was;

	g_again = g_videos && t == was;
	g_start_at = other && g_place_fn ? g_place_fn(g_q[t]) : 0;
	/* A show has one speed; a film its own */
	if (other && g_order.each && g_speed_fn) g_speed = g_speed_fn(g_q[t]);
	play_current();
}

/* Nothing comes after what ended. The daemon is told: to it the end of a song
 * is not the end of the music, and a game over it stays at its level until
 * the next one sounds. A video's last picture stays, and its daemon knows. */
static void music_over(void)
{
	g_now.state = MU_STOPPED;
	if (!g_videos) sendf("STOP");
}

/* The next track the queue's mode names, or the end. `failed` is a track that
 * would not play rather than one that finished - see muq_failed. */
static void advance(bool failed)
{
	const int was = muq_current(&g_order);

	if (!failed && g_stop_at_end) {
		g_stop_at_end = false;
		music_over();
		g_ran_out = true;
		g_over = g_videos;
	} else if ((failed ? muq_failed(&g_order) : muq_ended(&g_order)) >= 0) {
		play_on(was);
		g_advanced = true;
	} else {
		music_over();
		if (!failed) { g_ran_out = true; g_over = g_videos; }
	}
}

/* `key=` in a tab-separated line, or "". */
static void field(const char *line, const char *key, char *out, size_t n)
{
	size_t kl = strlen(key);
	const char *p = line;

	out[0] = '\0';
	while ((p = strchr(p, '\t'))) {
		p++;
		if (!strncmp(p, key, kl) && p[kl] == '=') {
			size_t len = strcspn(p + kl + 1, "\t");

			if (len >= n) len = n - 1;
			memcpy(out, p + kl + 1, len);
			out[len] = '\0';
			return;
		}
	}
}

static bool adopt_state(const char *line, const char *state);

/* The last answer about a song's words (mp4c_lyrics_ask), not yet taken */
static char g_lyr_path[LIB_PATH * 2];
static bool g_lyr_ok, g_lyr_got;

/* The music index's run: asked for, where it stands, and its end to take */
static struct {
	bool wanted, sent, heard, ended, changed;
	bool again;                 /* asked for while a run went: one more at its end */
	unsigned run;               /* this run's number (run_new) */
	unsigned sent_ms;
	int  done, n, songs;
	int  videos;            /* as the daemon last said: the run's writes of the videos' index */
	bool videos_new;        /* ...and one not taken yet */
} g_idx;

/* A number of its own for each run asked for, which the daemon says back in
 * every word of that run (src/mp4d/index.h). The daemon says the last word
 * of its last run to each new connection, and that run may be one an earlier
 * launcher asked for: its end is not this run's. Never 0, which is no
 * number; the process's id in it, so two launchers never share one. */
static unsigned run_new(void)
{
	static unsigned count;
	unsigned n;

	do n = ((unsigned)getpid() << 16) | (++count & 0xffffu); while (!n);
	return n;
}

/* Asked again when nothing was heard of it: a line the socket had no room
 * for is not sent (sendf), and a run already under way takes a second
 * asking as nothing */
#define INDEX_ASK_AGAIN_MS 5000

/* `now` is from before the socket was last read, so what was there by then
 * has been heard. Called when a run is asked for and at the end of
 * mp4c_poll, and not for a line of the daemon's: the answer can be in the
 * lines behind it. */
static void index_send(unsigned now)
{
	if (g_fd < 0 || !g_idx.wanted) return;
	if (g_idx.sent && (g_idx.heard || now - g_idx.sent_ms < INDEX_ASK_AGAIN_MS)) return;
	g_idx.sent = true;
	g_idx.sent_ms = now;
	sendf("INDEX\tcard=%s\trun=%u", g_root, g_idx.run);
}

/* The connection is lost: the next one is asked again. Not at its READY: a
 * run can be asked for before READY is read, on the same connection, and a
 * second asking of a run that has ended by then is a whole run more. */
static void index_unsent(void)
{
	g_idx.sent = g_idx.heard = false;
}

static void event(const char *line)
{
	char v[256];

	/* ERROR and its stopped STATE can already be in flight when the
	 * launcher chooses a new video, even the same file a second time.
	 * Older daemons send no play number. A handover adopts the daemon's. */
	if (!strncmp(line, "ERROR\t", 6) || !strncmp(line, "STATE\t", 6) || !strncmp(line, "END\t", 4)) {
		field(line, "play", v, sizeof v);
		const unsigned play = (unsigned)strtoul(v, NULL, 10);
		if (play && g_play_id && play != g_play_id) return;
		if (play && !g_play_id && g_adopt) g_play_id = play;
	}
	if (!strncmp(line, "READY", 5)) {
		show_send();
		if (g_pending) play_current();
	} else if (!strncmp(line, "LYRICS", 6)) {
		field(line, "path", g_lyr_path, sizeof g_lyr_path);
		field(line, "ok", v, sizeof v);
		g_lyr_ok = atoi(v) != 0;
		g_lyr_got = true;
	} else if (!strncmp(line, "INDEX", 5)) {
		/* Another run's word (run_new): not this one's place or end */
		field(line, "run", v, sizeof v);
		if (!g_idx.wanted || (unsigned)strtoul(v, NULL, 10) != g_idx.run) return;
		g_idx.heard = true;
		field(line, "done", v, sizeof v);  g_idx.done = atoi(v);
		field(line, "n", v, sizeof v);     g_idx.n = atoi(v);
		field(line, "songs", v, sizeof v); g_idx.songs = atoi(v);
		field(line, "videos", v, sizeof v);
		if (atoi(v) > g_idx.videos) g_idx.videos_new = true;
		g_idx.videos = atoi(v);
		field(line, "end", v, sizeof v);
		if (atoi(v) && g_idx.wanted) {
			field(line, "changed", v, sizeof v);
			/* An end not taken yet keeps what it changed */
			g_idx.changed = atoi(v) != 0 || (g_idx.ended && g_idx.changed);
			g_idx.ended = true;
			g_idx.wanted = g_idx.sent = false;
			/* Asked for again while it went (songs copied on, and the
			 * library read again): the run listed the card before them,
			 * so one more reads them, which mp4c_poll asks for. This end
			 * stays to be taken */
			if (g_idx.again) {
				g_idx.again = false;
				g_idx.wanted = true;
				g_idx.run = run_new();
				g_idx.heard = false;
				g_idx.done = g_idx.n = g_idx.songs = g_idx.videos = 0;
			}
		}
	} else if (!strncmp(line, "BANDS", 5)) {
		/* 32 levels, two hex digits each: anything else is not taken */
		const char *v = strstr(line, "\tv=");
		uint8_t lv[MP4C_BANDS];
		int i;

		if (!v || strlen(v + 3) < MP4C_BANDS * 2) return;
		for (i = 0; i < MP4C_BANDS; i++) {
			char h[3] = { v[3 + i * 2], v[4 + i * 2], 0 };
			char *end;

			lv[i] = (uint8_t)strtoul(h, &end, 16);
			if (*end) return;
		}
		memcpy(g_bands, lv, sizeof g_bands);
		g_bands_ms = plat_now_ms() | 1;
	} else if (!strncmp(line, "STATE", 5)) {
		field(line, "state", v, sizeof v);
		if (g_lost.live) {
			const int t = muq_current(&g_order);
			/* The queue is on the file still: Next, a headset's key or a
			 * row of Up Next may have come before this first word, and
			 * the second is not that other file's */
			const bool same = t >= 0 && t < g_qn && !strcmp(g_q[t], g_lost.file);
			char file[LIB_PATH];

			g_lost.live = false;
			line_file(line, file, sizeof file);
			if (!strcmp(v, "stopped") && !file[0] && same) {
				if (g_lost.again) {
					fprintf(stderr, "mp4: the daemon died again on %s: it stays stopped\n", g_lost.file);
					g_pending = 0;
					g_now.state = MU_STOPPED;
					return;
				}
				g_lost.again = true;
				g_lost.again_ms = plat_now_ms();
				g_start_at = g_lost.at > 0 ? g_lost.at : 0;
				g_start_held = g_lost.state == MU_PAUSED;
				fprintf(stderr, "mp4: a daemon started anew: the track again from %.0f s\n", g_start_at);
				play_current();
				return;
			}
			/* The same daemon, and the file ran out while nobody heard its
			 * END (it lets go of a client that does not read): as an END,
			 * the rule of a queue handed over (adopt_state) */
			if (!strcmp(v, "stopped") && same && !strcmp(file, g_said_as[0] ? g_said_as : g_lost.file) &&
			    g_lost.state == MU_PLAYING) {
				fprintf(stderr, "mp4: the track ran out while the connection was lost; the next\n");
				snprintf(g_ended, sizeof g_ended, "%s", file);
				advance(false);
				return;
			}
		}
		if (g_unnamed) {
			char file[LIB_PATH];
			int t = muq_current(&g_order);

			line_file(line, file, sizeof file);
			if (t >= 0 && t < g_qn && !strcmp(file, g_q[t])) g_unnamed = false;
		}
		if (g_adopt && adopt_state(line, v)) return;
		/* The track that ended says "stopped" AFTER its END, and by then the
		 * next one has already been asked for. Taken at its word, the queue
		 * reads as stopped for the moment between two tracks - and a game
		 * follows mp4c_playing to decide whether it is heard, so its sound
		 * came up for a tenth of a second at every track change. */
		if (g_advanced && !strcmp(v, "stopped")) { g_advanced = false; return; }
		g_advanced = false;
		g_asked = false;
		g_held_sent = false;           /* answered: it opened */
		g_now.state = !strcmp(v, "playing") ? MU_PLAYING
		            : !strcmp(v, "paused")  ? MU_PAUSED : MU_STOPPED;
	} else if (!strncmp(line, "CHAPTER", 7)) {
		int i;

		field(line, "i", v, sizeof v);
		i = atoi(v);
		if (i >= 0 && i < MAX_CHAPTERS) {
			field(line, "at", v, sizeof v);
			g_ch_at[i] = atof(v);
			field(line, "title", g_ch_title[i], sizeof g_ch_title[i]);
			if (i + 1 > g_nch) g_nch = i + 1;
		}
	} else if (!strncmp(line, "META", 4)) {
		int cur;

		/* The CHAPTER lines follow, and are this file's alone. */
		g_nch = 0;
		/* The file's own tags win where it has them; the folder names stand
		 * in where it does not, which on this card is the artist almost
		 * every time - the rips carry an album tag and no artist one. */
		field(line, "title", v, sizeof v);
		/* The queue's own word for the track: META comes before the STATE
		 * that says it plays, and until then mp4c_path has none */
		cur = muq_current(&g_order);
		if (v[0] && !video_title_of(cur >= 0 && cur < g_qn ? g_q[cur] : NULL, g_now.title, sizeof g_now.title))
			snprintf(g_now.title, sizeof g_now.title, "%s", v);
		field(line, "artist", v, sizeof v);
		if (v[0]) snprintf(g_now.artist, sizeof g_now.artist, "%s", v);
		field(line, "album", v, sizeof v);
		if (v[0]) snprintf(g_now.album, sizeof g_now.album, "%s", v);
		field(line, "len", v, sizeof v);
		g_now.len = atof(v);
		field(line, "sound", v, sizeof v);
		g_sound_now = v[0] ? atoi(v) : -1;
		/* "640x360", or "0x0" - and nothing from a daemon older than video. */
		field(line, "video", v, sizeof v);
		if (sscanf(v, "%dx%d", &g_now.vw, &g_now.vh) != 2 || g_now.vw <= 0 || g_now.vh <= 0)
			g_now.vw = g_now.vh = 0;
		g_told = true;
	} else if (!strncmp(line, "POS", 3)) {
		double at;

		if (g_unnamed) return;
		field(line, "len", v, sizeof v); if (atof(v) > 0) g_now.len = atof(v);
		field(line, "at", v, sizeof v);  at = atof(v);
		/* While a seek is on its way, a position that is not the seek's is
		 * from before it: the once-a-second report sent as the SEEK went
		 * out, or an earlier seek of a held d-pad landing. Taken at its
		 * word it pulled the clock back and then forward again - measured
		 * 2026-09-28, a 635.8 between seeks to 630 and 640, and an M4B,
		 * whose seeks take 700 ms, showing 1010 after 1050 was asked for.
		 * And the next press counts from the shown position, so a held
		 * d-pad also lost ground. Three seconds at most, for a seek that
		 * never lands; speed goes up to 2x, so that is the slack. */
		if (g_seeking) {
			double since = (plat_now_ms() - g_seek_ms) / 1000.0;

			if (at >= g_seek_to - 0.5 && at <= g_seek_to + since * 2 + 1.5)
				g_seeking = false;                          /* it landed */
			else if (since < 3.0)
				return;
			else
				g_seeking = false;
		}
		g_now.at = at;
		g_at_ms = plat_now_ms();
		/* Sound: the file is one that plays. A file that opens and gives
		 * none says "playing" first and ERROR after, so "playing" alone
		 * counts nothing: with Repeat All a queue of such files was asked
		 * for without end. */
		if (at > g_play_from + 0.5) { g_gave = true; g_skips = 0; }
	} else if (!strncmp(line, "SUB", 3)) {
		static char text[1024];
		char path[LIB_PATH * 2], *p;
		double at;
		int stream;

		if (!g_subs_fn) return;
		line_file(line, path, sizeof path);
		field(line, "stream", v, sizeof v); stream = atoi(v);
		field(line, "at", v, sizeof v);     at = atof(v);
		field(line, "for", v, sizeof v);
		field(line, "text", text, sizeof text);
		/* A line's end comes as 0x1f: a real one ends the message */
		for (p = text; *p; p++) if (*p == 0x1f) *p = '\n';
		g_subs_fn(path, stream, at, atof(v), text);
	} else if (!strncmp(line, "END", 3)) {
		line_file(line, g_ended, sizeof g_ended);
		g_skips = 0;
		/* The file before ran out as this one was asked for: its end, which
		 * moves nothing on. The "stopped" behind it is that one's too */
		if (g_unnamed && !strcmp(g_ended, g_before) && strcmp(g_ended, g_played)) { g_advanced = true; return; }
		advance(false);
	} else if (!strncmp(line, "SINK", 4)) {
		field(line, "device", g_sink_said, sizeof g_sink_said);
		g_sink_waiting = false;
		/* Taken as the starting point only when nothing has been asked of
		 * this daemon yet. After that, what was ASKED stands: re-asking
		 * because MP4 fell back would retry a dead headset every tick,
		 * which is the loop aout_apply's comment in main.c describes. */
		if (!g_sink_sent[0])
			snprintf(g_sink_sent, sizeof g_sink_sent, "%s", g_sink_said);
		if (g_pending) play_current();
	} else if (!strncmp(line, "COVER", 5)) {
		int k = (g_cov_head + g_cov_n) % COVER_RING;

		if (g_cov_n == COVER_RING) {           /* the oldest makes room */
			g_cov_head = (g_cov_head + 1) % COVER_RING;
			g_cov_n--;
			k = (g_cov_head + g_cov_n) % COVER_RING;
		}
		field(line, "base", g_cov[k].base, sizeof g_cov[k].base);
		field(line, "file", g_cov[k].file, sizeof g_cov[k].file);
		g_cov_n++;
	} else if (!strncmp(line, "ARTIST", 6)) {
		int k = (g_art_head + g_art_n) % ARTIST_RING;

		if (g_art_n == ARTIST_RING) {          /* the oldest makes room */
			g_art_head = (g_art_head + 1) % ARTIST_RING;
			g_art_n--;
			k = (g_art_head + g_art_n) % ARTIST_RING;
		}
		field(line, "dir", g_art[k].dir, sizeof g_art[k].dir);
		field(line, "name", g_art[k].name, sizeof g_art[k].name);
		g_art_n++;
	} else if (!strncmp(line, "LENGTH", 6)) {
		int k = (g_len_head + g_len_n) % LENGTH_RING;

		if (g_len_n == LENGTH_RING) {          /* the oldest makes room */
			g_len_head = (g_len_head + 1) % LENGTH_RING;
			g_len_n--;
			k = (g_len_head + g_len_n) % LENGTH_RING;
		}
		field(line, "dir", g_len[k].dir, sizeof g_len[k].dir);
		field(line, "s", v, sizeof v);
		g_len[k].s = atof(v);
		g_len_n++;
	} else if (!strncmp(line, "ERROR", 5)) {
		field(line, "why", v, sizeof v);
		fprintf(stderr, "mp4: %s\n", v);
		/* A track that will not open is skipped rather than ending the
		 * album - but not forever: a whole album of files that fail is a
		 * folder problem, and walking it at a frame a track says nothing.
		 * Not one opened held (mp4c_hold_next): the next track's PLAY
		 * would play, and nobody pressed anything; it stops there. */
		if (g_videos) {
			/* Nor a video: the next episode in place of the one asked
			 * for, or after half of one, tells what was not seen yet.
			 * It stops there, and the player says which (vplay_ended) */
			g_held_sent = g_asked = false;
			g_now.state = MU_STOPPED;
			g_over = g_failed = true;
			/* The decoder may have failed before it saw a picture.
			 * Tell it no PLAY follows, even then. */
			sendf("STOP");
		}
		else if (g_held_sent) { g_held_sent = false; music_over(); }
		/* A book's file that failed after it gave sound (the card would
		 * not read on): the book stops there with its place, where the next
		 * file would be played from its start and the place written over
		 * with that */
		else if (g_book && g_gave) music_over();
		else if (++g_skips < 8) advance(true);
		else music_over();
	}
}

/* The file a line names (path=), relative to the card, or "" */
static void line_file(const char *line, char *out, size_t n)
{
	char path[1100];
	size_t root = strlen(g_root);

	out[0] = '\0';
	field(line, "path", path, sizeof path);
	if (!strncmp(path, g_root, root) && path[root] == '/') snprintf(out, n, "%s", path + root + 1);
}

/* The daemon's first word on a queue handed over (mp4c_hand_in): which of
 * its tracks plays now. The file the daemon names, found in the queue, is
 * where it is, wherever the hand left it: a follower that moved on and
 * ended before it could write the file, a menu that started another song.
 * Stopped on the track the hand said was playing, it ran out while nobody
 * listened (between two processes, or under the in-game menu), and the
 * queue goes on to the next, as an END would have. True when that was done
 * and the STATE is used up. */
static bool adopt_state(const char *line, const char *state)
{
	char path[1100];
	size_t root = strlen(g_root);
	int said = g_adopt, i, at = -1;

	g_adopt = 0;
	field(line, "path", path, sizeof path);
	if (!strncmp(path, g_root, root) && path[root] == '/')
		for (i = 0; i < g_qn && at < 0; i++)
			if (!strcmp(path + root + 1, g_q[g_order.order[i]]) ||
			    (i == g_order.pos && g_said_as[0] && !strcmp(path + root + 1, g_said_as)))
				at = i;
	if (at >= 0 && at != g_order.pos) {
		g_order.pos = at;
		g_now.index = at;
	}
	if (!strcmp(state, "stopped") && said == MU_PLAYING && at >= 0) {
		fprintf(stderr, "mp4: the track handed over ran out meanwhile; the next\n");
		line_file(line, g_ended, sizeof g_ended);
		advance(false);
		return true;
	}
	/* Playing a file the queue does not have: the queue is not the one
	 * playing any more, and an END would go on into the wrong album */
	if (at < 0 && strcmp(state, "stopped") && g_qn > 0) {
		fprintf(stderr, "mp4: the daemon plays a file the queue handed over has not; no queue\n");
		for (i = 0; i < g_qn; i++) free(g_q[i]);
		free(g_q);
		g_q = NULL;
		g_qn = 0;
		g_qleft++;
		muq_free(&g_order);
	}
	return false;
}

/* A headset's own play, pause, next and previous, which btplayer reads off its
 * AVRCP keyboard and writes as `<action> <stamp>` (tools/btplayer.c). Here and
 * not in any one screen, because mp4c_poll runs wherever MP4 matters - the
 * shelf, the menus, a game's tick, MP4's own screens. Only ever MP4, even in
 * a game: pausing the music is what brings the game's sound back, and a
 * headset's button never reaches into the game itself - Eric's call,
 * 2026-09-26. A new stamp is a new press; the one found at start is only
 * noted. Read every tenth of a second, before anything that could return
 * early, so a press made while MP4 was not running is used up, not replayed
 * later. */
static void headset_keys(void)
{
	static unsigned looked;
	static long     seen;
	static bool     primed;
	unsigned now = plat_now_ms();
	char     act[16];
	long     stamp;
	FILE    *f;

	if (primed && now - looked < 100) return;
	looked = now;
	f = fopen("/tmp/zyperos_btkey", "r");
	if (f && fscanf(f, "%15s %ld", act, &stamp) == 2 && stamp != seen) {
		bool fresh = primed;

		seen = stamp;
		if (fresh) {
			fprintf(stderr, "mp4: headset %s\n", act);
			if (!strcmp(act, "toggle"))     mp4c_toggle();
			else if (!strcmp(act, "pause")) { if (g_now.state == MU_PLAYING) sendf("PAUSE"); }
			else if (!strcmp(act, "next"))  mp4c_next();
			else if (!strcmp(act, "prev"))  mp4c_prev();
		}
	}
	if (f) fclose(f);
	primed = true;
}

static void snap_send(void);
static void bands_lapse(void);

/* What the daemon has said since the last look, and what it is to be told */
static void look(void)
{
	ssize_t got;
	unsigned now;

	headset_keys();
	bands_lapse();

	/* Reconnect whenever there is a queue to look after, not only when a
	 * play is waiting: a daemon that restarts mid-album would otherwise
	 * finish the track it was on and stop, because its END went to a socket
	 * nobody was reading. */
	if (g_fd < 0) {
		if ((!g_pending && g_qn == 0 && !g_snap_want[0] && !g_idx.wanted) || !connected()) return;
	}
	snap_send();
	now = plat_now_ms();
	for (;;) {
		got = recv(g_fd, g_in + g_have, sizeof g_in - g_have - 1, MSG_DONTWAIT);
		if (got == 0) { drop("closed by MP4", 0); return; }
		if (got < 0) {
			if (errno != EAGAIN && errno != EWOULDBLOCK) drop("receive failed", errno);
			break;
		}
		g_have += (size_t)got;
		g_in[g_have] = '\0';
		for (;;) {
			char *nl = memchr(g_in, '\n', g_have);
			size_t used;

			if (!nl) break;
			*nl = '\0';
			event(g_in);
			if (g_fd < 0) return;              /* the event dropped us */
			used = (size_t)(nl - g_in) + 1;
			memmove(g_in, nl + 1, g_have - used);
			g_have -= used;
		}
		if (g_have >= sizeof g_in - 1) g_have = 0;
	}
	/* Where nobody polled for a while, the word of the run asked for was
	 * waiting: it is read by now, and the run not asked for again */
	index_send(now);
}

static void (*g_polled_fn)(void);    /* see mp4c_polled_by */

void mp4c_polled_by(void (*fn)(void)) { g_polled_fn = fn; }

void mp4c_poll(void)
{
	look();
	if (g_polled_fn) g_polled_fn();
}

void mp4c_play(const char *const *paths, int n, int start, double at, bool book,
                double speed, const char *artist, const char *album)
{
	int i, k = 0;

	for (i = 0; i < g_qn; i++) free(g_q[i]);
	free(g_q);
	g_q = calloc((size_t)(n > 0 ? n : 1), sizeof *g_q);
	g_qn = 0;
	g_qleft++;
	if (!g_q) return;
	for (i = 0; i < n; i++) {
		/* A tab or a newline is structure on the wire; a name holding one
		 * would arrive as a different path. Nobody names a song that way,
		 * and the one that did is left out rather than misplayed. */
		if (strpbrk(paths[i], "\t\n")) { if (i < start) start--; continue; }
		g_q[k] = strdup(paths[i]);
		if (g_q[k]) k++;
	}
	g_qn = k;
	muq_free(&g_order);
	g_book = book;
	/* mp4c_play_videos sets it for its own call and nothing else does. */
	if (!g_videos_call) g_videos = false;
	g_speed = speed >= 0.5 && speed <= 2.0 ? speed : 1.0;
	muq_init(&g_order, k, start >= 0 && start < k ? start : 0,
	         book ? MUQ_IN_ORDER : g_videos ? g_video_mode : g_aside_mode >= 0 ? (muq_mode)g_aside_mode : g_mode, plat_now_ms() * 2654435761u + 1);
	g_lost.live = false;
	g_skips = 0;
	g_start_at = at > 0 ? at : 0;
	g_ran_out = false;
	g_ended[0] = '\0';
	g_names_each = !artist && !album;
	snprintf(g_artist, sizeof g_artist, "%s", artist ? artist : "");
	snprintf(g_album, sizeof g_album, "%s", album ? album : "");
	/* One line each: an index written before the daemon made a tag one line
	 * (src/mp4d/tags.c) can still hold a name of two, and the queue's
	 * hand-over file refuses a queue with one (src/mp4hand.h) */
	one_line(g_artist);
	one_line(g_album);
	/* Held: Now Playing shows it paused at its place at once, before a
	 * daemon that is still starting has said so */
	if (g_start_held) {
		int t = muq_current(&g_order);

		if (t >= 0 && t < g_qn) {
			now_for(g_q[t]);
			g_now.state = MU_PAUSED;
		}
	}
	play_current();
}

void mp4c_hold_next(void) { g_start_held = true; }

bool mp4c_hand_out(mp4hand *h)
{
	int i;

	memset(h, 0, sizeof *h);
	if (g_qn <= 0 || !g_order.order || g_order.n != g_qn) return false;
	h->order = calloc((size_t)g_qn, sizeof *h->order);
	h->track = calloc((size_t)g_qn, sizeof *h->track);
	if (!h->order || !h->track) { mp4hand_free(h); return false; }
	h->n = g_qn;
	for (i = 0; i < g_qn; i++) {
		h->order[i] = g_order.order[i];
		if (!(h->track[i] = strdup(g_q[i]))) { mp4hand_free(h); return false; }
	}
	h->pos = g_order.pos >= 0 && g_order.pos < g_qn ? g_order.pos : 0;
	h->state = g_now.state == MU_PLAYING || g_asked ? MH_PLAYING
	         : g_now.state == MU_PAUSED ? MH_PAUSED : MH_STOPPED;
	h->at = g_now.state == MU_PLAYING ? mp4c_at_live() : g_now.at;
	if (!(h->at >= 0)) h->at = 0;
	h->mode = g_order.mode;
	h->seed = g_order.seed;
	h->book = g_book;
	h->videos = g_videos;
	h->each = g_order.each;
	h->names_each = g_names_each;
	h->speed = g_speed;
	snprintf(h->root, sizeof h->root, "%s", g_root);
	snprintf(h->artist, sizeof h->artist, "%s", g_artist);
	snprintf(h->album, sizeof h->album, "%s", g_album);
	return true;
}

/* The queue is `h`'s from here on, in place of the one there was; false for
 * one with no tracks, or another card's, which leaves none */
static bool queue_take(const mp4hand *h)
{
	int i, k = 0;

	for (i = 0; i < g_qn; i++) free(g_q[i]);
	free(g_q);
	g_q = NULL;
	g_qn = 0;
	g_qleft++;
	muq_free(&g_order);
	g_pending = 0;
	g_play_id = 0;
	g_adopt = 0;
	g_advanced = g_start_held = g_held_sent = g_ran_out = false;
	g_ended[0] = '\0';
	g_skips = 0;
	g_start_at = 0;
	g_nch = 0;
	g_lost.live = false;           /* the queue taken is as its file says, and as the daemon finds it */
	if (!h || h->n <= 0 || strcmp(h->root, g_root)) return false;
	g_q = calloc((size_t)h->n, sizeof *g_q);
	if (g_q && muq_init(&g_order, h->n, 0, (muq_mode)h->mode, h->seed))
		for (k = 0; k < h->n && (g_q[k] = strdup(h->track[k])); k++) ;
	if (k < h->n) {
		for (i = 0; i < k; i++) free(g_q[i]);
		free(g_q);
		g_q = NULL;
		muq_free(&g_order);
		return false;
	}
	g_qn = h->n;
	memcpy(g_order.order, h->order, (size_t)h->n * sizeof *h->order);
	g_order.pos = h->pos;
	g_order.seed = h->seed;
	g_order.each = h->each;
	g_book = h->book;
	g_videos = h->videos;
	g_speed = h->speed >= 0.5 && h->speed <= 2.0 ? h->speed : 1.0;
	g_names_each = h->names_each;
	snprintf(g_artist, sizeof g_artist, "%s", h->artist);
	snprintf(g_album, sizeof g_album, "%s", h->album);
	g_start_at = h->at;
	/* A track taken over as it plays: its sound is counted from any second */
	g_gave = false;
	g_play_from = -1;
	now_for(g_q[muq_current(&g_order)]);
	g_start_at = 0;
	return true;
}

void mp4c_hand_in(const mp4hand *h)
{
	/* A whole announcement from the daemon, which only a new connection
	 * gets: mp4c_poll connects again, as there is a queue to look after */
	drop("a queue handed over", 0);
	if (!queue_take(h)) {
		g_now.state = MU_OFF;
		return;
	}
	g_now.state = h->state == MH_PLAYING ? MU_PLAYING : h->state == MH_PAUSED ? MU_PAUSED : MU_STOPPED;
	g_at_ms = plat_now_ms();
	if (h->state != MH_STOPPED) g_adopt = g_now.state;
}

/* The queue put by for a video beside it (mp4c_aside), or for songs */
static bool    g_aside, g_aside_had, g_aside_song;
static mp4hand g_aside_queue;

bool mp4c_aside_on(void) { return g_aside; }
bool mp4c_waiting(void) { return g_pending || g_asked; }
bool mp4c_opening(void) { return g_videos && g_unnamed && g_asked; }

static void aside_begin(bool song)
{
	if (!g_aside) g_aside_had = mp4c_hand_out(&g_aside_queue);
	g_aside = true;
	g_aside_song = song;
}

static void aside(const char *path, double at, bool held)
{
	const muq_mode was = g_video_mode;

	/* The same one again, held at its end: its last picture stays up until
	 * the new one is out (mp4c_round_of) */
	g_again = g_aside && held;
	aside_begin(false);
	g_video_mode = MUQ_IN_ORDER;
	g_start_held = held;
	mp4c_play_videos(&path, 1, 0, at, 1.0, "", "");
	g_video_mode = was;
}

void mp4c_aside(const char *path, double at) { aside(path, at, false); }
void mp4c_aside_held(const char *path, double at) { aside(path, at, true); }

/* Until another is opened: aside() begins each in order. A video's alone:
 * songs beside it have their own way round. */
void mp4c_aside_loop(bool on) { if (g_aside && !g_aside_song) muq_set_mode(&g_order, on ? MUQ_REPEAT_ONE : MUQ_IN_ORDER); }
bool mp4c_aside_loops(void) { return g_aside && !g_aside_song && g_order.mode == MUQ_REPEAT_ONE; }

void mp4c_aside_songs(const char *const *paths, int n, bool shuffled)
{
	aside_begin(true);
	g_aside_mode = shuffled ? MUQ_SHUFFLE : MUQ_REPEAT_ALL;
	mp4c_play(paths, n, shuffled && n > 0 ? (int)((plat_now_ms() * 2654435761u >> 7) % (unsigned)n) : 0, 0, false, 1.0, NULL, NULL);
	g_aside_mode = -1;
}

void mp4c_aside_quiet(void)
{
	aside_begin(true);
	mp4c_stop();
}

void mp4c_aside_over(void)
{
	if (!g_aside || !g_aside_song) return;
	g_aside = false;
	mp4hand_free(&g_aside_queue);
}

void mp4c_aside_end(void)
{
	const mp4hand *h = &g_aside_queue;

	if (!g_aside) return;
	g_aside = false;
	/* What played goes on over it, or waits where it was: a PLAY takes the
	 * place of what the daemon has, so there is no STOP before it whose
	 * "stopped" would come after. Nothing to go back to, and it stops. */
	if (!queue_take(g_aside_had ? h : NULL) || h->state == MH_STOPPED) {
		mp4c_stop();
	} else {
		g_start_at = h->at;
		g_start_held = h->state == MH_PAUSED;
		play_current();
	}
	mp4hand_free(&g_aside_queue);
}

void mp4c_play_videos(const char *const *paths, int n, int start, double at,
                       double speed, const char *artist, const char *album)
{
	g_videos = g_videos_call = true;
	mp4c_play(paths, n, start, at, false, speed, artist, album);
	g_videos_call = false;
}

void mp4c_play_films(const char *const *paths, int n, int start, double at, double speed)
{
	mp4c_play_videos(paths, n, start, at, speed, NULL, NULL);
	g_order.each = true;
}

bool mp4c_is_videos(void) { return g_videos; }

void mp4c_places_by(double (*fn)(const char *track)) { g_place_fn = fn; }

void mp4c_speeds_by(double (*fn)(const char *track)) { g_speed_fn = fn; }

double mp4c_began_at(void) { return g_began; }

void mp4c_names_by(void (*fn)(const char *track, char *artist, size_t an,
                               char *album, size_t aln))
{
	g_names_fn = fn;
}

bool mp4c_video(void) { return g_now.vw > 0 && g_now.state != MU_OFF; }

bool mp4c_video_page(void)
{
	if (!g_videos || g_qn <= 0) return mp4c_video();
	return g_now.vw > 0 || !g_told || g_unnamed;
}

bool mp4c_to_play(void)
{
	if (g_unnamed) return !g_start_held && !g_held_sent;
	return (g_lost.live ? g_lost.state : g_now.state) == MU_PLAYING;
}

static unsigned g_shown;            /* see mp4c_video_shown */

unsigned mp4c_video_shown(void) { return g_shown; }

void mp4c_video_show(bool on)
{
	g_shown += on && !g_show_want;
	g_show_want = on;
	show_send();
}

bool mp4c_video_asked(void) { return g_show_want; }

void mp4c_bands_keep(void)
{
	g_bands_until = plat_now_ms() + MP4C_BANDS_LEASE;
	if (!g_bands_want) {
		g_bands_want = true;
		g_bands_ms = 0;
		show_send();
	}
}

/* The lease run out: no frame of bars for a while, so nobody is looking */
static void bands_lapse(void)
{
	if (!g_bands_want || (int)(plat_now_ms() - g_bands_until) < 0) return;
	g_bands_want = false;
	g_bands_ms = 0;
	show_send();
}

bool mp4c_bands(uint8_t out[MP4C_BANDS], unsigned *age_ms)
{
	if (!g_bands_ms || !g_bands_want) return false;
	memcpy(out, g_bands, sizeof g_bands);
	if (age_ms) *age_ms = plat_now_ms() - g_bands_ms;
	return true;
}

/* What is wanted, sent once there is a daemon to send it to: the first snap
 * asked of a launcher whose MP4 has not started yet starts it, and goes out
 * when it answers (mp4c_poll). */
static void snap_send(void)
{
	if (g_fd < 0) return;
	if (g_snap_request == g_snap_want_request && !strcmp(g_snap_sent, g_snap_want) &&
	    g_snap_vol == g_snap_want_vol &&
	    g_snap_hold == g_snap_want_hold)
		return;
	snprintf(g_snap_sent, sizeof g_snap_sent, "%s", g_snap_want);
	g_snap_vol = g_snap_want_vol;
	g_snap_hold = g_snap_want_hold;
	g_snap_request = g_snap_want_request;
	sendf("SNAP\tpath=%s\tvol=%d\thold=%d\trequest=%u", g_snap_sent, g_snap_vol,
	      g_snap_hold ? 1 : 0, g_snap_request);
}

void mp4c_snap(const char *path, int vol, bool hold, unsigned request)
{
	/* A tab or a line break would end the line's field or the line */
	if (!path || strpbrk(path, "\t\n")) path = "";
	snprintf(g_snap_want, sizeof g_snap_want, "%s", path);
	g_snap_want_request = *path ? request : 0;
	g_snap_want_vol = vol;
	g_snap_want_hold = *path && hold;
	/* A stop with no daemon needs no daemon */
	if (g_fd < 0 && (!*path || !connected())) return;
	snap_send();
}

void mp4c_toggle(void)
{
	/* A video that is still opening is what it will be (mp4c_to_play), not
	 * what the one before it was: held as it opens, and let go again, where
	 * a second PLAY would open it from the start */
	const bool opens = mp4c_opening();

	if (opens ? !g_held_sent : g_now.state == MU_PLAYING) {
		g_held_sent = opens;
		sendf("PAUSE");
	} else if (opens || g_now.state == MU_PAUSED) {
		g_held_sent = false;
		g_asked = true;
		if (g_before_heard) g_before_heard();   /* see play_current */
		sendf("RESUME");
	}
	else if (g_qn > 0) play_current();
}

void mp4c_go_on(void)
{
	if (g_unnamed ? !mp4c_to_play() : g_now.state != MU_PLAYING) mp4c_toggle();
}

void mp4c_on_before_heard(void (*fn)(void)) { g_before_heard = fn; }

bool mp4c_named(void) { return !g_unnamed; }

unsigned mp4c_round_of(void) { return g_round; }

unsigned mp4c_play_id(void)
{
	return mp4c_named() && (g_now.state == MU_PLAYING || g_now.state == MU_PAUSED) ? g_play_id : 0;
}
bool mp4c_lost(void) { return g_lost.live; }

bool mp4c_heard(void) { return g_now.state == MU_PLAYING || g_asked; }

void mp4c_sink(const char *device)
{
	const char *dev = device && device[0] ? device : "default";

	if (g_fd < 0 || !g_sink_said[0]) return;   /* not connected, or not heard from */
	if (!strcmp(dev, g_sink_sent)) return;
	snprintf(g_sink_sent, sizeof g_sink_sent, "%s", dev);
	g_sink_ms = plat_now_ms();
	g_sink_waiting = true;
	sendf("SINK\tdevice=%s", dev);
	fprintf(stderr, "mp4: sink -> %s\n", dev);
}

void mp4c_channels(const char *mode)
{
	const char *m = mode && mode[0] ? mode : "stereo";

	if (g_fd < 0 || !g_sink_said[0]) return;   /* not connected, or not heard from */
	if (!strcmp(m, g_chan_sent)) return;
	snprintf(g_chan_sent, sizeof g_chan_sent, "%s", m);
	sendf("CHANNELS\tmode=%s", m);
	fprintf(stderr, "mp4: channels -> %s\n", m);
}

void mp4c_eq(const int8_t db[5], bool live)
{
	char bands[32], said[40];

	if (g_fd < 0 || !g_sink_said[0]) return;   /* not connected, or not heard from */
	snprintf(bands, sizeof bands, "%d,%d,%d,%d,%d", db[0], db[1], db[2], db[3], db[4]);
	snprintf(said, sizeof said, "%s live=%d", bands, live ? 1 : 0);
	if (!strcmp(said, g_eq_sent)) return;
	snprintf(g_eq_sent, sizeof g_eq_sent, "%s", said);
	sendf("EQ\tbands=%s\tlive=%d", bands, live ? 1 : 0);
	/* Which output's curve MP4 now plays, in the log: a "the bass does
	 * nothing" report says whether the bands ever reached it */
	fprintf(stderr, "mp4: eq -> %s, on %s\n", said, g_sink_said);
}

void mp4c_gain(int db)
{
	if (g_fd < 0 || !g_sink_said[0]) return;   /* not connected, or not heard from */
	if (db == g_gain_sent) return;
	g_gain_sent = db;
	if (local_red(db)) sendf("GAIN\tred=%d", local_red(db));
	else sendf("GAIN\tdb=%d", db);
}

void mp4c_sink_again(void)
{
	/* Forget what was asked, so the next mp4c_sink sends even an unchanged
	 * device. Only while connected and heard from: an empty ask otherwise
	 * means "not known yet", which the SINK answer fills in. */
	if (g_fd >= 0 && g_sink_said[0]) g_sink_sent[0] = '\0';
}

bool mp4c_sink_settled(void)
{
	/* The daemon answers a SINK after its retries, which are a second at
	 * most; a little over that, and it is taken as done either way. */
	if (g_fd < 0 || !g_sink_waiting) return true;
	return plat_now_ms() - g_sink_ms > 1200;
}

const char *mp4c_sink_now(void)
{
	/* Not while a SINK is unanswered: until then it is the device before -
	 * the same stale-report trouble as Diatom's, see aout_send in main.c. */
	return g_fd >= 0 && g_sink_said[0] && !g_sink_waiting ? g_sink_said : "";
}

void mp4c_next(void)
{
	const int was = muq_current(&g_order);

	if (g_book && g_nch > 1) {
		int c = mp4c_chapter_now();

		if (c + 1 < g_nch) { seek_to(g_ch_at[c + 1]); return; }
	}
	if (muq_next(&g_order) >= 0) play_on(was);
}

/* Seek, and hold the shown position there until the daemon says it landed:
 * see the POS case in event(). */
static void seek_to(double t)
{
	g_now.at = t;                  /* shown at once, confirmed by a POS */
	g_at_ms = plat_now_ms();
	g_seeking = true;
	g_wind = 0;                    /* the daemon ends one for a seek */
	g_seek_to = t;
	g_seek_ms = plat_now_ms();
	sendf("SEEK\tat=%.1f", t);
}

void mp4c_prev(void)
{
	const int was = muq_current(&g_order);

	/* The way every player does it: three seconds in, "back" means the start
	 * of this track; before that it means the one before - and where there is
	 * none before, the start of this one again. */
	if (g_book && g_nch > 1) {
		int c = mp4c_chapter_now();
		double into = c >= 0 ? g_now.at - g_ch_at[c] : 0;

		if (c >= 0 && into > 3.0) { seek_to(g_ch_at[c]); return; }
		if (c > 0)                { seek_to(g_ch_at[c - 1]); return; }
	}
	if (g_now.at > 3.0 || muq_prev(&g_order) < 0) seek_to(0);
	else play_on(was);
}

void mp4c_seek_by(double delta)
{
	double t = g_now.at + delta;

	if (g_now.state != MU_PLAYING && g_now.state != MU_PAUSED) return;
	if (t < 0) t = 0;
	if (g_now.len > 0 && t > g_now.len - 1) t = g_now.len - 1;
	seek_to(t);
}

void mp4c_wind(double x)
{
	/* Nothing to wind until the file is open: the state is the one's before */
	if (x == g_wind || g_unnamed || (g_now.state != MU_PLAYING && g_now.state != MU_PAUSED)) return;
	/* A seek on its way is over: the picture is what counts now */
	g_seeking = false;
	g_wind = x;
	sendf("WIND\tx=%g", x);
}

double mp4c_winding(void) { return g_wind; }

void mp4c_step(int by)
{
	if (!g_unnamed && g_now.state == MU_PAUSED && g_wind == 0) sendf("STEP\tby=%d", by);
}

void mp4c_stop(void)
{
	g_lost.live = false;
	g_play_id = run_new();  /* disregard late answers to the stopped PLAY */
	sendf("STOP");
	/* Stopped here at once rather than when the daemon says so: what reads
	 * MP4 as heard (the top bar's mark and track, the menu music held quiet,
	 * SELECT opening Now Playing) lets go on the next frame, and a STOP with
	 * no daemon to hear it still stops. Nothing waits to be played either. */
	g_pending = 0;
	g_asked = g_start_held = g_held_sent = g_unnamed = false;
	if (g_now.state == MU_PLAYING || g_now.state == MU_PAUSED) g_now.state = MU_STOPPED;
}

bool mp4c_uses_video_folder(const char *dir)
{
	if (!g_videos || !dir || !*dir) return false;
	const size_t len = strlen(dir);
	for (int i = 0; i < g_qn; i++)
		if (!strncmp(dir, g_q[i], len) && g_q[i][len] == '/') return true;
	return false;
}

/* STOP alone keeps a queue that the next press can start again. Once a
 * folder changes type, neither its order nor its end rule is valid. */
void mp4c_discard_videos(void)
{
	if (!g_videos) return;
	queue_take(NULL);
	/* Clear the queue before STOP so its late-reply guard survives. */
	mp4c_stop();
	g_videos = g_stop_at_end = g_over = g_failed = false;
	g_now = (mu_now){ .state = MU_STOPPED };
}

bool mp4c_cover_ask(const char *track, const char *base)
{
	if (strpbrk(track, "\t\n") || strpbrk(base, "\t\n")) return false;
	if (!connected()) return false;
	sendf("COVER\tpath=%s/%s\tbase=%s", g_root, track, base);
	return g_fd >= 0;
}

bool mp4c_cover_take(char *base, size_t bn, char *file, size_t fn)
{
	if (g_cov_n == 0) return false;
	snprintf(base, bn, "%s", g_cov[g_cov_head].base);
	snprintf(file, fn, "%s", g_cov[g_cov_head].file);
	g_cov_head = (g_cov_head + 1) % COVER_RING;
	g_cov_n--;
	return true;
}

bool mp4c_artist_ask(const char *dir)
{
	if (strpbrk(dir, "\t\n")) return false;
	if (!connected()) return false;
	sendf("ARTIST\tdir=%s/%s", g_root, dir);
	return g_fd >= 0;
}

bool mp4c_artist_take(char *dir, size_t dn, char *name, size_t nn)
{
	size_t root = strlen(g_root);
	const char *d;

	if (g_art_n == 0) return false;
	d = g_art[g_art_head].dir;
	/* Handed back as it was asked, under the music root. */
	if (!strncmp(d, g_root, root) && d[root] == '/') d += root + 1;
	snprintf(dir, dn, "%s", d);
	snprintf(name, nn, "%s", g_art[g_art_head].name);
	g_art_head = (g_art_head + 1) % ARTIST_RING;
	g_art_n--;
	return true;
}

bool mp4c_lyrics_ask(const char *track, const char *file)
{
	if (strpbrk(track, "\t\n\r") || strpbrk(file, "\t\n\r")) return false;
	if (!connected()) return false;
	sendf("LYRICS\tpath=%s/%s\tfile=%s", g_root, track, file);
	return g_fd >= 0;
}

bool mp4c_lyrics_take(char *track, size_t n, bool *ok)
{
	size_t root = strlen(g_root);
	const char *p = g_lyr_path;

	if (!g_lyr_got) return false;
	g_lyr_got = false;
	if (!strncmp(p, g_root, root) && p[root] == '/') p += root + 1;
	snprintf(track, n, "%s", p);
	*ok = g_lyr_ok;
	return true;
}

void mp4c_index_ask(void)
{
	if (g_idx.wanted) { g_idx.again = true; return; }
	g_idx.wanted = true;
	g_idx.run = run_new();
	g_idx.sent = g_idx.heard = g_idx.ended = false;
	g_idx.done = g_idx.n = g_idx.songs = g_idx.videos = 0;
	if (connected()) index_send(plat_now_ms());
}

void mp4c_index_now(mp4c_index_run *out)
{
	*out = (mp4c_index_run){ g_idx.wanted, g_idx.done, g_idx.n, g_idx.songs };
}

bool mp4c_index_take(bool *changed)
{
	if (!g_idx.ended) return false;
	g_idx.ended = false;
	if (changed) *changed = g_idx.changed;
	return true;
}

bool mp4c_index_videos_take(void)
{
	const bool r = g_idx.videos_new;

	g_idx.videos_new = false;
	return r;
}

bool mp4c_length_ask(const char *dir)
{
	if (strpbrk(dir, "\t\n")) return false;
	if (!connected()) return false;
	sendf("LENGTH\tdir=%s/%s", g_root, dir);
	return g_fd >= 0;
}

bool mp4c_length_take(char *dir, size_t dn, double *s)
{
	size_t root = strlen(g_root);
	const char *d;

	if (g_len_n == 0) return false;
	d = g_len[g_len_head].dir;
	if (!strncmp(d, g_root, root) && d[root] == '/') d += root + 1;
	snprintf(dir, dn, "%s", d);
	*s = g_len[g_len_head].s;
	g_len_head = (g_len_head + 1) % LENGTH_RING;
	g_len_n--;
	return true;
}

void mp4c_shot_now(const char *const *paths, int n, int index, muq_mode mode, const mu_now *now)
{
	int i;

	for (i = 0; i < g_qn; i++) free(g_q[i]);
	free(g_q);
	g_qn = 0;
	g_qleft++;
	if (!(g_q = calloc((size_t)(n > 0 ? n : 1), sizeof *g_q))) return;
	for (i = 0; i < n; i++)
		if ((g_q[g_qn] = strdup(paths[i]))) g_qn++;
	muq_free(&g_order);
	/* In order whatever `mode` says, so a shot is the same every time */
	muq_init(&g_order, g_qn, index >= 0 && index < g_qn ? index : 0, MUQ_IN_ORDER, 1);
	g_mode = mode;
	g_now = *now;
	g_now.index = g_order.pos;
	g_now.count = g_qn;
}

/* ...and a queue of videos */
void mp4c_shot_videos(const char *const *paths, int n, int index, const mu_now *now)
{
	mp4c_shot_now(paths, n, index, MUQ_IN_ORDER, now);
	g_videos = true;
}

bool mp4c_same_songs(const char *const *paths, int n)
{
	if (g_videos || g_book || n != g_qn) return false;
	for (int i = 0; i < n; ++i)
		if (strcmp(paths[i], g_q[i])) return false;
	return true;
}

const char *mp4c_track(int i)
{
	return i >= 0 && i < g_qn ? g_q[g_order.order[i]] : NULL;
}

void mp4c_tracks_moved(bool (*now)(const char *path, char *out, size_t n, void *ctx), void *ctx)
{
	const int cur = (g_now.state == MU_PLAYING || g_now.state == MU_PAUSED) ? muq_current(&g_order) : -1;
	char to[LIB_PATH];
	int i;

	for (i = 0; i < g_qn; i++) {
		char *s;

		if (!now(g_q[i], to, sizeof to, ctx) || !(s = strdup(to))) continue;
		/* The player has the track that plays open by the path it was
		 * given, and names it so in what it says until the next PLAY */
		if (i == cur && !g_said_as[0]) snprintf(g_said_as, sizeof g_said_as, "%s", g_q[i]);
		free(g_q[i]);
		g_q[i] = s;
		g_qleft++;             /* its old folder has one song less in it */
	}
}

bool mp4c_queue_put(const char *path, bool next)
{
	char **bigger, *copy;
	int at, i;

	/* A tab or a line's end in a path would be another field or another
	 * command to MP4: no such song is queued, as mp4c_play queues none */
	if (g_qn <= 0 || g_book || g_videos || !path || !path[0] || strpbrk(path, "\t\n\r")) return false;
	/* A list that played to its end is stopped with its songs still here:
	 * a song put into it would wait for nothing, so it is no list to put
	 * one in, and the caller plays the song. A song asked for and not yet
	 * answered (between two tracks, or at a start) is a list that plays */
	if (g_now.state != MU_PLAYING && g_now.state != MU_PAUSED && !g_asked && !g_pending) return false;
	/* Where it goes in the list: after the track playing when the order
	 * is the list's own, so the list stays the order; at its end when it
	 * is shuffled, or put last */
	at = next && g_order.mode != MUQ_SHUFFLE ? muq_current(&g_order) + 1 : g_qn;
	if (!(copy = strdup(path))) return false;
	if (!(bigger = realloc(g_q, sizeof *g_q * (size_t)(g_qn + 1)))) { free(copy); return false; }
	g_q = bigger;
	if (!muq_insert(&g_order, at, next)) { free(copy); return false; }
	for (i = g_qn; i > at; i--) g_q[i] = g_q[i - 1];
	g_q[at] = copy;
	g_qn++;
	g_names_each = true;
	g_now.index = g_order.pos;
	g_now.count = g_qn;
	return true;
}

unsigned mp4c_queue_left(void) { return g_qleft; }

bool mp4c_queue_remove(int i)
{
	int t = muq_remove(&g_order, i), k;

	if (t < 0 || t >= g_qn) return false;
	free(g_q[t]);
	for (k = t; k + 1 < g_qn; k++) g_q[k] = g_q[k + 1];
	g_qn--;
	g_qleft++;
	g_now.index = g_order.pos;
	g_now.count = g_qn;
	return true;
}

bool mp4c_queue_jump(int i)
{
	if (g_book || g_videos || i == g_order.pos || muq_jump(&g_order, i) < 0) return false;
	play_current();
	return true;
}

bool mp4c_clip_jump(int i)
{
	const int was = muq_current(&g_order);
	if (!g_videos || g_order.each || i == g_order.pos || muq_jump(&g_order, i) < 0) return false;
	play_on(was);
	return true;
}

const char *mp4c_upcoming(void)
{
	int t = muq_upcoming(&g_order);

	return t >= 0 && t < g_qn ? g_q[t] : NULL;
}

void mp4c_set_mode(muq_mode m)
{
	if ((int)m < 0 || m >= MUQ_MODES) m = MUQ_IN_ORDER;
	g_mode = m;
	if (g_book || g_videos) return;      /* see mp4c_play */
	muq_set_mode(&g_order, m);
	g_now.index = g_order.pos;
}

bool mp4c_is_book(void) { return g_book; }

void mp4c_set_speed(double x)
{
	if (x < 0.5 || x > 2.0) return;
	g_speed = x;
	g_now.speed = x;
	if (g_now.state == MU_PLAYING || g_now.state == MU_PAUSED) sendf("SPEED\tx=%.2f", x);
}

double mp4c_speed(void) { return g_speed; }

int mp4c_chapters(void) { return g_nch; }

const char *mp4c_chapter_title(int i) { return i >= 0 && i < g_nch ? g_ch_title[i] : ""; }

int mp4c_chapter_now(void)
{
	int i, c = -1;

	/* Half a second of slack: a seek to a chapter's start is shown at once
	 * and confirmed a moment later, and should read as that chapter. */
	for (i = 0; i < g_nch; i++)
		if (g_ch_at[i] <= g_now.at + 0.5) c = i;
	return c;
}

bool mp4c_take_ran_out(void)
{
	bool r = g_ran_out;

	g_ran_out = false;
	return r;
}

bool mp4c_take_ended(char *out, size_t n)
{
	if (!g_ended[0]) return false;
	snprintf(out, n, "%s", g_ended);
	g_ended[0] = '\0';
	return true;
}

void mp4c_stop_at_end(bool on) { g_stop_at_end = on; }

bool mp4c_take_over(void)
{
	bool r = g_over;

	g_over = false;
	return r;
}

void mp4c_drop_over(void) { if (!g_failed) g_over = false; }

bool mp4c_take_failed(void)
{
	bool r = g_failed;

	g_failed = false;
	return r;
}

muq_mode mp4c_mode(void) { return g_mode; }

void mp4c_set_video_mode(muq_mode m)
{
	if (m != MUQ_REPEAT_ALL && m != MUQ_REPEAT_ONE) m = MUQ_IN_ORDER;
	g_video_mode = m;
	if (!g_videos) return;
	muq_set_mode(&g_order, m);
	g_now.index = g_order.pos;
}

muq_mode mp4c_video_mode(void) { return g_video_mode; }

const mu_now *mp4c_now(void) { return &g_now; }

double mp4c_at_live(void)
{
	double at = g_now.at, since;

	if (g_now.state != MU_PLAYING || g_wind != 0 || !g_at_ms) return at;
	/* On from the last report at the speed it plays, but never more than
	 * a report and a half past it: a daemon that has stopped saying is not
	 * run away from */
	since = (double)(plat_now_ms() - g_at_ms) / 1000.0 * g_speed;
	if (since > 1.5) since = 1.5;
	at += since;
	return g_now.len > 0 && at > g_now.len ? g_now.len : at;
}

const char *mp4c_path(void)
{
	int t = muq_current(&g_order);

	if (g_now.state == MU_OFF || g_now.state == MU_STOPPED) return "";
	return t >= 0 && t < g_qn ? g_q[t] : "";
}

bool mp4c_playing(void) { return g_now.state == MU_PLAYING; }
