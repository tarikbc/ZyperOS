// SPDX-License-Identifier: GPL-3.0-only
/* The Link Cable's wait: one game clocks a transfer and the other one is not
 * on the link yet, its player still at the title. Two cores over one
 * connection, each in a process of its own, with a game of this file's that
 * makes 32 transfers and keeps each byte it got.
 *
 *   gblink-wait gambatte_libretro.so
 *
 * The server's game clocks at once, the client's listens after 3 s (START).
 * Waited for in a read inside retro_run, the server's frontend had no turn of
 * its own in those 3 s, its menu, its volume and its stop unheard, for as long
 * as the other player took. Each run:
 *
 *   late    the frontend has its turns all through the wait (retro_run
 *           returned, with no picture, the socket asked for with
 *           RETRO_ENVIRONMENT_PRIVATE | 0x5A4E), not a byte of the game's
 *           memory moves, and each byte is the right one on both sides after
 *   state   a state taken in the wait and loaded in it: the same transfer
 *           waits, and is made once
 *   reset   the game reset in the wait, its first byte another one from
 *           there: the answer to the transfer that it left is nobody's
 *   hold    the client's player opens a menu in the wait: the server is asked
 *           to hold for it, and waits again after
 *   ends    the client's game ends in the wait: the server is told that it
 *           went within a second, and its player ends the game
 *   alone   a frontend that refuses the call: the wait is inside retro_run,
 *           and the bytes are right as well
 *
 * Exit 0 when all hold. mk/checks/check-gblink.mk runs it. */
#include <dlfcn.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>

#include "gblink-pair.h"
#include "libretro.h"

#define ENV_LINK_HOLD (RETRO_ENVIRONMENT_PRIVATE | 0x5A4C)
#define ENV_LINK_LOST (RETRO_ENVIRONMENT_PRIVATE | 0x5A4D)
#define ENV_LINK_WAIT (RETRO_ENVIRONMENT_PRIVATE | 0x5A4E)
struct link_hold { int fd, result; };

enum { TRANSFERS = 32, GOT = 0x10, T_LISTEN = 3000, T_ACT = 1000, T_BACK = 1500, T_END = 8000 };
enum { LATE, STATE, RESET, HOLD, ENDS, ALONE, CASES };
static const char *const name[CASES] = { "late", "state", "reset", "hold", "ends", "alone" };

typedef struct {
	int turns;                  /* the frontend's while the server's game waited, before the client listened */
	int pictures;               /* of calls that ended at the transfer */
	int asked, holds;
	int moved;                  /* bytes of its memory that moved in the wait */
	long long lost_at, left_at;
	int acted;
	unsigned char got[2][TRANSFERS];
} shared;
static shared *g_sh;
static int g_case, g_waits = -1;
static bool g_server, g_over;
static long long g_t0;

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 - g_t0;
}

static void quiet(enum retro_log_level level, const char *fmt, ...) { (void)level; (void)fmt; }

static bool env(unsigned cmd, void *data)
{
	struct link_hold *h = data;
	struct pollfd p = { -1, POLLIN, 0 };

	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = quiet;
		return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*(bool *)data = true;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return true;
	case ENV_LINK_HOLD:
		if (g_server) g_sh->holds++;
		p.fd = h->fd;
		poll(&p, 1, T_END);
		h->result = 1;
		return true;
	case ENV_LINK_LOST:
		if (g_server && !g_sh->lost_at) g_sh->lost_at = now_ms();
		g_over = true;
		h->result = 0;
		return true;
	case ENV_LINK_WAIT:
		if (g_case == ALONE) return false;
		if (g_server) g_sh->asked++;
		g_waits = h->fd;
		return true;
	default:
		return false;
	}
}

static int g_pictures;
static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; g_pictures++; }
static void sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_in(void) { }

/* START is the client's player in the two-player mode; SELECT, held from the
 * reset on, gives the server's game another first byte */
static int16_t state(unsigned port, unsigned dev, unsigned i, unsigned id)
{
	(void)dev; (void)i;
	if (port) return 0;
	if (!g_server) return id == RETRO_DEVICE_ID_JOYPAD_START && now_ms() >= T_LISTEN;
	return id == RETRO_DEVICE_ID_JOYPAD_SELECT && g_case == RESET && g_sh->acted;
}

/* Both: 32 transfers, B one more each time, what came in from $C010 on */
#define LOOP(sc) \
	0x04,                   /* loop: inc b */ \
	0x78,                   /* ld a,b */ \
	0xE0, 0x01,             /* ldh (SB),a */ \
	0x3E, sc,               /* ld a,sc */ \
	0xE0, 0x02,             /* ldh (SC),a */ \
	0xF0, 0x02,             /* wait: ldh a,(SC) */ \
	0xCB, 0x7F,             /* bit 7,a */ \
	0x20, 0xFA,             /* jr nz,wait */ \
	0xF0, 0x01,             /* ldh a,(SB) */ \
	0x22,                   /* ld (hl+),a */ \
	0x7D,                   /* ld a,l */ \
	0xFE, GOT + TRANSFERS,  /* cp */ \
	0x20, 0xEA,             /* jr nz,loop */ \
	0x18, 0xFE              /* jr $ */

static const unsigned char server_code[] = {
	0xF3, 0x31, 0xFE, 0xFF, /* di; ld sp,$FFFE */
	0x21, GOT, 0xC0,        /* ld hl,$C010 */
	0x3E, 0x10, 0xE0, 0x00, /* the buttons' half */
	0xF0, 0x00, 0xF0, 0x00, 0xF0, 0x00,
	0x06, 0x41,             /* ld b,$41 */
	0xE6, 0x04,             /* and SELECT */
	0x20, 0x02,             /* jr nz,+2 */
	0x06, 0x61,             /* ld b,$61 */
	LOOP(0x81),
};
static const unsigned char client_code[] = {
	0xF3, 0x31, 0xFE, 0xFF,
	0x21, GOT, 0xC0,
	0x3E, 0x10, 0xE0, 0x00,
	0xF0, 0x00,             /* title: ldh a,(P1) */
	0xE6, 0x08,             /* and START */
	0x20, 0xFA,             /* jr nz,title */
	0x06, 0x90,             /* ld b,$90 */
	LOOP(0x80),
};

static void make_rom(unsigned char *r, size_t n)
{
	static const unsigned char logo[] = {
		0xCE,0xED,0x66,0x66,0xCC,0x0D,0x00,0x0B,0x03,0x73,0x00,0x83,0x00,0x0C,0x00,0x0D,
		0x00,0x08,0x11,0x1F,0x88,0x89,0x00,0x0E,0xDC,0xCC,0x6E,0xE6,0xDD,0xDD,0xD9,0x99,
		0xBB,0xBB,0x67,0x63,0x6E,0x0E,0xEC,0xCC,0xDD,0xDC,0x99,0x9F,0xBB,0xB9,0x33,0x3E };
	unsigned char x = 0;
	int i;

	memset(r, 0, n);
	memcpy(r + 0x100, (unsigned char[]){ 0x00, 0xC3, 0x50, 0x01 }, 4);
	memcpy(r + 0x104, logo, sizeof logo);
	memcpy(r + 0x134, "LINKWAIT", 8);
	if (g_server) memcpy(r + 0x150, server_code, sizeof server_code);
	else memcpy(r + 0x150, client_code, sizeof client_code);
	for (i = 0x134; i < 0x14D; i++) x = (unsigned char)(x - r[i] - 1);
	r[0x14D] = x;
}

static int side(const char *core, int fd)
{
	static unsigned char rom[0x8000], was[0x2000], kept[1 << 20];
	void *h = dlopen(core, RTLD_NOW);
	struct retro_game_info gi = { "linkwait.gb", rom, sizeof rom, NULL };
	unsigned char *ram;
	bool seen = false, paused = false;
	int i;

	if (!h) { fprintf(stderr, "%s\n", dlerror()); return 2; }
#define SYM(type, var, sym) type; *(void **)&var = dlsym(h, sym); if (!var) { fprintf(stderr, "no %s\n", sym); return 2; }
	SYM(void (*set_env)(retro_environment_t), set_env, "retro_set_environment")
	SYM(void (*set_video)(retro_video_refresh_t), set_video, "retro_set_video_refresh")
	SYM(void (*set_sample)(retro_audio_sample_t), set_sample, "retro_set_audio_sample")
	SYM(void (*set_batch)(retro_audio_sample_batch_t), set_batch, "retro_set_audio_sample_batch")
	SYM(void (*set_poll)(retro_input_poll_t), set_poll, "retro_set_input_poll")
	SYM(void (*set_state)(retro_input_state_t), set_state, "retro_set_input_state")
	SYM(void (*init)(void), init, "retro_init")
	SYM(void (*run)(void), run, "retro_run")
	SYM(void (*reset)(void), reset, "retro_reset")
	SYM(void (*unload)(void), unload, "retro_unload_game")
	SYM(bool (*load)(const struct retro_game_info *), load, "retro_load_game")
	SYM(void *(*mem)(unsigned), mem, "retro_get_memory_data")
	SYM(size_t (*size)(void), size, "retro_serialize_size")
	SYM(bool (*save)(void *, size_t), save, "retro_serialize")
	SYM(bool (*back)(const void *, size_t), back, "retro_unserialize")
	SYM(void (*link_use)(int), link_use, "retro_zyperos_link_use")
	SYM(void (*link_pause)(bool), link_pause, "retro_zyperos_link_pause")
#undef SYM
	set_env(env);
	init();
	set_video(video); set_sample(sample); set_batch(batch); set_poll(poll_in); set_state(state);
	make_rom(rom, sizeof rom);
	if (!load(&gi)) { fprintf(stderr, "load failed\n"); return 2; }
	ram = mem(RETRO_MEMORY_SYSTEM_RAM);
	link_use(fd);
	while (!g_over && now_ms() < T_END) {
		const long long t = now_ms();

		/* What its player does in the wait */
		if (!g_server && g_case == ENDS && t >= T_BACK) {
			g_sh->left_at = now_ms();
			unload();
			return 0;
		}
		if (!g_server && g_case == HOLD && t >= T_ACT && !g_sh->acted) {
			g_sh->acted = paused = true;
			link_pause(true);
		}
		if (paused) {
			if (t < T_BACK) { poll(NULL, 0, 16); continue; }
			paused = false;
			link_pause(false);
		}
		if (g_server && g_waits >= 0) {
			struct pollfd p = { g_waits, POLLIN, 0 };

			if (!seen) memcpy(was, ram, sizeof was);
			seen = true;
			/* The long wait alone: one after it is for an answer that took
			 * over a frame */
			if (t < T_LISTEN)
				for (i = 0; i < (int)sizeof was; i++) g_sh->moved += was[i] != ram[i];
			if (g_case == STATE && !g_sh->acted && t >= T_ACT && !kept[0]) {
				if (size() > sizeof kept || !save(kept, size())) return 3;
				kept[0] |= 1;
			}
			if (g_case == STATE && !g_sh->acted && t >= T_BACK) {
				kept[0] &= (unsigned char)~1;
				if (!back(kept, size())) return 3;
				g_sh->acted = true;
				g_waits = -1;
			} else if (g_case == RESET && !g_sh->acted && t >= T_ACT) {
				g_sh->acted = true;
				reset();
				seen = false;
				g_waits = -1;
			} else {
				if (t < T_LISTEN) g_sh->turns++;
				if (poll(&p, 1, 16) == 0) continue;
			}
		}
		g_waits = -1;
		g_pictures = 0;
		run();
		if (g_server && g_waits >= 0) g_sh->pictures += g_pictures;
		else if (!g_over) poll(NULL, 0, 16);
	}
	if (g_server && g_case == ENDS)
		for (i = 0; i < (int)sizeof was; i++) g_sh->moved += was[i] != ram[i];
	memcpy(g_sh->got[g_server ? 0 : 1], ram + GOT, TRANSFERS);
	unload();
	return 0;
}

static bool right(const char *who, const unsigned char *got, int first, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (got[i] != (unsigned char)(first + i)) {
			printf("  FAIL %-5s the %s's transfer %d got 0x%02X, not 0x%02X\n", name[g_case], who, i, got[i],
			       (unsigned char)(first + i));
			return false;
		}
	return true;
}

static bool one(const char *core)
{
	struct timespec ts;
	int fd[2], st[2] = { 0, 0 }, i;
	pid_t pid[2];
	bool ok = true;

	memset(g_sh, 0, sizeof *g_sh);
	if (!link_pair(fd)) { perror("the connection"); return false; }
	clock_gettime(CLOCK_MONOTONIC, &ts);
	g_t0 = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
	fflush(stdout);
	for (i = 0; i < 2; i++)
		if ((pid[i] = fork()) == 0) {
			g_server = i == 0;
			close(fd[!i]);
			alarm(30);
			_exit(side(core, fd[i]));
		}
	close(fd[0]);
	close(fd[1]);
	for (i = 0; i < 2; i++) waitpid(pid[i], &st[i], 0);
#define CK(cond, ...) do { if (!(cond)) { ok = false; printf("  FAIL %-5s ", name[g_case]); printf(__VA_ARGS__); } } while (0)
	CK(!st[0] && !st[1], "the two sides ended with %d and %d\n", st[0], st[1]);
	if (g_case != ALONE) {
		/* 16 ms each: 3 s have 180. A third of them, for a busy computer */
		const int least = g_case == ENDS ? 30 : 60;

		CK(g_sh->turns >= least, "the server's frontend had %d turns while its game waited, under %d\n", g_sh->turns, least);
		CK(!g_sh->pictures, "%d pictures of a frame that had not ended\n", g_sh->pictures);
		CK(!g_sh->moved, "%d bytes of the game's memory moved in the wait\n", g_sh->moved);
	}
	if (g_case == HOLD) CK(g_sh->holds == 1, "the server held %d times for the client's menu, not once\n", g_sh->holds);
	if (g_case == STATE || g_case == RESET || g_case == HOLD) CK(g_sh->acted, "nothing was done in the wait\n");
	if (g_case == ENDS)
		CK(g_sh->lost_at && g_sh->lost_at - g_sh->left_at < 1000,
		   "the client's game ended at %lld, the server was told at %lld\n", g_sh->left_at, g_sh->lost_at);
	else if (g_case == RESET) {
		/* The client had the byte of the transfer that the reset left, and
		 * answered it: the server's first answer is its second */
		ok &= right("server", g_sh->got[0], 0x92, TRANSFERS - 1);
		CK(g_sh->got[1][0] == 0x42, "the client's first byte is 0x%02X, not 0x42\n", g_sh->got[1][0]);
		ok &= right("client", g_sh->got[1] + 1, 0x62, TRANSFERS - 1);
	} else {
		ok &= right("server", g_sh->got[0], 0x91, TRANSFERS);
		ok &= right("client", g_sh->got[1], 0x42, TRANSFERS);
	}
#undef CK
	if (ok) printf("  ok   %-5s %d turns of the frontend's in the wait, the core's call asked %d times\n",
	               name[g_case], g_sh->turns, g_sh->asked);
	return ok;
}

int main(int argc, char **argv)
{
	bool ok = true;

	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	if (argc != 2) { fprintf(stderr, "usage: %s gambatte_libretro.so\n", argv[0]); return 2; }
	g_sh = mmap(NULL, sizeof *g_sh, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	if (g_sh == MAP_FAILED) { perror("mmap"); return 2; }
	for (g_case = 0; g_case < CASES; g_case++) ok &= one(argv[1]);
	printf("gblink-wait: %s\n", ok ? "a transfer waits for the other game with the frontend's time its own" : "FAILED");
	return ok ? 0 : 1;
}
