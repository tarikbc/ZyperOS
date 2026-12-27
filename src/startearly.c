/* SPDX-License-Identifier: GPL-3.0-only
 * startearly.h's. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "startearly.h"
#include "startword.h"
#include "klog.h"
#include "db.h"
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include "platform.h"
#ifndef CLOCK_BOOTTIME                   /* a Mac, for the checks */
#define CLOCK_BOOTTIME CLOCK_MONOTONIC
#endif
#include <SDL.h>

static bool early;

#if defined(__linux__) && !defined(ZYPEROS_DESK)
#include <malloc.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

static pthread_t vid, warm;
static bool vid_on, vid_ok, warm_on, early_was;
#endif

bool start_early_on(void) { return early; }

/* The first program put its launcher first at the card, and every thread and
 * program has that from the one that made it: from here on the card is the
 * games' and the saves' as well */
static void card_as_ever(void)
{
#if defined(__linux__) && !defined(ZYPEROS_DESK)
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;

	while (d && (e = readdir(d)))
		if (e->d_name[0] != '.') syscall(SYS_ioprio_set, 1, atoi(e->d_name), 0);
	if (d) closedir(d);
#endif
}

void start_early_mark(const char *name)
{
	struct timespec t;

	clock_gettime(CLOCK_BOOTTIME, &t);
	fprintf(stderr, "zyt: %s %ld ms\n", name, (long)(t.tv_sec * 1000 + t.tv_nsec / 1000000));
	/* A picture of this launcher's is on the panel, the home or the charging
	 * screen, or the start goes back into its game, whose picture is not this
	 * process's: the first program and launch.sh wait for this, and launch.sh
	 * ends an early launcher that never says it */
	if (early && (!strcmp(name, "display-taken") || !strcmp(name, "a-game"))) {
		int fd;

		/* First: a launcher that ends on its way into its game had no home */
		if (!strcmp(name, "a-game") && (fd = open("/dev/early.game", O_WRONLY | O_CREAT | O_CLOEXEC, 0600)) >= 0) close(fd);
		if ((fd = open("/dev/early.shown", O_WRONLY | O_CREAT | O_CLOEXEC, 0600)) >= 0) close(fd);
		db_kept_end();
		card_as_ever();
		early = false;
	}
}

#if defined(__linux__) && !defined(ZYPEROS_DESK)
/* A context of its own with no display, one small draw on it: the driver's
 * libraries are mapped and relocated, its compiler and the GPU have run once,
 * so the display's own context finds all of it warm */
static void *warm_run(void *u)
{
	typedef void *(*gpa_t)(const char *);
	void *e = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL), *g = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_GLOBAL);
	void *(*gpd)(unsigned, void *, const intptr_t *), *dpy, *ctx, *cfg = NULL;
	unsigned (*init)(void *, int *, int *), (*bind)(unsigned), (*choose)(void *, const int *, void **, int, int *);
	void *(*mkctx)(void *, void *, void *, const int *);
	unsigned (*cur)(void *, void *, void *, void *);
	gpa_t gpa;
	static const int ca[] = { 0x3040, 4, 0x3033, 0, 0x3038 }, xa[] = { 0x3098, 2, 0x3038 };
	int n = 0;

	(void)u;
	if (!e || !g) return NULL;
	gpa = (gpa_t)dlsym(e, "eglGetProcAddress");
	*(void **)&gpd = gpa("eglGetPlatformDisplayEXT");
	*(void **)&init = dlsym(e, "eglInitialize");
	*(void **)&bind = dlsym(e, "eglBindAPI");
	*(void **)&choose = dlsym(e, "eglChooseConfig");
	*(void **)&mkctx = dlsym(e, "eglCreateContext");
	*(void **)&cur = dlsym(e, "eglMakeCurrent");
	if (!gpd || !(dpy = gpd(0x31DD /* surfaceless */, NULL, NULL)) || !init(dpy, NULL, NULL)) return NULL;
	start_early_mark("warm-egl");
	bind(0x30A0);
	choose(dpy, ca, &cfg, 1, &n);
	ctx = mkctx(dpy, n ? cfg : NULL, NULL, xa);
	if (!ctx || !cur(dpy, NULL, NULL, ctx)) return NULL;
	{
#define GL(ret, name, args) ret (*name) args; *(void **)&name = dlsym(g, #name)
		GL(void, glGenTextures, (int, unsigned *)); GL(void, glBindTexture, (unsigned, unsigned));
		GL(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
		GL(void, glGenFramebuffers, (int, unsigned *)); GL(void, glBindFramebuffer, (unsigned, unsigned));
		GL(void, glFramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int));
		GL(unsigned, glCreateShader, (unsigned)); GL(void, glShaderSource, (unsigned, int, const char *const *, const int *));
		GL(void, glCompileShader, (unsigned)); GL(unsigned, glCreateProgram, (void));
		GL(void, glAttachShader, (unsigned, unsigned)); GL(void, glLinkProgram, (unsigned)); GL(void, glUseProgram, (unsigned));
		GL(void, glEnableVertexAttribArray, (unsigned));
		GL(void, glVertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *));
		GL(void, glDrawArrays, (unsigned, int, int)); GL(void, glFinish, (void));
		static const char *vs = "attribute vec2 p;varying vec2 t;void main(){t=p;gl_Position=vec4(p,0.0,1.0);}";
		static const char *fs = "precision mediump float;uniform sampler2D s;varying vec2 t;void main(){gl_FragColor=texture2D(s,t);}";
		static const float q[] = { -1, -1, 3, -1, -1, 3 };
		static const unsigned char px[64 * 4 * 16];
		unsigned tx[2], fb, v, f, p;

		glGenTextures(2, tx);
		for (n = 0; n < 2; n++) {
			glBindTexture(0x0DE1, tx[n]);
			glTexImage2D(0x0DE1, 0, 0x1908, 16, 16, 0, 0x1908, 0x1401, px);
		}
		glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb);
		glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tx[1], 0);
		glBindTexture(0x0DE1, tx[0]);
		v = glCreateShader(0x8B31); glShaderSource(v, 1, &vs, NULL); glCompileShader(v);
		f = glCreateShader(0x8B30); glShaderSource(f, 1, &fs, NULL); glCompileShader(f);
		p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); glUseProgram(p);
		glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, 0x1406, 0, 0, q);
		glDrawArrays(4, 0, 3); glFinish();
#undef GL
	}
	cur(dpy, NULL, NULL, NULL);
	start_early_mark("warm-drawn");
	return NULL;
}

static void *vid_run(void *u)
{
	(void)u;
	/* The driver's first work done once, not by both at a time */
	if (warm_on) pthread_join(warm, NULL);
	/* A thread's heap grows by what each malloc asks for, one mprotect a
	 * time: the driver's compiler asks 10,000 times. Grown once instead */
	mallopt(M_MMAP_THRESHOLD, 32 << 20);
	mallopt(M_TRIM_THRESHOLD, 64 << 20);
	{
		void *volatile p = malloc(12 << 20);

		free(p);
	}
	start_early_mark("video-begin");
	vid_ok = plat_video_init();
	plat_video_hand_over();
	mallopt(M_MMAP_THRESHOLD, 128 << 10);
	mallopt(M_TRIM_THRESHOLD, 128 << 10);
	start_early_mark("video-ready");
	return NULL;
}

#define PARKED 9   /* the first home's icons' two, the gate, the card's database, the sums, the last home's icons, the scan, the pictures' two */
static struct { SDL_Thread *t; SDL_sem *go; int (*fn)(void *); void *ctx; char name[16]; } parked[PARKED];
static int parked_next;
static int parked_run(void *u)
{
	int i = (int)(intptr_t)u;

	SDL_SemWait(parked[i].go);
	if (!parked[i].fn) return 0;
	prctl(PR_SET_NAME, parked[i].name);
	return parked[i].fn(parked[i].ctx);
}

SDL_Thread *start_early_thread(int (*fn)(void *), const char *name, void *ctx)
{
	int i = parked_next;

	if (i >= PARKED || !parked[i].t) return SDL_CreateThread(fn, name, ctx);
	parked_next++;
	parked[i].fn = fn;
	parked[i].ctx = ctx;
	snprintf(parked[i].name, sizeof parked[i].name, "%s", name);
	SDL_SemPost(parked[i].go);
	return parked[i].t;
}

void start_early_threads_end(void)
{
	for (; parked_next < PARKED && parked[parked_next].t; parked_next++) {
		SDL_SemPost(parked[parked_next].go);
		SDL_DetachThread(parked[parked_next].t);
	}
}

static void park(void)
{
	for (int i = 0; i < PARKED; i++)
		if (!(parked[i].go = SDL_CreateSemaphore(0)) ||
		    !(parked[i].t = SDL_CreateThread(parked_run, "zyperos-parked", (void *)(intptr_t)i))) break;
}

static void words_out(void)
{
	static const char *const w[] = { "ZYPEROS_GATE", "ZYPEROS_GATE_CWD", "ZYPEROS_GATE_LOG", "ZYPEROS_GLWARM", "ZYPEROS_VIDTHREAD" };
	size_t i;

	for (i = 0; i < sizeof w / sizeof *w; i++) unsetenv(w[i]);
}

static const char *g_gate, *g_gate_cwd, *g_gate_log;
static bool g_want_warm, g_want_vid;

/* The files of the start are unpacked by as many threads as there are
 * processors, beside this: the thread that draws the first home goes before
 * them, or it waits a tick at a time. Threads made after it are as it is. */
void start_early_first(int nice_value) { if (early) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), nice_value); }

/* The card is there: the log on it, then the graphics on their thread */
static int gate_run(void *u)
{
	int fd;

	(void)u;
	fd = open(g_gate, O_RDONLY | O_CLOEXEC);   /* until the scripts open it to write */
	if (fd >= 0) close(fd);
	if (g_gate_cwd && chdir(g_gate_cwd)) perror("early: chdir");
	if (g_gate_log && (fd = open(g_gate_log, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644)) >= 0) {
		dup2(fd, 1);
		dup2(fd, 2);
		close(fd);
	}
	/* Each new thread waits for the system's loader while the driver loads:
	 * the log's one is made before */
	klog_open(NULL);
	warm_on = g_want_warm && g_want_vid && pthread_create(&warm, NULL, warm_run, NULL) == 0;
	if (g_want_vid) vid_on = pthread_create(&vid, NULL, vid_run, NULL) == 0;
	if (warm_on && !vid_on) pthread_detach(warm);
	start_early_mark("gate-open");
	return 0;
}

/* Made by the image's build when it held the image's size under WORD_AT */
#define START_ROOM "/etc/zyperos/start-room"

/* The kernel's line, and the partition of its root= with its number: on the
 * card, which is the virtual disk in the simulator */
static bool root_part(char *cmd, size_t n, char *dev, size_t dn, uint32_t *part)
{
	static const char *const cards[] = { "root=/dev/mmcblk0p", "root=/dev/vda" };
	FILE *f = fopen("/proc/cmdline", "r");
	const char *r = NULL, *number = NULL;
	size_t l;

	*cmd = 0;
	if (!f) return false;
	if (!fgets(cmd, (int)n, f)) *cmd = 0;
	fclose(f);
	for (size_t i = 0; !r && i < sizeof cards / sizeof *cards; i++)
		if ((r = strstr(cmd, cards[i]))) number = r + strlen(cards[i]);
	if (!r || (r != cmd && r[-1] != ' ')) return false;
	r += 5;
	l = strcspn(r, " \n");
	if (l >= dn) return false;
	memcpy(dev, r, l);
	dev[l] = 0;
	*part = (uint32_t)strtoul(number, NULL, 10);
	return *part > 0;
}

static int state_open(uint64_t *image, uint32_t *part, bool *trial)
{
	char cmd[2048], dev[32];
	uint8_t sb[96];
	uint64_t end;
	int fd;

	if (access(START_ROOM, F_OK) != 0 || !root_part(cmd, sizeof cmd, dev, sizeof dev, part) || strstr(cmd, "zycharge=1")) return -1;
	*trial = strstr(cmd, "zyperos.trial=1") != NULL;
	if ((fd = open(dev, O_RDWR | O_CLOEXEC)) < 0) return -1;
	if (pread(fd, sb, sizeof sb, 0) == (ssize_t)sizeof sb && (*image = image_id(sb, &end)) && end <= WORD_AT) {
		/* Emptied before anything in it is read or written, once: the
		 * settings' thread, the icons' and the main one all come here */
		static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
		static bool ours;
		bool ok;

		pthread_mutex_lock(&one);
		ok = ours = ours || room_take(fd, *image, *part);
		pthread_mutex_unlock(&one);
		if (ok) return fd;
	}
	close(fd);
	return -1;
}

int start_state_open(void)
{
	uint64_t image;
	uint32_t part;
	bool trial;

	return state_open(&image, &part, &trial);
}

bool start_early_was(void) { return early_was; }

bool start_scripts_have(void) { return !early_was || access("/dev/early.done", F_OK) == 0; }

static int icons_over;                 /* atomic: said by the icons' thread */
void start_icons_over(void) { __atomic_store_n(&icons_over, 1, __ATOMIC_RELEASE); }

bool start_word_due(void)
{
	static union { struct word w; char b[4096]; } was;
	struct word now;
	uint64_t image;
	uint32_t part;
	bool trial, due;
	int fd = state_open(&image, &part, &trial);

	if (fd < 0) return false;
	due = !trial && pread(fd, was.b, sizeof was, (off_t)WORD_AT) == (ssize_t)sizeof was && word_give(&was.w, image, part, false, false, &now) && now.good;
	close(fd);
	return due;
}

bool start_word_give(bool died)
{
	static union { struct word w; char b[4096]; } was, now;
	uint64_t image;
	uint32_t part;
	bool trial;
	int fd;

	if (!died && !__atomic_load_n(&icons_over, __ATOMIC_ACQUIRE)) return false;
	if ((fd = state_open(&image, &part, &trial)) < 0) return true;
	if (!trial && pread(fd, was.b, sizeof was, (off_t)WORD_AT) == (ssize_t)sizeof was && word_give(&was.w, image, part, died, early_was, &now.w)) {
		uint32_t late = was.w.image == image && was.w.part == part ? was.w.late & ~WORD_CAME : 0;

		if (now.w.late > late) fprintf(stderr, "start: the home came late, %u in a row, %d end the fast starts\n", (unsigned)now.w.late, WORD_LATE);
		else if (now.w.late < late) fprintf(stderr, "start: the home came in time, the late ones before it are forgotten\n");
		fprintf(stderr, "start: the next start of this system %s be a fast one%s\n", now.w.good ? "may" : "will not",
		        pwrite(fd, now.b, sizeof now, (off_t)WORD_AT) == (ssize_t)sizeof now && fsync(fd) == 0 ? "" : ": NOT kept");
	}
	close(fd);
	return true;
}

void start_early(void (*first)(void))
{
	SDL_Thread *waits;

	/* Every word read before the threads begin, and taken out once they are
	 * joined (words_out): Mesa and SDL read the environment on them */
	g_gate = getenv("ZYPEROS_GATE");
	g_gate_cwd = getenv("ZYPEROS_GATE_CWD");
	g_gate_log = getenv("ZYPEROS_GATE_LOG");
	g_want_warm = getenv("ZYPEROS_GLWARM") != NULL;
	g_want_vid = getenv("ZYPEROS_VIDTHREAD") != NULL;
	if (!g_gate) return;
	early = early_was = true;
	start_early_mark("early-main");
	plat_first_panel();
	/* What plat_video_init asks SDL for, said before its thread begins: SDL's
	 * table of hints has no lock, and the first picture is drawn beside it */
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
	SDL_SetHint(SDL_HINT_KMSDRM_REQUIRE_DRM_MASTER, "0");
	park();
	/* The first home is drawn while the card is still on its way: nothing
	 * in it asks the card (soft_first) */
	waits = start_early_thread(gate_run, "zyperos-gate", NULL);
	start_early_first(-15);
	if (first) first();
	start_early_first(0);
	if (waits) SDL_WaitThread(waits, NULL);
	else gate_run(NULL);
	if (!vid_on && !warm_on) words_out();
}

bool start_early_video(bool *ok)
{
	if (!vid_on) return false;
	pthread_join(vid, NULL);
	vid_on = false;
	words_out();
	*ok = vid_ok;
	return true;
}
#else
SDL_Thread *start_early_thread(int (*fn)(void *), const char *name, void *ctx) { return SDL_CreateThread(fn, name, ctx); }
void start_early_threads_end(void) { }
void start_early_first(int nice_value) { (void)nice_value; }
void start_early(void (*first)(void)) { (void)first; }
int start_state_open(void) { return -1; }
bool start_early_was(void) { return false; }
bool start_scripts_have(void) { return true; }
bool start_word_give(bool died) { (void)died; return true; }
bool start_word_due(void) { return false; }
void start_icons_over(void) { }
bool start_early_video(bool *ok) { (void)ok; return false; }
#endif
