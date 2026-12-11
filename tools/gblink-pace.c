/* SPDX-License-Identifier: GPL-3.0-only */
/* The Link Cable's pace on a computer: two Gambatte cores linked over a
 * stand-in Wi-Fi, each run as Diatom runs a game on a handheld.
 *
 *     cc -O2 -o gblink-pace tools/gblink-pace.c -Idiatom/src -ldl -lpthread
 *     ./gblink-pace path/to/gambatte_libretro.{so,dylib}           the check
 *     ./gblink-pace --one K DELAY_US PRESENT_US path/to/core       one run, said
 *
 * A handheld runs a Game Boy frame (retro_run) in a burst, about 2 ms of a
 * Brick's 16.6, presents it (6 ms on a Brick, its panel copy) and waits for
 * the display's next refresh. Gambatte's link makes the side that clocks a
 * transfer (the master) wait inside its frame for the other's answer, and
 * the other (the slave) answered only from inside its own frame: a request
 * that came while the slave waited for its display waited with it, for up to
 * a whole frame. The two displays are never in step (a Brick's 60.235 Hz, an
 * R36S's or a Pixel 2's own), so that wait went round every value from 0 to
 * a frame, and a Brick linked with an R36S over Wi-Fi ran Tetris DX at 32
 * fps and Heiankyo Alien at 22 (its core waiting 16.6 and 33 ms a frame for
 * 2.1 ms of work, 2026-12-09). And a slave's game that waits by reading SC
 * asked the socket at each read (an ioctl() and a poll()), thousands of
 * times a frame. The link's own thread (mk/patches/gambatte-link.patch) now
 * answers a request between frames and says when the socket has something,
 * so the game asks it only then.
 *
 * Two processes each load the core with a ROM made here: the server's game
 * (the master, internal clock) makes K transfers at the start of each frame
 * (LY 144) and counts them at $C002; the client's (the slave, external
 * clock) arms a transfer, counts the arm at $C004, waits for the transfer,
 * counts it at $C002, again and again. A third process is the Wi-Fi between
 * them: what one sends reaches the other DELAY_US later (1.5 ms each way, 3
 * ms there and back, a fair figure for two handhelds on one's hotspot). Each
 * side's display refreshes at its own rate, the server's every 16602 us
 * (60.235 Hz, a Brick's) and the client's every 16667 us (60 Hz), so the
 * time between the two refreshes goes round every value in 4.3 s, and a run
 * of 5 s meets each. A frame is its run, PRESENT_US of present, then the
 * wait for the next refresh; a frame whose run and present go past a
 * refresh waits for the one after, as on the panel.
 *
 * The check counts; it never times. A frame rate measured on a computer is
 * that computer's: the same core that ran its master at 60 fps on a quiet
 * Mac ran it at 46 to 55 beside a merge gate's sixteen checks, and the
 * old check read that as the link. What the link does is the same on both:
 * at each of the client's frames, a request already there that its game is
 * ready for (armed at $C004 once more than it has answered, so no transfer
 * of its own still running) either has a thread of the core's own to
 * answer it between frames, or it waits for this frame, and the master's
 * game waits with it in its transfer for up to a whole frame. With such a
 * thread the client waits for its answer before the frame (it always comes:
 * the thread's look is the one the frame would make first, and nothing
 * holds the core between frames), so no frame starts on one; with none,
 * the request is counted. On a Mac, the client's core's system calls in its
 * frames are counted too (the task's own count): each look at SC asking the
 * socket made thousands a frame. Neither count depends on the computer's
 * speed or load. The frame rates, the cores' times and how long the
 * client took to answer are said, not judged.
 *
 * The check: one transfer a frame (a game that trades a byte each frame,
 * Tetris's way), with a slave's game that waits on SC and one that waits in
 * HALT for the serial interrupt. No request the client's game was ready for
 * waits for its frame; its core makes no more than 8 system calls a frame
 * on average (a transfer is a read and a write, and a frame has one); and
 * the client's game takes every transfer the server's makes. Then two and
 * three transfers a frame are measured and said, not judged: those wait for
 * the other's next frame for each transfer after the first one, as a link
 * of two emulators each running its frame in a burst must (DESIGN.md 11.72,
 * the Link Cable's pace).
 *
 * Exit 0 when the check holds. make check-gblink runs it once
 * tools/gblink-core.sh has built the core for the computer, and skips
 * without it. */
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <sched.h>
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
#ifdef __APPLE__
#include <mach/mach.h>
#include <netinet/tcp.h>
#else
#include <dirent.h>
#include <linux/tcp.h>                /* struct tcp_info with its byte counts */
#endif

#include "libretro.h"

#define ENV_LINK_HOLD (RETRO_ENVIRONMENT_PRIVATE | 0x5A4C)
#define ENV_LINK_LOST (RETRO_ENVIRONMENT_PRIVATE | 0x5A4D)

struct link_hold {
	int fd;
	int result;
};

#define SERVER_PERIOD_US 16602        /* 60.235 Hz, a Brick's panel */
#define CLIENT_PERIOD_US 16667        /* 60 Hz */
#define WARMUP_US        2500000      /* linked (the client's first try) and steady */
#define MEASURE_US       5000000      /* past one turn of the refreshes' gap, 4.3 s */

/* How long a request the client's game is ready for may stay unanswered
 * when the core has a thread of its own to answer it: never reached by a
 * core whose thread answers (it always does, see the top); a core whose
 * thread never does would otherwise hold the check for ever */
#define STUCK_US         10000000

/* What each side saw, in memory all share; [0] the server's, [1] the
 * client's */
typedef struct {
	long long t0;                     /* the run's start, us */
	unsigned long frames[2];          /* frames run in the measure */
	double run_us[2];                 /* their runs, in all */
	long long run_max[2];             /* the longest */
	long transfers[2];                /* transfers its game took in the measure */
	int held[2];                      /* holds asked by the core (none here) */
	/* The client's frames in the measure that started with a request its
	 * game was ready for: left to the frame (no thread of the core's own),
	 * or answered before it by the core's own thread */
	long waited, answered_first;
	long long syscalls;               /* the client's core's in its frames; -1 not counted */
	/* The Wi-Fi's view: from a request reaching the client to its answer
	 * leaving it, in the measure */
	double answer_us;
	long answers;
	long long answer_max;
} shared;
static shared *g_sh;

static bool g_server;
static const char *g_role;
static const char *g_opts[20][2];
static int g_nopts;
static int g_k = 1;                   /* the master's transfers a frame */
static long long g_delay_us = 1500;   /* the Wi-Fi, each way */
static long long g_present_us = 6000; /* a Brick's present */
static bool g_halt;                   /* the slave's game waits in HALT, not on SC */

static long long now_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static void sleep_until(long long t)
{
	long long d;

	while ((d = t - now_us()) > 0) {
		struct timespec ts = { (time_t)(d / 1000000), (long)(d % 1000000) * 1000 };

		nanosleep(&ts, NULL);
	}
}

/* Threads in this process: this one, and any the core started (the link's
 * own, mk/patches/gambatte-link.patch) */
static int own_threads(void)
{
#ifdef __APPLE__
	thread_act_array_t t;
	mach_msg_type_number_t n, i;

	if (task_threads(mach_task_self(), &t, &n) != KERN_SUCCESS) return 1;
	for (i = 0; i < n; i++) mach_port_deallocate(mach_task_self(), t[i]);
	vm_deallocate(mach_task_self(), (vm_address_t)t, n * sizeof *t);
	return (int)n;
#else
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;
	int n = 0;

	if (!d) return 1;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.') n++;
	closedir(d);
	return n;
#endif
}

/* System calls this process made so far (every thread's), where the system
 * counts them: macOS's task events; -1 elsewhere */
static long long syscalls(void)
{
#ifdef __APPLE__
	task_events_info_data_t e;
	mach_msg_type_number_t c = TASK_EVENTS_INFO_COUNT;

	if (task_info(mach_task_self(), TASK_EVENTS_INFO, (task_info_t)&e, &c) != KERN_SUCCESS) return -1;
	return (unsigned)e.syscalls_unix;
#else
	return -1;
#endif
}

/* The core's end of the link: the one connected TCP socket in this process
 * (the Wi-Fi's are in its own), -1 until it is there */
static int link_fd(void)
{
	int fd;

	for (fd = 3; fd < 1024; fd++) {
		struct sockaddr_in a;
		socklen_t al = sizeof a;
		int type;
		socklen_t tl = sizeof type;

		if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &tl) == 0 && type == SOCK_STREAM &&
		    getpeername(fd, (struct sockaddr *)&a, &al) == 0 && a.sin_family == AF_INET)
			return fd;
	}
	return -1;
}

/* Units (two bytes) the core sent on it, all told: on the client, its
 * answers. TCP's own count, which the sending call updates before it
 * returns. */
static long sent_units(int fd)
{
#ifdef __APPLE__
	struct tcp_connection_info ti;
	socklen_t l = sizeof ti;

	if (getsockopt(fd, IPPROTO_TCP, TCP_CONNECTION_INFO, &ti, &l) < 0) return -1;
	return (long)(ti.tcpi_txbytes / 2);
#else
	struct tcp_info ti;
	socklen_t l = sizeof ti;

	if (getsockopt(fd, IPPROTO_TCP, TCP_INFO, &ti, &l) < 0) return -1;
	return (long)(ti.tcpi_bytes_sent / 2);
#endif
}

/* Bytes there that the core has not read */
static int unread(int fd)
{
	int n = 0;

	return ioctl(fd, FIONREAD, &n) == 0 ? n : 0;
}

static void core_log(enum retro_log_level level, const char *fmt, ...)
{
	va_list ap;

	if (level < RETRO_LOG_WARN) return;
	va_start(ap, fmt);
	printf("%s core: ", g_role);
	vprintf(fmt, ap);
	va_end(ap);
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
		*(bool *)data = false;
		return true;
	case ENV_LINK_HOLD:
	case ENV_LINK_LOST: {
		/* Neither pauses nor goes here: a hold in the measure is a fault
		 * of the run (the other one's end after it, the server's game
		 * unloaded first, is not) */
		long long t = now_us();

		if (t >= g_sh->t0 + WARMUP_US && t < g_sh->t0 + WARMUP_US + MEASURE_US)
			g_sh->held[g_server ? 0 : 1]++;
		((struct link_hold *)data)->result = 0;
		return true;
	}
	default:
		return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; }
static void sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_in(void) { }
static int16_t state(unsigned p, unsigned d, unsigned i, unsigned id) { (void)p; (void)d; (void)i; (void)id; return 0; }

/* The master's game: at each frame's LY 144, K transfers (internal clock),
 * each counted at $C002 (16 bits); then it waits for the next frame */
static const unsigned char master_code[] = {
	0xF3,                   /* 150 di */
	0x31, 0xFE, 0xFF,       /* 151 ld sp,$FFFE */
	0x06, 0x00,             /* 154 ld b,0 */
	0xF0, 0x44,             /* 156 frame: ldh a,(LY) */
	0xFE, 0x90,             /* 158 cp 144 */
	0x20, 0xFA,             /* 15A jr nz,frame */
	0x0E, 0x01,             /* 15C ld c,K (patched) */
	0x04,                   /* 15E xfer: inc b */
	0x78,                   /* 15F ld a,b */
	0xE0, 0x01,             /* 160 ldh (SB),a */
	0x3E, 0x81,             /* 162 ld a,$81 */
	0xE0, 0x02,             /* 164 ldh (SC),a */
	0xF0, 0x02,             /* 166 wait: ldh a,(SC) */
	0xCB, 0x7F,             /* 168 bit 7,a */
	0x20, 0xFA,             /* 16A jr nz,wait */
	0x21, 0x02, 0xC0,       /* 16C ld hl,$C002 */
	0x34,                   /* 16F inc (hl) */
	0x20, 0x02,             /* 170 jr nz,+2 */
	0x23,                   /* 172 inc hl */
	0x34,                   /* 173 inc (hl) */
	0x0D,                   /* 174 dec c */
	0x20, 0xE7,             /* 175 jr nz,xfer */
	0xF0, 0x44,             /* 177 out: ldh a,(LY) */
	0xFE, 0x90,             /* 179 cp 144 */
	0x28, 0xFA,             /* 17B jr z,out */
	0x18, 0xD7,             /* 17D jr frame */
};

/* The slave's game: $C002-$C005 cleared, then a byte ready (external
 * clock), the arm counted at $C004 once SC has it, the transfer waited for
 * by reading SC until it is done and counted at $C002, again. $C004 one more
 * than the transfers its core answered: armed, none running, ready. */
static const unsigned char slave_code[] = {
	0xF3,                   /* 150 di */
	0x31, 0xFE, 0xFF,       /* 151 ld sp,$FFFE */
	0xAF,                   /* 154 xor a */
	0x21, 0x02, 0xC0,       /* 155 ld hl,$C002 */
	0x22, 0x22, 0x22, 0x22, /* 158 ld (hl+),a (4) */
	0x06, 0x80,             /* 15C ld b,$80 */
	0x04,                   /* 15E loop: inc b */
	0x78,                   /* 15F ld a,b */
	0xE0, 0x01,             /* 160 ldh (SB),a */
	0x3E, 0x80,             /* 162 ld a,$80 */
	0xE0, 0x02,             /* 164 ldh (SC),a */
	0x21, 0x04, 0xC0,       /* 166 ld hl,$C004 */
	0x34,                   /* 169 inc (hl) */
	0x20, 0x02,             /* 16A jr nz,+2 */
	0x23,                   /* 16C inc hl */
	0x34,                   /* 16D inc (hl) */
	0xF0, 0x02,             /* 16E wait: ldh a,(SC) */
	0xCB, 0x7F,             /* 170 bit 7,a */
	0x20, 0xFA,             /* 172 jr nz,wait */
	0x21, 0x02, 0xC0,       /* 174 ld hl,$C002 */
	0x34,                   /* 177 inc (hl) */
	0x20, 0x02,             /* 178 jr nz,+2 */
	0x23,                   /* 17A inc hl */
	0x34,                   /* 17B inc (hl) */
	0x18, 0xE0,             /* 17C jr loop */
};

/* The same, waiting in HALT for the serial interrupt (IE bit 3, IME off)
 * instead of reading SC */
static const unsigned char slave_halt_code[] = {
	0xF3,                   /* 150 di */
	0x31, 0xFE, 0xFF,       /* 151 ld sp,$FFFE */
	0xAF,                   /* 154 xor a */
	0x21, 0x02, 0xC0,       /* 155 ld hl,$C002 */
	0x22, 0x22, 0x22, 0x22, /* 158 ld (hl+),a (4) */
	0x3E, 0x08,             /* 15C ld a,$08 */
	0xE0, 0xFF,             /* 15E ldh (IE),a */
	0x06, 0x80,             /* 160 ld b,$80 */
	0x04,                   /* 162 loop: inc b */
	0x78,                   /* 163 ld a,b */
	0xE0, 0x01,             /* 164 ldh (SB),a */
	0x3E, 0x80,             /* 166 ld a,$80 */
	0xE0, 0x02,             /* 168 ldh (SC),a */
	0x21, 0x04, 0xC0,       /* 16A ld hl,$C004 */
	0x34,                   /* 16D inc (hl) */
	0x20, 0x02,             /* 16E jr nz,+2 */
	0x23,                   /* 170 inc hl */
	0x34,                   /* 171 inc (hl) */
	0x76,                   /* 172 wait: halt */
	0x00,                   /* 173 nop */
	0xF0, 0x0F,             /* 174 ldh a,(IF) */
	0xCB, 0x5F,             /* 176 bit 3,a */
	0x28, 0xF8,             /* 178 jr z,wait */
	0xE6, 0xF7,             /* 17A and $F7 */
	0xE0, 0x0F,             /* 17C ldh (IF),a */
	0x21, 0x02, 0xC0,       /* 17E ld hl,$C002 */
	0x34,                   /* 181 inc (hl) */
	0x20, 0x02,             /* 182 jr nz,+2 */
	0x23,                   /* 184 inc hl */
	0x34,                   /* 185 inc (hl) */
	0x18, 0xDA,             /* 186 jr loop */
};

static void make_rom(unsigned char *rom, size_t n, bool master)
{
	unsigned char x = 0;
	int i;

	memset(rom, 0, n);
	rom[0x100] = 0x00; rom[0x101] = 0xC3; rom[0x102] = 0x50; rom[0x103] = 0x01;
	memcpy(rom + 0x134, "LINKPACE", 8);
	if (master) {
		memcpy(rom + 0x150, master_code, sizeof master_code);
		rom[0x15D] = (unsigned char)g_k;
	} else if (g_halt) {
		memcpy(rom + 0x150, slave_halt_code, sizeof slave_halt_code);
	} else {
		memcpy(rom + 0x150, slave_code, sizeof slave_code);
	}
	for (i = 0x134; i <= 0x14C; i++) x = (unsigned char)(x - rom[i] - 1);
	rom[0x14D] = x;
}

static long transfers(const unsigned char *wram)
{
	return wram ? (long)wram[2] | (long)wram[3] << 8 : 0;
}

/* The client, before each frame: a request there that its game is ready
 * for (armed at $C004 once more than its core answered: no transfer of its
 * own running) is answered before the frame by a thread of the core's own,
 * which this waits for; with no such thread, this frame answers it, and the
 * master waited for it in its transfer. 1: one was answered before the
 * frame; -1: one waits for the frame; 0: none there. */
static int before_frame(const unsigned char *wram)
{
	static int fd = -1;
	long sent;
	long long give_up;

	if (fd < 0 && (fd = link_fd()) < 0) return 0;
	if ((sent = sent_units(fd)) < 0) { fd = -1; return 0; }
	if (unread(fd) < 2 || ((((long)wram[4] | (long)wram[5] << 8) - sent) & 0xFFFF) != 1) return 0;
	if (own_threads() < 2) return -1;
	give_up = now_us() + STUCK_US;
	while (sent_units(fd) == sent) {
		if (now_us() > give_up) {
			printf("  FAIL the client's core has a thread of its own, and it left a request the game was"
			       " ready for unanswered for %d s\n", STUCK_US / 1000000);
			fflush(stdout);
			_exit(3);
		}
		sched_yield();
	}
	return 1;
}

/* One side: frames paced as a handheld's, measured from WARMUP_US for
 * MEASURE_US */
static int side(const char *core)
{
	static unsigned char rom[0x8000];
	void *h = dlopen(core, RTLD_NOW | RTLD_LOCAL);
	void (*set_env)(retro_environment_t), (*set_video)(retro_video_refresh_t);
	void (*set_sample)(retro_audio_sample_t), (*set_batch)(retro_audio_sample_batch_t);
	void (*set_poll)(retro_input_poll_t), (*set_state)(retro_input_state_t);
	void (*init)(void), (*run)(void), (*unload)(void);
	bool (*load)(const struct retro_game_info *);
	void *(*mem)(unsigned);
	struct retro_game_info gi;
	const int me = g_server ? 0 : 1;
	const long long period = g_server ? SERVER_PERIOD_US : CLIENT_PERIOD_US;
	const long long base = g_sh->t0 + (g_server ? 0 : 5000);
	long long from = g_sh->t0 + WARMUP_US, to = from + MEASURE_US;
	long t_from = -1;
	unsigned char *wram;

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
	set_env(env);
	init();
	set_video(video); set_sample(sample); set_batch(batch); set_poll(poll_in); set_state(state);
	make_rom(rom, sizeof rom, g_server);
	memset(&gi, 0, sizeof gi);
	gi.path = "linkpace.gb";
	gi.data = rom;
	gi.size = sizeof rom;
	if (!load(&gi)) { fprintf(stderr, "%s: load failed\n", g_role); return 2; }
	wram = mem(RETRO_MEMORY_SYSTEM_RAM);
	for (;;) {
		long long a = now_us(), b, r, t, s0 = -1, s1 = -1;

		if (a >= to) break;
		if (a >= from && t_from < 0) t_from = transfers(wram);
		if (!g_server) {
			int first = before_frame(wram);

			if (a >= from && first > 0) g_sh->answered_first++;
			if (a >= from && first < 0) g_sh->waited++;
			s0 = syscalls();
		}
		r = now_us();
		run();
		b = now_us();
		if (!g_server) s1 = syscalls();
		if (a >= from) {
			g_sh->frames[me]++;
			g_sh->run_us[me] += (double)(b - r);
			if (b - r > g_sh->run_max[me]) g_sh->run_max[me] = b - r;
			if (!g_server && g_sh->syscalls >= 0)
				g_sh->syscalls = s0 < 0 || s1 < 0 ? -1 : g_sh->syscalls + ((s1 - s0) & 0xFFFFFFFFLL);
		}
		/* Its present, then the display's next refresh: a frame past
		 * one waits for the one after */
		sleep_until(b + g_present_us);
		t = now_us();
		sleep_until(base + ((t - base) / period + 1) * period);
	}
	g_sh->transfers[me] = transfers(wram) - (t_from < 0 ? 0 : t_from);
	if (g_sh->transfers[me] < 0) g_sh->transfers[me] += 65536;
	unload();
	return 0;
}

/* The Wi-Fi: the client connects to `lfd`, and each byte either way
 * reaches the other end g_delay_us after it was sent */
#define QN 4096
typedef struct { long long due; unsigned char b; } qbyte;

static void wifi(int lfd, int port, long long end)
{
	static qbyte q[2][QN];
	static long long reached[QN];     /* each request's time it reached the client */
	unsigned head[2] = { 0, 0 }, tail[2] = { 0, 0 }, rput = 0, rget = 0;
	unsigned long to_client = 0, from_client = 0;
	const long long from = g_sh->t0 + WARMUP_US, to = from + MEASURE_US;
	struct sockaddr_in a;
	int c = -1, s, one = 1;

	while (now_us() < end) {
		struct pollfd l = { lfd, POLLIN, 0 };

		if (poll(&l, 1, 100) > 0 && (c = accept(lfd, NULL, NULL)) >= 0) break;
	}
	if (now_us() >= end) return;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if ((s = socket(AF_INET, SOCK_STREAM, 0)) < 0 || connect(s, (struct sockaddr *)&a, sizeof a) < 0) {
		perror("wifi: the server");
		return;
	}
	setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
	setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
	while (now_us() < end) {
		/* [0] the client's bytes to the server, [1] the server's to the
		 * client */
		struct pollfd p[2] = { { c, POLLIN, 0 }, { s, POLLIN, 0 } };
		int out[2] = { s, c }, d, wait_ms = 50;
		long long t = now_us();

		for (d = 0; d < 2; d++)
			if (head[d] != tail[d]) {
				long long w = q[d][head[d] % QN].due - t;
				int ms = w <= 0 ? 0 : (int)((w + 999) / 1000);

				if (ms < wait_ms) wait_ms = ms;
			}
		/* poll() waits whole milliseconds: the last one in a spin */
		if (wait_ms > 1) poll(p, 2, wait_ms - 1);
		else poll(p, 2, 0);
		for (d = 0; d < 2; d++) {
			unsigned char b[256];
			ssize_t n, i;

			if (!(p[d].revents & (POLLIN | POLLHUP | POLLERR))) continue;
			if ((n = read(p[d].fd, b, sizeof b)) <= 0) return;
			t = now_us();
			for (i = 0; i < n && tail[d] - head[d] < QN; i++, tail[d]++) {
				q[d][tail[d] % QN].due = t + g_delay_us;
				q[d][tail[d] % QN].b = b[i];
				/* An answer whole (a unit is two bytes, and here every
				 * unit the client sends answers the oldest request): how
				 * long after its request reached the client */
				if (d == 0 && ++from_client % 2 == 0 && rget != rput) {
					long long w = t - reached[rget++ % QN];

					if (t >= from && t < to) {
						g_sh->answer_us += (double)w;
						g_sh->answers++;
						if (w > g_sh->answer_max) g_sh->answer_max = w;
					}
				}
			}
		}
		t = now_us();
		for (d = 0; d < 2; d++) {
			unsigned char b[256];
			size_t n = 0, i;

			while (head[d] != tail[d] && q[d][head[d] % QN].due <= t && n < sizeof b)
				b[n++] = q[d][head[d]++ % QN].b;
			if (n && write(out[d], b, n) != (ssize_t)n) return;
			if (d == 1)
				for (i = 0; i < n; i++)
					if (++to_client % 2 == 0) reached[rput++ % QN] = now_us();
		}
	}
	close(c);
	close(s);
}

static int free_port(void)
{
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
		if (ok) return p;
	}
	return 56400;
}

typedef struct {
	double fps[2], run_ms[2], max_ms[2];
	long frames[2], made, taken, waited, first;
	double sys_frame;                 /* the client's core's system calls a frame; -1 not counted */
	int held;
} result;

/* One linked run: K transfers a frame, the Wi-Fi's delay, the present */
static int one_run(const char *core, int k, long long delay_us, long long present_us, bool halt, result *r)
{
	static const char *digits[12] = { "1", "2", "7", "0", "0", "0", "0", "0", "0", "0", "0", "1" };
	static char keys[12][48], sport[8], cport[8];
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	pid_t server, client, net;
	int i, st = 0, cst = 0, lfd, port = free_port();
	double secs = MEASURE_US / 1e6;

	g_k = k;
	g_halt = halt;
	g_delay_us = delay_us;
	g_present_us = present_us;
	memset(g_sh, 0, sizeof *g_sh);
	g_nopts = 0;
	snprintf(sport, sizeof sport, "%d", port);
	g_opts[g_nopts][0] = "gambatte_gb_link_network_port"; g_opts[g_nopts++][1] = sport;
	for (i = 0; i < 12; i++) {
		snprintf(keys[i], sizeof keys[i], "gambatte_gb_link_network_server_ip_%d", i + 1);
		g_opts[g_nopts][0] = keys[i];
		g_opts[g_nopts++][1] = digits[i];
	}
	g_opts[g_nopts][0] = "gambatte_gb_link_pause"; g_opts[g_nopts++][1] = "enabled";
	g_opts[g_nopts][0] = "gambatte_gb_link_numbers"; g_opts[g_nopts++][1] = "enabled";
	g_opts[g_nopts][0] = "gambatte_gb_link_mode";
	/* The client's port the Wi-Fi's, on one of its own */
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if ((lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0 || bind(lfd, (struct sockaddr *)&a, sizeof a) < 0 ||
	    listen(lfd, 4) < 0 || getsockname(lfd, (struct sockaddr *)&a, &al) < 0) {
		perror("the Wi-Fi");
		return 2;
	}
	snprintf(cport, sizeof cport, "%d", ntohs(a.sin_port));
	g_sh->t0 = now_us() + 300000;
	fflush(stdout);
	if ((net = fork()) == 0) {
		wifi(lfd, port, g_sh->t0 + WARMUP_US + MEASURE_US + 1000000);
		_exit(0);
	}
	if ((client = fork()) == 0) {
		close(lfd);
		g_role = "client";
		g_opts[g_nopts++][1] = "Network Client";
		g_opts[0][1] = cport;
		sleep_until(g_sh->t0 + 200000);  /* the server listens first, as the host does */
		_exit(side(core));
	}
	/* The server in a process of its own too, as on a handheld: the core
	 * (and its link's thread, its pipe) never loaded in this one, which
	 * forks the next run's */
	if ((server = fork()) == 0) {
		close(lfd);
		g_role = "server";
		g_server = true;
		g_opts[g_nopts++][1] = "Network Server";
		_exit(side(core));
	}
	close(lfd);
	waitpid(server, &st, 0);
	waitpid(client, &cst, 0);
	kill(net, SIGTERM);
	waitpid(net, NULL, 0);
	st = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
	if (!WIFEXITED(cst) || WEXITSTATUS(cst)) st = st ? st : 1;
	for (i = 0; i < 2; i++) {
		r->frames[i] = (long)g_sh->frames[i];
		r->fps[i] = g_sh->frames[i] / secs;
		r->run_ms[i] = g_sh->frames[i] ? g_sh->run_us[i] / g_sh->frames[i] / 1000.0 : 0;
		r->max_ms[i] = g_sh->run_max[i] / 1000.0;
	}
	r->made = g_sh->transfers[0];
	r->taken = g_sh->transfers[1];
	r->waited = g_sh->waited;
	r->first = g_sh->answered_first;
	r->sys_frame = g_sh->syscalls < 0 || !g_sh->frames[1] ? -1 : (double)g_sh->syscalls / g_sh->frames[1];
	r->held = g_sh->held[0] + g_sh->held[1];
	printf("  %d a frame, slave on %s, Wi-Fi %.1f ms each way, present %.1f ms: %ld transfers made, %ld taken;"
	       " of the client's %ld frames, %ld met a request its game was ready for and no thread of the core's"
	       " own to answer it (%ld had one answered first); ",
	       k, halt ? "HALT" : "SC", delay_us / 1000.0, present_us / 1000.0, r->made, r->taken, r->frames[1],
	       r->waited, r->first);
	if (r->sys_frame >= 0) printf("the client's core %.1f system calls a frame", r->sys_frame);
	else printf("system calls not counted on this system");
	printf("%s\n", r->held ? " (a hold!)" : "");
	printf("    said: server %.1f fps, its core %.2f ms a frame (longest %.1f); client %.1f fps, %.2f ms;"
	       " the client answered %.2f ms after a request reached it (longest %.1f)\n",
	       r->fps[0], r->run_ms[0], r->max_ms[0], r->fps[1], r->run_ms[1],
	       g_sh->answers ? g_sh->answer_us / g_sh->answers / 1000.0 : 0, g_sh->answer_max / 1000.0);
	return st;
}

int main(int argc, char **argv)
{
	const char *core;
	result r;
	int st, halt;
	bool ok = true;

	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	g_sh = mmap(NULL, sizeof *g_sh, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	if (g_sh == MAP_FAILED) { perror("mmap"); return 2; }
	if (argc == 7 && !strcmp(argv[1], "--one")) {
		core = argv[6];
		return one_run(core, atoi(argv[2]), atoll(argv[3]), atoll(argv[4]), !strcmp(argv[5], "halt"), &r);
	}
	if (argc != 2) {
		fprintf(stderr, "usage: %s gambatte_libretro.so\n"
		        "       %s --one K DELAY_US PRESENT_US sc|halt gambatte_libretro.so\n", argv[0], argv[0]);
		return 2;
	}
	core = argv[1];
	printf("gblink-pace: a Brick's frame (present 6 ms) on a 60.235 Hz display, the other's 60 Hz, "
	       "over a Wi-Fi of 1.5 ms each way\n");
	for (halt = 0; halt < 2; halt++) {
		if ((st = one_run(core, 1, 1500, 6000, halt, &r))) return st;
		if (r.held) { printf("  FAIL a hold in a run with no pause and no cut\n"); ok = false; }
		if (r.waited) {
			printf("  FAIL %ld of the client's frames started on a request its game was ready for, with no"
			       " thread of the core's own to answer it: the server's game waited for the other's frame,"
			       " not for the Wi-Fi\n", r.waited);
			ok = false;
		}
		if (r.sys_frame > 8.0) {
			printf("  FAIL the client's core made %.1f system calls a frame on average, over 8: its game's"
			       " waits for the link cost it\n", r.sys_frame);
			ok = false;
		}
		/* Every transfer the server's game made, the client's took (one
		 * may be on its way at each end of the measure) */
		if (r.made < r.frames[0] - 1 || r.taken < r.made - 2 || r.taken > r.made + 2) {
			printf("  FAIL %ld transfers made in the server's %ld frames, %ld taken: one a frame, each"
			       " taken\n", r.made, r.frames[0], r.taken);
			ok = false;
		}
	}
	printf("  (said, not judged: more than one transfer a frame)\n");
	one_run(core, 2, 1500, 6000, true, &r);
	one_run(core, 3, 1500, 6000, true, &r);
	printf("gblink-pace: %s\n", ok ? "the pace holds" : "FAILED");
	return ok ? 0 : 1;
}
