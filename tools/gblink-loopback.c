/* SPDX-License-Identifier: GPL-3.0-only */
/* Two Gambatte cores linked over loopback, on a computer: the Link Cable's
 * core side (src/link.h, mk/patches/gambatte-link.patch) without two
 * handhelds.
 *
 *     cc -O2 -o gblink-loopback tools/gblink-loopback.c -Idiatom/src -ldl -lpthread
 *     ./gblink-loopback path/to/gambatte_libretro.{so,dylib}
 *     ./gblink-loopback --reply-lost path/to/gambatte_libretro.{so,dylib}
 *
 * The core is the pinned gambatte-libretro with the patch, built for the
 * computer (`make platform=osx` or `platform=unix` in its tree). Two
 * processes each load it with a ROM made here, a few bytes of Game Boy code:
 * the server's game clocks a byte out every transfer (the master, internal
 * clock) and counts, the client's waits for one (the slave, external clock)
 * and counts, each keeping what it got at $C000 and its count at $C001, and
 * its transfers in all at $C002 (16 bits: the count goes round four times a
 * second). What it got less its count, the difference each phase holds
 * steady, it keeps at $C004 in one store, between the two above: a frame
 * can end between two stores, and $C000 less $C001 read there is one off
 * (a torn sample, said as such), never $C004. The
 * core options are the ones the launcher sends (link_opt_lines): the
 * server's "Network Server", the client's "Network Client", the digits of
 * 127.0.0.1, and gambatte_gb_link_pause and gambatte_gb_link_numbers
 * enabled (both say "pause numbers"). Each
 * side answers the core's hold (RETRO_ENVIRONMENT_PRIVATE | 0x5A4C) as
 * Diatom does: the game held until the link's socket has something. And
 * its hold for a link lost (RETRO_ENVIRONMENT_PRIVATE | 0x5A4D) as the
 * launcher's question does (src/link_screen.c's link_lost_ask): Link Again
 * (the same options, the link made again), Keep Playing (the link's mode
 * off, src/link.c's link_stop) or Quit (the game ends), as the timeline
 * says.
 *
 *   A   both run: the client's count goes up (bytes cross the link) and the
 *       server's last byte is one the client sent
 *   H1  the client pauses (its menu: retro_zyperos_link_pause, no frames)
 *       in the middle of a transfer, the server's request waiting on its
 *       socket unanswered: its HOLD reaches the server waiting for that
 *       answer, which is held within half a second, and goes on within half
 *       a second of the client's GO; no new connection, and no byte of
 *       either game moved (HOLD and GO never read as a game's)
 *   H2  the server pauses: the client, whose game waits on the link, is
 *       held and goes on the same way
 *   H3  the server's gambatte_gb_link_pause off (an older ZyperOS on the
 *       other end): its pause sends nothing, and the client is never held.
 *       That option set keeps the link as it is: one connection each from
 *       A to B (a link started again for it read as a partner gone)
 *   B   the client is stopped (SIGSTOP), as a handheld gone out of range:
 *       the server's game waits for it in its read, past the ten seconds
 *       the patch used to give up after, until its socket is cut as its
 *       launcher cuts it (src/linknet.c's SOCK_DESTROY; here shutdown(),
 *       the same for the read). The server's game is held for the link
 *       lost within half a second of the cut, no frame between (never a
 *       0xFF from the partner gone), and answers Link Again
 *   C   the client goes on (SIGCONT): it finds the link closed, is held and
 *       answers Link Again too, and the link is made again: both games go
 *       on where they were, the difference of each one's in and count A's
 *       (no transfer lost, made twice or read as 0xFF)
 *   E   the server's launcher cuts its link between two frames (its game
 *       off the link then): it is held before its next frame and the
 *       client, waiting in its game's transfer, within the frame it is in
 *       (no frame of either between the cut and the hold). Both answer
 *       Keep Playing: a Game Boy with no cable, the server's game reading
 *       0xFF at every transfer and the client's waiting for a clock that
 *       never comes, no frame past half a second and no hold again
 *   F   both turn the link on again (link_opt_lines' mode): the client's
 *       game goes on, the bytes whole both ways, within two of the core's
 *       LINK_RETRY_MS (a client on before the server listens is refused
 *       and tries again a second later; the server's accept, on the same
 *       throttle, can look a moment before that connect and see it only a
 *       second after)
 *   D   the client unloads its game: the server's, in its read, is held at
 *       once (no frame between) and answers Link Again; with no other game
 *       to link with it is held again a second later (the reconnect's
 *       wait), still with no 0xFF, and answers Quit
 *
 * With --reply-lost, a run of its own, the client's port a stand-in cable
 * to the server's (what one writes the other reads, unit by unit, as
 * Gambatte's link through a USB-C cable):
 *
 *   A   both run, as above
 *   R   the cable drops the next reply the client sends and is pulled (both
 *       ends cut): the slave read the master's request and its game took
 *       the transfer, and its answer never came, as when the cable comes
 *       out at that moment. Both are held for the link lost and answer
 *       Link Again; the cable back in, the server makes that transfer
 *       again, and the client sends its answer again with its game taking
 *       nothing (the transfer numbered, gambatte_gb_link_numbers). Both
 *       games go on where they were: each one's in less its count A's. A
 *       transfer taken twice moves both by one, the two games' bytes one
 *       off each other's from there
 *
 * Exit 0 when every phase holds. make check-gblink runs it once
 * tools/gblink-core.sh has built the core for the computer (the release
 * does not), and skips without it. */
#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "libretro.h"

static const char *g_role;          /* "server" or "client" */
static bool g_server;
static bool g_r;                    /* --reply-lost: R's run */
static const char *g_opts[20][2];
static int g_nopts;
static bool g_update;               /* an option changed: said once */
static int g_port;                  /* the game's */
static long long g_t0;

/* The core's holds (mk/patches/gambatte-link.patch, Diatom's link_hold):
 * the other game paused, and the other game gone (fd -1) */
#define ENV_LINK_HOLD (RETRO_ENVIRONMENT_PRIVATE | 0x5A4C)
#define ENV_LINK_LOST (RETRO_ENVIRONMENT_PRIVATE | 0x5A4D)
struct link_hold {
	int fd;
	int result;
};

/* The timeline, in ms from the start */
#define T_H1_PAUSE   4500   /* the client pauses, mid-transfer */
#define T_H1_GO      6500
#define T_H2_PAUSE   9500   /* the server pauses */
#define T_H2_GO     11000
#define T_H3_OFF    13500   /* the server's gambatte_gb_link_pause off */
#define T_H3_PAUSE  15500
#define T_H3_GO     17000
#define T_B_STOP    20000   /* the client stopped */
#define T_B_CUT     31500   /* the server's socket cut, as its launcher cuts it */
#define T_B_CONT    32000
#define T_E_CUT     38000   /* the server's link cut between frames */
#define T_F_ON      43000   /* both links on again */
/* The core's own retry (mk/patches/gambatte-link.patch): a connection
 * refused or lost is tried again every LINK_RETRY_MS, the server's accept
 * on the same throttle. F's samples start once two of them and a second of
 * transfers are past: the link can take both (F above) */
#define LINK_RETRY_MS 1000
#define T_F_UP      (T_F_ON + 2 * LINK_RETRY_MS + 1000)
#define T_D_UNLOAD  49000   /* the client's game unloaded */
#define T_END_C     51000
#define T_END_S     53000

/* R's run (--reply-lost) */
#define T_R_DROP     5000   /* the cable drops the next reply, and is pulled */
#define T_R_UP      (T_R_DROP + 2 * LINK_RETRY_MS + 1000)  /* as F's */
#define T_R_LAST    12000   /* a hold from here on is the run's end: Quit */
#define T_R_END_C   12500
#define T_R_END_S   13500

/* A side's holds for a link lost, at most */
#define LOSTS 8

/* What each process saw, in memory both share; [0] the server's, [1] the
 * client's */
typedef struct {
	long long pause_at[2], go_at[2];   /* its own pause (H1 the client's, H2 the server's) */
	long long hold_in[2], hold_out[2]; /* its first hold */
	int holds[2];                      /* its holds, all */
	int holds_h3;                      /* the client's, while the server is paused in H3 */
	int waiting;                       /* bytes on the client's socket as it paused (H1) */
	int conns[2], conns_h2[2];         /* connections made, all and by H3's start */
	int conns_b[2];                    /* by B's stop: one each, H3's option set kept it */
	long long cut_at;                  /* the server's socket cut (B) */
	long long unload_at;               /* the client's game unloaded (D) */
	/* The same, in microseconds and taken just before each, for the gap:
	 * the cut (B), the client on again (B), the cut between frames (E),
	 * the unload (D) */
	long long cut_us, cont_us, e_cut_us, unload_us;
	/* Each side's holds for a link lost: when, the frames it ran after the
	 * last cut or unload before it, its count then, and its answer
	 * ('A' Link Again, 'K' Keep Playing, 'Q' Quit) */
	int losts[2];
	long long lost_at[2][LOSTS];
	int lost_gap[2][LOSTS];
	int lost_diff[2][LOSTS];           /* its in less its count then: its last transfer's */
	char lost_ans[2][LOSTS];
	int before_frame[2];               /* the core saw the other gone before a frame */
	/* R: the replies the cable dropped (the first's value, when), and
	 * each core's answers sent again for a transfer made again */
	int dropped, drop_value;
	long long drop_at, drop_us;
	int resent[2];
} shared;
static shared *g_sh;

static int me(void) { return g_server ? 0 : 1; }

/* When this side's last frames ended, in microseconds from the start: the
 * frames it ran between a cut (or an unload) and its hold for it, the frame
 * gap, are the ones that ended after the cut */
#define ENDS 16
static long long g_ends[ENDS];
static unsigned g_nends;
static bool g_quit;                 /* answered Quit: the game ends */
static unsigned char *g_wram;

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static long long now_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

/* The frames this side ran after `mark` (microseconds), ENDS at most */
static int frames_since(long long mark)
{
	unsigned i, n = 0;

	for (i = 0; i < ENDS && i < g_nends; i++)
		if (g_ends[i] > mark) n++;
	return (int)n;
}

/* The core's lines about the link, and its connections counted. Gambatte
 * says each as "[Gambatte] %s", so they are read made. */
static void core_log(enum retro_log_level level, const char *fmt, ...)
{
	char line[600];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	if (strstr(line, "connected to")) g_sh->conns[me()]++;
	if (strstr(line, "seen before a frame")) g_sh->before_frame[me()]++;
	if (strstr(line, "its reply sent again")) g_sh->resent[me()]++;
	if (level < RETRO_LOG_INFO) return;
	if (!strstr(line, "GameLink") && !strstr(line, "socket") && !strstr(line, "server")) return;
	fprintf(stderr, "  [%s core %5lld] %s", g_role, now_ms() - g_t0, line);
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;
		int i;

		for (i = 0; i < g_nopts; i++)
			if (!strcmp(v->key, g_opts[i][0])) { v->value = g_opts[i][1]; return true; }
		v->value = NULL;
		return false;
	}
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*(bool *)data = true;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = g_update;
		g_update = false;
		return true;
	case ENV_LINK_HOLD: {
		/* As Diatom's: held until the link has something (GO, or its
		 * end), then on */
		struct link_hold *lh = data;
		struct pollfd p;
		long long in = now_ms() - g_t0, out;

		p.fd = lh->fd;
		p.events = POLLIN;
		p.revents = 0;
		g_sh->holds[me()]++;
		if (!g_server && in >= T_H3_PAUSE && in < T_H3_GO + 500) g_sh->holds_h3++;
		printf("%s %5lld held: the other game paused\n", g_role, in);
		poll(&p, 1, 20000);
		out = now_ms() - g_t0;
		if (!g_sh->hold_in[me()]) {
			g_sh->hold_in[me()] = in;
			g_sh->hold_out[me()] = out;
		}
		printf("%s %5lld goes on\n", g_role, out);
		lh->result = 1;
		return true;
	}
	case ENV_LINK_LOST: {
		/* As the launcher's question (link_lost_ask): Link Again up to
		 * E (the same options: the link kept, made again), Keep Playing
		 * in E (the mode off, as link_stop sends it), and in D Link
		 * Again once, then Quit */
		struct link_hold *lh = data;
		long long in = now_ms() - g_t0;
		int k = g_sh->losts[me()], gap;
		char ans;

		/* The cut or unload it is for: D's unload, E's cut, B's cut (the
		 * server) or the client's SIGCONT (it was stopped); R's cable
		 * pulled. R answers Link Again, and Quit at its end. */
		gap = frames_since(g_r ? g_sh->drop_us : in >= T_D_UNLOAD ? g_sh->unload_us :
		                   in >= T_E_CUT ? g_sh->e_cut_us : g_server ? g_sh->cut_us : g_sh->cont_us);
		if (g_r) ans = in < T_R_LAST ? 'A' : 'Q';
		else if (in < T_E_CUT) ans = 'A';
		else if (in < T_D_UNLOAD) ans = 'K';
		else ans = k > 0 && g_sh->lost_ans[me()][k - 1] == 'A' && g_sh->lost_at[me()][k - 1] >= T_D_UNLOAD ? 'Q' : 'A';
		if (k < LOSTS) {
			g_sh->lost_at[me()][k] = in;
			g_sh->lost_gap[me()][k] = gap;
			g_sh->lost_diff[me()][k] = g_wram ? g_wram[4] : -1;
			g_sh->lost_ans[me()][k] = ans;
		}
		g_sh->losts[me()]++;
		printf("%s %5lld held: the link lost (%d frames after the cut), %s\n", g_role, in,
		       gap, ans == 'A' ? "Link Again" : ans == 'K' ? "Keep Playing" : "Quit");
		if (ans == 'K') {
			int i;

			for (i = 0; i < g_nopts; i++)
				if (!strcmp(g_opts[i][0], "gambatte_gb_link_mode")) g_opts[i][1] = "Not Connected";
			g_update = true;
		}
		g_quit = ans == 'Q';
		lh->result = ans != 'Q';
		return true;
	}
	default:
		return false;
	}
}

/* The core's link socket: the connected one on the game's port */
static int link_fd(void)
{
	int fd;

	for (fd = 3; fd < 256; fd++) {
		struct sockaddr_in a, b;
		socklen_t al = sizeof a, bl = sizeof b;

		if (getsockname(fd, (struct sockaddr *)&a, &al) < 0 || a.sin_family != AF_INET) continue;
		if (getpeername(fd, (struct sockaddr *)&b, &bl) < 0) continue;
		if (ntohs(a.sin_port) == g_port || ntohs(b.sin_port) == g_port) return fd;
	}
	return -1;
}

/* B: the server's launcher cuts its core's socket as the link is lost
 * (src/link.c's lost(), src/linknet.c): from a thread of its own, the game's
 * blocked in its read */
static void *cut_later(void *arg)
{
	long long t;
	int fd;

	(void)arg;
	while ((t = now_ms() - g_t0) < T_B_CUT) usleep(20000);
	fd = link_fd();
	/* Its times taken before the cut: the hold it makes can come before
	 * this thread runs again */
	g_sh->cut_us = now_us();
	t = now_ms() - g_t0;
	if (fd >= 0 && shutdown(fd, SHUT_RDWR) == 0) g_sh->cut_at = t;
	printf("------ %5lld the server's link cut (%s)\n", now_ms() - g_t0,
	       fd >= 0 ? "its socket" : "no socket found");
	return NULL;
}

/* R: the stand-in cable, listening on `lfd` for the client and connecting
 * it to the server's game port: the server's units (requests) to the client
 * as they come, the client's (replies) to the server one whole unit at a
 * time, so that from T_R_DROP the next reply is dropped, and the cable
 * pulled (both ends cut) with it. Each connection the client makes after
 * (Link Again) it carries whole. */
static void cable(int lfd, long long t0)
{
	struct sockaddr_in a;
	int one = 1;

	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)g_port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	while (now_ms() - t0 < T_R_END_S) {
		struct pollfd l = { lfd, POLLIN, 0 };
		unsigned char unit[2];
		int c, s = -1, nunit = 0;
		bool over = false;            /* this connection's end, or the pull */

		if (poll(&l, 1, 100) <= 0 || (c = accept(lfd, NULL, NULL)) < 0) continue;
		while (now_ms() - t0 < T_R_END_S) {
			if ((s = socket(AF_INET, SOCK_STREAM, 0)) < 0) break;
			if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) break;
			close(s);
			s = -1;
			usleep(20000);
		}
		if (s < 0) { close(c); continue; }
		/* Two bytes each way a transfer, at once: no Nagle on either */
		setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
		setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
		while (!over && now_ms() - t0 < T_R_END_S) {
			struct pollfd q[2] = { { c, POLLIN, 0 }, { s, POLLIN, 0 } };
			unsigned char b[64];
			ssize_t n, i;

			if (poll(q, 2, 100) < 0) break;
			if (q[1].revents) {
				if ((n = read(s, b, sizeof b)) <= 0 || write(c, b, (size_t)n) != n) break;
			}
			if (!q[0].revents) continue;
			if ((n = read(c, b, sizeof b)) <= 0) break;
			for (i = 0; i < n && !over; i++) {
				unit[nunit++] = b[i];
				if (nunit < 2) continue;
				nunit = 0;
				if (unit[1] == 128 && !g_sh->dropped && now_ms() - t0 >= T_R_DROP) {
					/* Its times before the cut: the holds come at once */
					g_sh->drop_us = now_us();
					g_sh->drop_at = now_ms() - t0;
					g_sh->drop_value = unit[0];
					g_sh->dropped++;
					shutdown(c, SHUT_RDWR);
					shutdown(s, SHUT_RDWR);
					over = true;
					printf("------ %5lld the cable dropped the client's reply (0x%02X) and was pulled\n",
					       g_sh->drop_at, unit[0]);
				} else if (write(s, unit, 2) != 2) {
					over = true;
				}
			}
		}
		close(c);
		close(s);
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; }
static void sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_in(void) { }
static int16_t state(unsigned p, unsigned d, unsigned i, unsigned id) { (void)p; (void)d; (void)i; (void)id; return 0; }

/* The game: a byte out and one in on every transfer, its count at $C001,
 * what came in at $C000 and its transfers in all at $C002. `master` clocks
 * (SC 0x81) from 0; the other waits (SC 0x80), counting from 0x80. */
static void make_rom(unsigned char *rom, size_t n, bool master)
{
	static const unsigned char code[] = {
		0xF3,                   /* 150 di */
		0x31, 0xFE, 0xFF,       /* 151 ld sp,$FFFE */
		0x06, 0x00,             /* 154 ld b,start */
		0x04,                   /* 156 loop: inc b */
		0x78,                   /* 157 ld a,b */
		0xE0, 0x01,             /* 158 ldh (SB),a */
		0x3E, 0x81,             /* 15A ld a,SC */
		0xE0, 0x02,             /* 15C ldh (SC),a */
		0xF0, 0x02,             /* 15E wait: ldh a,(SC) */
		0xCB, 0x7F,             /* 160 bit 7,a */
		0x20, 0xFA,             /* 162 jr nz,wait */
		0xF0, 0x01,             /* 164 ldh a,(SB) */
		0xEA, 0x00, 0xC0,       /* 166 ld ($C000),a */
		0x90,                   /* 169 sub b */
		0xEA, 0x04, 0xC0,       /* 16A ld ($C004),a */
		0x78,                   /* 16D ld a,b */
		0xEA, 0x01, 0xC0,       /* 16E ld ($C001),a */
		0x21, 0x02, 0xC0,       /* 171 ld hl,$C002 */
		0x34,                   /* 174 inc (hl) */
		0x20, 0x02,             /* 175 jr nz,+2 */
		0x23,                   /* 177 inc hl */
		0x34,                   /* 178 inc (hl) */
		0x18, 0xDB,             /* 179 jr loop */
	};
	unsigned char x = 0;
	int i;

	memset(rom, 0, n);
	rom[0x100] = 0x00; rom[0x101] = 0xC3; rom[0x102] = 0x50; rom[0x103] = 0x01;
	memcpy(rom + 0x134, "LINKTEST", 8);
	memcpy(rom + 0x150, code, sizeof code);
	rom[0x150 + 5] = master ? 0x00 : 0x80;
	rom[0x150 + 11] = master ? 0x81 : 0x80;
	for (i = 0x134; i <= 0x14C; i++) x = (unsigned char)(x - rom[i] - 1);
	rom[0x14D] = x;
}

/* One side: load, then frames until `end_ms` after the start, a line a
 * second (time, frames, longest frame, count, last byte in), pausing and
 * going on as the timeline says, unloading the game at `unload_ms` if not 0
 * (or once it answered Quit) and running on after */
static int side(const char *core, bool server, long long t0, long long unload_ms, long long end_ms)
{
	static unsigned char rom[0x8000];
	void *h = dlopen(core, RTLD_NOW | RTLD_LOCAL);
	void (*set_env)(retro_environment_t), (*set_video)(retro_video_refresh_t);
	void (*set_sample)(retro_audio_sample_t), (*set_batch)(retro_audio_sample_batch_t);
	void (*set_poll)(retro_input_poll_t), (*set_state)(retro_input_state_t);
	void (*init)(void), (*run)(void), (*unload)(void), (*link_pause)(bool);
	bool (*load)(const struct retro_game_info *);
	void *(*mem)(unsigned);
	struct retro_game_info gi;
	long long next = t0 + 1000, longest = 0, b_long = 0, e_longest = 0;
	unsigned long frames = 0, frames_after_b = 0;
	bool unloaded = false, paused = false, h1 = false, h2 = false, h3_off = false, h3 = false;
	bool e_cut = false, f_on = false;
	pthread_t cutter;
	/* A stretch of the link holds when what came in, less this side's
	 * count, stays the same from one sample to the next while the game
	 * transfers: both games count one a transfer, so a byte lost, garbled,
	 * made up or read as 0xFF moves it */
	int same_a = 0, same_h1 = 0, same_h2 = 0, same_h3 = 0, same_c = 0, same_f = 0, last_diff = -1;
	int d_a = -1, d_h1 = -1, d_h2 = -1, d_c = -1;
	long last_total = -1;
	/* E: samples, the server's 0xFF ones with its transfers going on, the
	 * client's with none; F: the client's transfers going on */
	int samples_e = 0, alone_e = 0, samples_f = 0, moved_f = 0;
	/* R: steady samples after the cable is back in, and their difference */
	int same_r = 0, d_r = -1;
	/* The long timeline's own steps: not in R's run */
	bool tl = !g_r;

	if (!h) { fprintf(stderr, "%s\n", dlerror()); return 2; }
	*(void **)&set_env = dlsym(h, "retro_set_environment");
	*(void **)&set_video = dlsym(h, "retro_set_video_refresh");
	*(void **)&set_sample = dlsym(h, "retro_set_audio_sample");
	*(void **)&set_batch = dlsym(h, "retro_set_audio_sample_batch");
	*(void **)&set_poll = dlsym(h, "retro_set_input_poll");
	*(void **)&set_state = dlsym(h, "retro_set_input_state");
	*(void **)&init = dlsym(h, "retro_init");
	*(void **)&run = dlsym(h, "retro_run");
	*(void **)&unload = dlsym(h, "retro_unload_game");
	*(void **)&load = dlsym(h, "retro_load_game");
	*(void **)&mem = dlsym(h, "retro_get_memory_data");
	*(void **)&link_pause = dlsym(h, "retro_zyperos_link_pause");
	if (!link_pause) {
		printf("%s: FAIL the core has no retro_zyperos_link_pause (a menu on one pauses nothing)\n", g_role);
		return 1;
	}
	set_env(env);
	init();
	set_video(video); set_sample(sample); set_batch(batch); set_poll(poll_in); set_state(state);
	make_rom(rom, sizeof rom, server);
	memset(&gi, 0, sizeof gi);
	gi.path = "linktest.gb";
	gi.data = rom;
	gi.size = sizeof rom;
	if (!load(&gi)) { fprintf(stderr, "%s: load failed\n", g_role); return 2; }
	g_wram = mem(RETRO_MEMORY_SYSTEM_RAM);
	if (server && tl) pthread_create(&cutter, NULL, cut_later, NULL);
	for (;;) {
		long long a = now_ms(), took, t = a - t0;
		const unsigned char *wram;

		if (t >= end_ms) break;
		if (!unloaded && ((unload_ms && t >= unload_ms) || g_quit)) {
			if (!g_quit) {
				g_sh->unload_us = now_us();
				g_sh->unload_at = now_ms() - t0;
			}
			unload();
			unloaded = true;
			g_wram = NULL;
			printf("%s %5lld unloaded%s\n", g_role, t, g_quit ? " (it answered Quit)" : "");
			fflush(stdout);
		}
		/* H1: the client's menu, opened while the server's request waits
		 * on its socket unanswered (the server blocked for the answer).
		 * Each pause's and GO's time is taken before it: HOLD and GO go
		 * out inside link_pause, and the other side's hold, stamped as
		 * it reads them, came before a stamp taken after (H1 failed on a
		 * busy computer, the server held at 4506 by a pause stamped 4507) */
		if (tl && !server && !h1 && t >= T_H1_PAUSE) {
			int fd = link_fd(), avail = 0;
			long long w0 = now_ms();

			while (fd >= 0 && now_ms() - w0 < 1000 &&
			       (ioctl(fd, FIONREAD, &avail) < 0 || avail < 2))
				usleep(200);
			g_sh->waiting = avail;
			g_sh->pause_at[1] = now_ms() - t0;
			link_pause(true);
			paused = h1 = true;
			printf("%s %5lld paused (its menu), %d bytes of a transfer waiting\n", g_role,
			       g_sh->pause_at[1], avail);
		}
		if (!server && paused && t >= T_H1_GO) {
			g_sh->go_at[1] = now_ms() - t0;
			link_pause(false);
			paused = false;
			printf("%s %5lld goes on\n", g_role, g_sh->go_at[1]);
		}
		/* H2 and H3: the server's menu; before H3, its option off */
		if (tl && server && !h2 && t >= T_H2_PAUSE) {
			g_sh->pause_at[0] = now_ms() - t0;
			link_pause(true);
			paused = h2 = true;
			printf("%s %5lld paused (its menu)\n", g_role, g_sh->pause_at[0]);
		}
		if (tl && server && !h3_off && t >= T_H3_OFF) {
			int i;

			for (i = 0; i < g_nopts; i++)
				if (!strcmp(g_opts[i][0], "gambatte_gb_link_pause")) g_opts[i][1] = "disabled";
			g_update = h3_off = true;
			printf("%s %5lld gambatte_gb_link_pause disabled (an older ZyperOS on the other end)\n",
			       g_role, t);
		}
		if (tl && server && !h3 && t >= T_H3_PAUSE) {
			link_pause(true);
			paused = h3 = true;
			printf("%s %5lld paused (its menu), HOLD not said\n", g_role, t);
		}
		if (server && paused && ((h2 && !h3_off && t >= T_H2_GO) || (h3 && t >= T_H3_GO))) {
			long long go = now_ms() - t0;

			link_pause(false);
			paused = false;
			if (!g_sh->go_at[0]) g_sh->go_at[0] = go;
			printf("%s %5lld goes on\n", g_role, go);
		}
		if (t >= T_H3_OFF && !g_sh->conns_h2[me()]) g_sh->conns_h2[me()] = g_sh->conns[me()];
		if (t >= T_B_STOP - 500 && !g_sh->conns_b[me()]) g_sh->conns_b[me()] = g_sh->conns[me()];
		/* E: the server's launcher cuts its link between two frames, its
		 * game off the link */
		if (tl && server && !e_cut && t >= T_E_CUT) {
			int fd = link_fd();

			g_sh->e_cut_us = now_us();
			if (fd >= 0) shutdown(fd, SHUT_RDWR);
			e_cut = true;
			printf("------ %5lld the server's link cut between frames (%s)\n", now_ms() - t0,
			       fd >= 0 ? "its socket" : "no socket found");
		}
		/* F: the link on again on both, its mode as link_opt_lines sends it */
		if (tl && !f_on && t >= T_F_ON) {
			int i;

			for (i = 0; i < g_nopts; i++)
				if (!strcmp(g_opts[i][0], "gambatte_gb_link_mode"))
					g_opts[i][1] = server ? "Network Server" : "Network Client";
			g_update = f_on = true;
			printf("%s %5lld the link on again\n", g_role, t);
		}
		if (!unloaded && !paused) {
			run();
			frames++;
			g_ends[g_nends++ % ENDS] = now_us();
		}
		took = now_ms() - a;
		if (took > longest) longest = took;
		/* B: the server's frame that waited for the stopped client */
		if (server && took > 5000 && t >= T_B_STOP - 1000 && t < T_B_CONT)
			b_long = took;
		usleep(4000);
		if (now_ms() >= next) {
			wram = unloaded ? NULL : mem(RETRO_MEMORY_SYSTEM_RAM);
			{
				long long st = now_ms() - t0;
				int diff = wram ? wram[4] : -1;
				long total = wram ? wram[2] | wram[3] << 8 : -1;
				bool moved = wram && last_total >= 0 && total != last_total;

				printf("%s %5lld frames=%lu longest=%lld count=%u in=0x%02X transfers=%ld\n", g_role, st,
				       frames, longest, wram ? wram[1] : 0, wram ? wram[0] : 0, total);
				/* The frame ended between the ROM's stores of what came in
				 * and of its count: that pair is torn, $C004 is not */
				if (wram && total > 0 && ((wram[0] - wram[1]) & 0xFF) != diff)
					printf("%s %5lld torn: in and count read between the game's two stores "
					       "(their difference %d, the game's own %d)\n", g_role, st,
					       (wram[0] - wram[1]) & 0xFF, diff);
				if (wram && moved && diff == last_diff) {
					if (st >= 1500 && st < T_H1_PAUSE) { same_a++; d_a = diff; }
					if (st >= T_H1_GO + 1000 && st < T_H2_PAUSE) { same_h1++; d_h1 = diff; }
					if (st >= T_H2_GO + 1000 && st < T_H3_OFF) { same_h2++; d_h2 = diff; }
					if (st >= T_H3_GO + 1000 && st < T_B_STOP) same_h3++;
					if (st >= T_B_CONT + 2000 && st < T_E_CUT) { same_c++; d_c = diff; }
					if (st >= T_F_UP && st < T_D_UNLOAD) same_f++;
					if (g_r && st >= T_R_UP && st < T_R_LAST) { same_r++; d_r = diff; }
				}
				/* E, Keep Playing: a Game Boy with no cable */
				if (st >= T_E_CUT + 2000 && st < T_F_ON && wram) {
					samples_e++;
					if (server ? wram[0] == 0xFF && moved : total == last_total)
						alone_e++;
					if (longest > e_longest) e_longest = longest;
				}
				if (st >= T_F_UP && st < T_D_UNLOAD && wram && !server) {
					samples_f++;
					if (moved) moved_f++;
				}
				last_diff = wram ? diff : -1;
				last_total = total;
				if (st >= T_B_CONT) frames_after_b = frames;
			}
			fflush(stdout);
			next += 1000;
			longest = 0;
		}
	}
	if (server && tl) pthread_join(cutter, NULL);
	if (g_r) {
		/* R: the games went on where they were, A's difference on each */
		bool ok_a = same_a >= 1, ok_r = same_r >= 3 && d_r == d_a;

		printf("%s: A %s (%d steady, difference %d)  R %s (%d steady, difference %d)\n", g_role,
		       ok_a ? "ok" : "FAIL", same_a, d_a, ok_r ? "ok" : "FAIL", same_r, d_r);
		return ok_a && ok_r ? 0 : 1;
	}
	{
		/* Each phase's steady stretch, and the same difference as A's
		 * after each hold and after the link made again: no byte of the
		 * game's moved by HOLD or GO, none lost, made twice or read as
		 * 0xFF across B */
		bool ok_a = same_a >= 1;
		bool ok_h = same_h1 >= 1 && same_h2 >= 1 && d_h1 == d_a && d_h2 == d_a && same_h3 >= 1;
		bool ok_b = !server || (b_long >= 10500 && g_sh->cut_at > 0 && frames_after_b > 0);
		bool ok_c = same_c >= 3 && d_c == d_a;
		bool ok_e = samples_e >= 3 && alone_e == samples_e && e_longest <= 500;
		bool ok_f = same_f >= 2 && (server || (samples_f >= 2 && moved_f == samples_f));
		char b[96];

		if (server)
			snprintf(b, sizeof b, "B %s (a frame of %lld ms)", ok_b ? "ok" : "FAIL", b_long);
		else
			snprintf(b, sizeof b, "B stopped");
		printf("%s: A %s (%d steady)  holds %s (steady %d/%d/%d, difference %d %d %d)  %s  "
		       "C %s (%d steady, difference %d)  E %s (%d of %d samples alone, longest %lld ms)  "
		       "F %s (%d steady)\n",
		       g_role, ok_a ? "ok" : "FAIL", same_a, ok_h ? "ok" : "FAIL", same_h1, same_h2, same_h3,
		       d_a, d_h1, d_h2, b, ok_c ? "ok" : "FAIL", same_c, d_c, ok_e ? "ok" : "FAIL",
		       alone_e, samples_e, e_longest, ok_f ? "ok" : "FAIL", same_f);
		return ok_a && ok_h && ok_b && ok_c && ok_e && ok_f ? 0 : 1;
	}
}

/* The holds, from what both sides saw: each side held once, by the other's
 * pause, within half a second of its HOLD and of its GO; the H1 HOLD came
 * in the middle of a transfer; no new connection through H1 and H2; and no
 * hold with the server's option off */
static bool holds_ok(void)
{
	const shared *x = g_sh;
	bool mid = x->waiting >= 2;
	bool s_held = x->holds[0] == 1 && x->hold_in[0] >= x->pause_at[1] && x->hold_in[0] <= x->pause_at[1] + 500 &&
	              x->hold_out[0] >= x->go_at[1] && x->hold_out[0] <= x->go_at[1] + 500;
	bool c_held = x->holds[1] == 1 && x->hold_in[1] >= x->pause_at[0] && x->hold_in[1] <= x->pause_at[0] + 500 &&
	              x->hold_out[1] >= x->go_at[0] && x->hold_out[1] <= x->go_at[0] + 500;
	bool same_conn = x->conns_h2[0] == 1 && x->conns_h2[1] == 1;
	bool off = x->holds_h3 == 0;

	printf("H1 %s: the client paused at %lld with %d bytes of a transfer waiting; the server held %lld to %lld "
	       "(the client's GO at %lld)\n", mid && s_held ? "ok" : "FAIL", x->pause_at[1], x->waiting,
	       x->hold_in[0], x->hold_out[0], x->go_at[1]);
	printf("H2 %s: the server paused at %lld; the client held %lld to %lld (the server's GO at %lld)\n",
	       c_held ? "ok" : "FAIL", x->pause_at[0], x->hold_in[1], x->hold_out[1], x->go_at[0]);
	printf("connections %s: %d and %d by H3 (one each: no new one for a hold)\n",
	       same_conn ? "ok" : "FAIL", x->conns_h2[0], x->conns_h2[1]);
	printf("H3 %s: the client held %d times while the server, its option off, was paused (holds: server %d, client %d)\n",
	       off ? "ok" : "FAIL", x->holds_h3, x->holds[0], x->holds[1]);
	return mid && s_held && c_held && same_conn && off;
}

/* The holds for a link lost, from what both sides saw */
static bool losts_ok(void)
{
	const shared *x = g_sh;
	int i, early = 0, b[2] = { 0, 0 }, e[2] = { -1, -1 }, ne[2] = { 0, 0 }, d = -1, nd = 0, nd_c = 0;
	bool ok_b, ok_c, ok_e, ok_d, one_conn;

	for (i = 0; i < 2; i++) {
		int k, n = x->losts[i] < LOSTS ? x->losts[i] : LOSTS;

		for (k = 0; k < n; k++) {
			long long at = x->lost_at[i][k];

			if (at < T_B_CUT) early++;
			else if (at < T_E_CUT) b[i]++;
			else if (at < T_D_UNLOAD) { if (e[i] < 0) e[i] = k; ne[i]++; }
			else if (i == 0) { if (d < 0) d = k; nd++; }
			else nd_c++;
		}
	}
	/* B: the server held within half a second of the cut, with no frame
	 * between, Link Again (once more if the client was not back on the
	 * link within the reconnect's second, its count where it was) */
	ok_b = b[0] >= 1 && b[0] <= 2 && x->cut_at > 0 && x->lost_at[0][0] >= x->cut_at &&
	       x->lost_at[0][0] <= x->cut_at + 500 && x->lost_gap[0][0] == 0 && x->lost_ans[0][0] == 'A' &&
	       (b[0] == 1 || (x->lost_ans[0][1] == 'A' && x->lost_diff[0][1] == x->lost_diff[0][0]));
	/* C: the client, on again, held for the closed link before a frame
	 * of its own ran, Link Again */
	ok_c = b[1] == 1 && x->lost_gap[1][0] == 0 && x->lost_ans[1][0] == 'A';
	/* E: one hold each, Keep Playing, no frame between the cut and it:
	 * the server's seen before its frame, the client's within half a
	 * second */
	ok_e = ne[0] == 1 && ne[1] == 1 && x->lost_gap[0][e[0]] == 0 && x->lost_gap[1][e[1]] == 0 &&
	       x->lost_ans[0][e[0]] == 'K' && x->lost_ans[1][e[1]] == 'K' && x->before_frame[0] >= 1 &&
	       x->lost_at[1][e[1]] <= x->lost_at[0][e[0]] + 500;
	/* D: the server held at once, no frame between, Link Again; held
	 * again a second later, its last transfer still a real one (its in
	 * less its count as at the first: no 0xFF read between), Quit; the
	 * client, unloaded, never held */
	ok_d = nd == 2 && x->lost_gap[0][d] == 0 && x->lost_ans[0][d] == 'A' &&
	       x->lost_ans[0][d + 1] == 'Q' && x->lost_diff[0][d + 1] == x->lost_diff[0][d] &&
	       x->unload_at > 0 && x->lost_at[0][d] >= x->unload_at && x->lost_at[0][d] <= x->unload_at + 500 &&
	       x->lost_at[0][d + 1] - x->lost_at[0][d] >= 800 && x->lost_at[0][d + 1] - x->lost_at[0][d] <= 2000 &&
	       nd_c == 0;
	one_conn = x->conns_b[0] == 1 && x->conns_b[1] == 1;

	printf("connections %s: %d and %d by B (one each: H3's option set kept the link)\n",
	       one_conn ? "ok" : "FAIL", x->conns_b[0], x->conns_b[1]);
	printf("no early hold %s: %d holds for a link lost before B's cut\n", early ? "FAIL" : "ok", early);
	printf("B %s: the cut at %lld; the server held %d times, first at %lld, %d frames after the cut, "
	       "Link Again\n", ok_b ? "ok" : "FAIL", x->cut_at, b[0], b[0] ? x->lost_at[0][0] : -1,
	       b[0] ? x->lost_gap[0][0] : -1);
	printf("C %s: the client held %d times after its SIGCONT, first at %lld, %d frames after it, Link Again\n",
	       ok_c ? "ok" : "FAIL", b[1], b[1] ? x->lost_at[1][0] : -1, b[1] ? x->lost_gap[1][0] : -1);
	printf("E %s: the server held %d times, at %lld, %d frames after the cut (seen before a frame %d); "
	       "the client %d times, at %lld, %d frames after it; Keep Playing\n", ok_e ? "ok" : "FAIL",
	       ne[0], e[0] >= 0 ? x->lost_at[0][e[0]] : -1, e[0] >= 0 ? x->lost_gap[0][e[0]] : -1,
	       x->before_frame[0], ne[1], e[1] >= 0 ? x->lost_at[1][e[1]] : -1,
	       e[1] >= 0 ? x->lost_gap[1][e[1]] : -1);
	printf("D %s: the server held %d times, at %lld (%d frames after the unload) and %lld, differences %d %d; "
	       "the client %d\n", ok_d ? "ok" : "FAIL", nd, d >= 0 ? x->lost_at[0][d] : -1,
	       d >= 0 ? x->lost_gap[0][d] : -1, nd >= 2 ? x->lost_at[0][d + 1] : -1,
	       d >= 0 ? x->lost_diff[0][d] : -1, nd >= 2 ? x->lost_diff[0][d + 1] : -1, nd_c);
	return one_conn && !early && ok_b && ok_c && ok_e && ok_d;
}

/* R, from what both sides saw: one reply dropped; no hold before it; then
 * each side held within half a second, the server once (twice if the
 * client was not back on the link within its reconnect's second), the
 * client once, all Link Again; and the client's core sent that answer again
 * once, for the transfer the server made again, the server's never */
static bool reply_lost_ok(void)
{
	const shared *x = g_sh;
	int i, k, early = 0, n[2] = { 0, 0 }, again[2] = { 0, 0 };
	long long first[2] = { -1, -1 };
	bool ok;

	for (i = 0; i < 2; i++)
		for (k = 0; k < x->losts[i] && k < LOSTS; k++) {
			long long at = x->lost_at[i][k];

			if (at < x->drop_at) early++;
			else if (at < T_R_LAST) {
				if (first[i] < 0) first[i] = at;
				n[i]++;
				if (x->lost_ans[i][k] == 'A') again[i]++;
			}
		}
	ok = x->dropped == 1 && !early && n[0] >= 1 && n[0] <= 2 && n[1] == 1 && again[0] == n[0] &&
	     again[1] == n[1] && first[0] <= x->drop_at + 500 && first[1] <= x->drop_at + 500 &&
	     x->resent[1] == 1 && x->resent[0] == 0;
	printf("R %s: the cable dropped %d replies, the first (0x%02X) at %lld; holds before it %d; "
	       "the server held %d times, first at %lld, the client %d, first at %lld, Link Again; "
	       "answers sent again: client %d, server %d\n", ok ? "ok" : "FAIL", x->dropped, x->drop_value,
	       x->drop_at, early, n[0], first[0], n[1], first[1], x->resent[1], x->resent[0]);
	return ok;
}

/* A game port free on 127.0.0.1 now, for this run's server: one of the 21
 * Gambatte offers (56400 to 56420, its option's values), tried from a
 * random one on. Gambatte's server listens on the port it is given and
 * says none back, so it is found first. Two runs at once (two worktrees'
 * gates) do not share one: with 56400 for both, one run's client met the
 * other's server. */
static const char *free_port(void)
{
	static char port[8] = "56400";
	int first = (int)(getpid() % 21), i;

	for (i = 0; i < 21; i++) {
		struct sockaddr_in a;
		int p = 56400 + (first + i) % 21, s = socket(AF_INET, SOCK_STREAM, 0), ok;

		if (s < 0) break;
		memset(&a, 0, sizeof a);
		a.sin_family = AF_INET;
		a.sin_port = htons((unsigned short)p);
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		ok = bind(s, (struct sockaddr *)&a, sizeof a) == 0;
		close(s);
		if (ok) {
			snprintf(port, sizeof port, "%d", p);
			break;
		}
	}
	return port;
}

int main(int argc, char **argv)
{
	static const char *digits[12] = { "1", "2", "7", "0", "0", "0", "0", "0", "0", "0", "0", "1" };
	static char keys[12][48];
	static char cport[8];
	const char *core;
	long long t0;
	pid_t client;
	int i, st, lfd = -1;

	g_r = argc > 2 && !strcmp(argv[1], "--reply-lost");
	core = argv[g_r ? 2 : 1];
	if (argc < 2 || (argc > 2 && !g_r)) {
		fprintf(stderr, "usage: %s [--reply-lost] gambatte_libretro.so\n", argv[0]);
		return 2;
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	g_sh = mmap(NULL, sizeof *g_sh, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	if (g_sh == MAP_FAILED) { perror("mmap"); return 2; }
	memset(g_sh, 0, sizeof *g_sh);
	g_opts[g_nopts][0] = "gambatte_gb_link_network_port"; g_opts[g_nopts++][1] = free_port();
	g_port = atoi(g_opts[0][1]);
	for (i = 0; i < 12; i++) {
		snprintf(keys[i], sizeof keys[i], "gambatte_gb_link_network_server_ip_%d", i + 1);
		g_opts[g_nopts][0] = keys[i];
		g_opts[g_nopts++][1] = digits[i];
	}
	/* Both launchers said "pause numbers" (src/link.c): HOLD and GO said,
	 * and the transfers numbered */
	g_opts[g_nopts][0] = "gambatte_gb_link_pause"; g_opts[g_nopts++][1] = "enabled";
	g_opts[g_nopts][0] = "gambatte_gb_link_numbers"; g_opts[g_nopts++][1] = "enabled";
	g_opts[g_nopts][0] = "gambatte_gb_link_mode";
	if (g_r) {
		/* R: the client's port the cable's, on one of its own */
		struct sockaddr_in a;
		socklen_t al = sizeof a;

		memset(&a, 0, sizeof a);
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if ((lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0 || bind(lfd, (struct sockaddr *)&a, sizeof a) < 0 ||
		    listen(lfd, 4) < 0 || getsockname(lfd, (struct sockaddr *)&a, &al) < 0) {
			perror("the cable");
			return 2;
		}
		snprintf(cport, sizeof cport, "%d", ntohs(a.sin_port));
	}
	t0 = g_t0 = now_ms();
	client = fork();
	if (client == 0) {
		g_role = "client";
		g_opts[g_nopts++][1] = "Network Client";
		if (g_r) {
			close(lfd);
			g_opts[0][1] = cport;
			g_port = atoi(cport);
		}
		usleep(300000);               /* the server listens first, as the host does */
		/* A to F, then D: the client's game unloads; or A and R */
		_exit(g_r ? side(core, false, t0, 0, T_R_END_C) : side(core, false, t0, T_D_UNLOAD, T_END_C));
	}
	g_role = "server";
	g_server = true;
	g_opts[g_nopts++][1] = "Network Server";
	if (g_r) {
		if (fork() == 0) {
			cable(lfd, t0);
			_exit(0);
		}
		close(lfd);
		st = side(core, true, t0, 0, T_R_END_S);
		{
			int cst = 0;

			waitpid(client, &cst, 0);
			wait(NULL);
			if (!WIFEXITED(cst) || WEXITSTATUS(cst)) st = 1;
		}
		if (!reply_lost_ok()) st = 1;
		printf("gblink-loopback --reply-lost: %s\n", st ? "FAILED" : "every phase holds");
		return st;
	}
	if (fork() == 0) {
		/* B: the client stopped, then on again after the cut */
		usleep(T_B_STOP * 1000);
		kill(client, SIGSTOP);
		printf("------ %5lld client stopped\n", now_ms() - t0);
		usleep((T_B_CONT - T_B_STOP) * 1000);
		g_sh->cont_us = now_us();
		kill(client, SIGCONT);
		printf("------ %5lld client on again\n", now_ms() - t0);
		_exit(0);
	}
	st = side(core, true, t0, 0, T_END_S);
	{
		int cst = 0;

		waitpid(client, &cst, 0);
		wait(NULL);
		if (!WIFEXITED(cst) || WEXITSTATUS(cst)) st = 1;
	}
	if (!holds_ok()) st = 1;
	if (!losts_ok()) st = 1;
	printf("gblink-loopback: %s\n", st ? "FAILED" : "every phase holds");
	return st;
}
