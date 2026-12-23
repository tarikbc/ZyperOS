/* SPDX-License-Identifier: GPL-3.0-only */
/* See framerec.h. Kept in memory while the game runs, and written as it ends:
 * the card's own writes would be in the numbers otherwise. */
#include "framerec.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_FRAMES 12000           /* 200 s at 60 */
#define SETTLE_US  10000000ull     /* shaders made and the clocks up: left out */
#define COUNTED_US 60000000ull
#define MAX_THREADS 48
#define LINES_MAX  16384
#define LINES_US   1000000ull      /* after RUN: the map, the levels, the options */
#define PLAYED_US  10000000ull

typedef struct { int tid; char name[20]; uint64_t cpu_us; } thread_cpu;

static struct {
	int               state;       /* 0 not asked, 1 on, -1 off */
	framerec_frame   *frame;
	framerec_picture *picture;
	size_t            n, last_seq;
	uint64_t          began, cpu0;
	bool              open, running;
	int               taken;       /* the threads' times: 0, 1 begun, 2 both */
	thread_cpu        a[MAX_THREADS], b[MAX_THREADS];
	int               na, nb;
} R;

bool framerec_on(void)
{
	if (!R.state) {
		const char *p = getenv("DIATOM_FRAME_RECORD");

		R.state = p && p[0] ? 1 : -1;
	}
	return R.state > 0;
}

static uint64_t thread_us(void)
{
	struct timespec t;

	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) return 0;
	return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

/* Each thread's processor time so far, from the scheduler's own count in
 * nanoseconds: which one works more under one driver than the other */
static int threads_now(thread_cpu *t)
{
	DIR *d = opendir("/proc/self/task");
	struct dirent *e;
	int n = 0;

	if (!d) return 0;
	while (n < MAX_THREADS && (e = readdir(d))) {
		char p[64];
		unsigned long long ns = 0;
		FILE *f;

		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		t[n].tid = atoi(e->d_name);
		snprintf(p, sizeof p, "/proc/self/task/%d/schedstat", t[n].tid);
		if (!(f = fopen(p, "r"))) continue;
		if (fscanf(f, "%llu", &ns) != 1) ns = 0;
		fclose(f);
		t[n].cpu_us = ns / 1000;
		snprintf(t[n].name, sizeof t[n].name, "?");
		snprintf(p, sizeof p, "/proc/self/task/%d/comm", t[n].tid);
		if ((f = fopen(p, "r"))) {
			if (fgets(t[n].name, sizeof t[n].name, f)) t[n].name[strcspn(t[n].name, "\n")] = '\0';
			fclose(f);
		}
		n++;
	}
	closedir(d);
	return n;
}

void framerec_begin(uint64_t now)
{
	if (!framerec_on()) return;
	if (!R.frame) R.frame = calloc(MAX_FRAMES, sizeof *R.frame);
	if (!R.picture) R.picture = calloc(MAX_FRAMES + 1, sizeof *R.picture);
	if (!R.frame || !R.picture) {
		fprintf(stderr, "framerec: no memory for the record\n");
		R.state = -1;
		return;
	}
	/* Touched now, so no frame pays for a new page */
	memset(R.frame, 0, MAX_FRAMES * sizeof *R.frame);
	memset(R.picture, 0, (MAX_FRAMES + 1) * sizeof *R.picture);
	R.n = R.last_seq = 0;
	R.taken = R.na = R.nb = 0;
	R.began = now;
	R.running = false;
	__atomic_store_n(&R.open, true, __ATOMIC_RELEASE);
}

void framerec_run_begin(uint64_t now)
{
	if (!R.open || R.n >= MAX_FRAMES) return;
	if (!R.taken && now - R.began >= SETTLE_US) { R.na = threads_now(R.a); R.taken = 1; }
	else if (R.taken == 1 && now - R.began >= SETTLE_US + COUNTED_US) { R.nb = threads_now(R.b); R.taken = 2; }
	R.frame[R.n].start = now;
	R.running = true;
	R.cpu0 = thread_us();
}

void framerec_target(uint64_t us)
{
	if (R.open && R.running) R.frame[R.n].target_us += (uint32_t)us;
}

void framerec_run_end(uint64_t now, bool shown)
{
	if (!R.open || !R.running) return;
	R.frame[R.n].cpu_us = (uint32_t)(thread_us() - R.cpu0);
	R.frame[R.n].end = now;
	R.frame[R.n].shown = shown;
	R.running = false;
	R.n++;
}

void framerec_handed(uint32_t seq, uint64_t now, uint64_t throttle_us)
{
	framerec_frame *f;

	if (!R.open || !R.n) return;
	f = &R.frame[R.n - 1];
	f->seq = seq <= MAX_FRAMES ? seq : 0;
	f->handed = now;
	f->throttle_us = (uint32_t)throttle_us;
	if (f->seq) R.last_seq = seq;
}

void framerec_mark_at(uint32_t seq, framerec_mark m, uint64_t at)
{
	if (!seq || seq > MAX_FRAMES || !__atomic_load_n(&R.open, __ATOMIC_ACQUIRE)) return;
	__atomic_store_n(&R.picture[seq].at[m], at, __ATOMIC_RELAXED);
}

/* ---- the report ---------------------------------------------------------- */

typedef struct { double *v; size_t n; } list;

static int up(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;

	return x < y ? -1 : x > y;
}

/* One line: the average, the middle, the 99th of 100, and the slowest 1 %'s
 * average, in ms. The list is sorted by it. */
static void say(FILE *out, const char *what, list *l)
{
	double sum = 0, slow = 0;
	size_t i, k = l->n / 100;

	if (!l->n) { fprintf(out, "%-34s none\n", what); return; }
	if (!k) k = 1;
	qsort(l->v, l->n, sizeof *l->v, up);
	for (i = 0; i < l->n; i++) sum += l->v[i];
	for (i = l->n - k; i < l->n; i++) slow += l->v[i];
	fprintf(out, "%-34s avg %6.2f  mid %6.2f  p99 %6.2f  slowest1%% %6.2f  max %6.2f  n %zu\n", what,
	        sum / (double)l->n / 1000, l->v[l->n / 2] / 1000, l->v[l->n - 1 - (l->n - 1) / 100] / 1000,
	        slow / (double)k / 1000, l->v[l->n - 1] / 1000, l->n);
}

static void add(list *l, double v) { l->v[l->n++] = v; }

/* b - a where both were marked, in l */
static void part(list *l, uint64_t a, uint64_t b)
{
	if (a && b) add(l, (double)b - (double)a);
}

void framerec_report(FILE *out, const framerec_data *d)
{
	enum { GLASS, READY, SHOW, CORE, CPU, TARGET, THROTTLE, DRAW, SWAP, LOCK, FLIP, LISTS };
	static const char *const name[LISTS] = {
		"frame time on glass", "core start to GPU done", "handed over to glass",
		"the core, its waits left out", "the core's processor time", "wait: a texture to draw in",
		"wait: the frame before on the GPU", "draw on the panel's buffer", "in eglSwapBuffers",
		"in gbm lock_front_buffer", "flip asked to glass",
	};
	list l[LISTS];
	double *mem = malloc(sizeof *mem * (d->frames + 1) * LISTS), per = d->period_us;
	uint64_t first = 0, last = 0, prev = 0, s0 = 0, s1 = 0;
	unsigned long ran = 0, undrawn = 0, shown = 0, lost = 0, late = 0, oldway = 0, early = 0;
	unsigned long steps[5] = { 0 }, refreshes = 0;
	size_t i;

	if (!mem) return;
	for (i = 0; i < LISTS; i++) { l[i].v = mem + i * (d->frames + 1); l[i].n = 0; }
	for (i = 0; i < d->frames; i++) {
		const framerec_frame *f = &d->frame[i];
		const uint64_t *at;

		if (f->start < d->from || f->start >= d->to) continue;
		if (!s0) s0 = f->start;
		s1 = f->start;
		ran++;
		if (!f->shown) undrawn++;
		add(&l[CORE], (double)(f->end - f->start) - f->target_us);
		add(&l[CPU], f->cpu_us);
		add(&l[TARGET], f->target_us);
		if (!f->seq || f->seq >= d->pictures) continue;
		add(&l[THROTTLE], f->throttle_us);
		at = d->picture[f->seq].at;
		if (!at[FR_GLASS]) { lost++; continue; }
		shown++;
		if (!first) first = at[FR_GLASS];
		last = at[FR_GLASS];
		if (prev) {
			double gone = (double)at[FR_GLASS] - (double)prev;

			add(&l[GLASS], gone);
			if (per > 0) {
				long k = (long)(gone / per + 0.5);

				steps[k < 1 ? 0 : k > 4 ? 4 : k]++;
				refreshes += k > 0 ? (unsigned long)k : 0;
			}
		}
		prev = at[FR_GLASS];
		part(&l[READY], f->start, at[FR_GPU]);
		part(&l[SHOW], f->handed, at[FR_GLASS]);
		part(&l[DRAW], at[FR_TAKEN], at[FR_DRAWN]);
		part(&l[SWAP], at[FR_DRAWN], at[FR_SWAPPED]);
		part(&l[LOCK], at[FR_SWAPPED], at[FR_LOCKED]);
		part(&l[FLIP], at[FR_ASKED], at[FR_GLASS]);
		/* A refresh passed that it had a whole one to be ready for */
		if (per > 0 && (double)(at[FR_GLASS] - f->handed) > 2 * per) late++;
		if (per > 0 && at[FR_ASKED] && (double)at[FR_GLASS] - (double)at[FR_ASKED] > 1.25 * per) oldway++;
		/* The fence's own thread is told within a fraction of a ms */
		if (at[FR_GPU] > at[FR_GLASS] + 1000) early++;
	}
	fprintf(out, "counted %.1f s: %lu frames run, %lu left undrawn, %lu on glass, %lu handed over and not shown\n",
	        s1 > s0 ? (double)(s1 - s0) / 1e6 : 0.0, ran, undrawn, shown, lost);
	fprintf(out, "GATE average %.3f fps on glass, slowest1%% below; the game ran %.3f fps\n",
	        last > first ? (double)(shown - 1) * 1e6 / (double)(last - first) : 0.0,
	        s1 > s0 ? (double)(ran - 1) * 1e6 / (double)(s1 - s0) : 0.0);
	for (i = 0; i < LISTS; i++) say(out, name[i], &l[i]);
	if (per > 0)
		fprintf(out, "refresh %.4f Hz: a frame stayed 1 refresh %lu, 2 %lu, 3 %lu, 4 or more %lu, under one %lu; "
		        "%lu refreshes for %lu frames\n", 1e6 / per, steps[1], steps[2], steps[3], steps[4], steps[0],
		        refreshes, shown ? shown - 1 : 0);
	fprintf(out, "late: %lu frames more than 2 refreshes from handed over to glass (the summary's own count, "
	        "from the flip on: %lu)\n", late, oldway);
	fprintf(out, "on glass before the GPU had finished: %lu\n", early);
	free(mem);
}

static void threads_report(FILE *out)
{
	int i, j;

	if (R.taken != 2) { fprintf(out, "threads: the game ended before the counted part did\n"); return; }
	fprintf(out, "threads, ms of processor time a second:\n");
	for (i = 0; i < R.nb; i++) {
		uint64_t was = 0;

		for (j = 0; j < R.na; j++) if (R.a[j].tid == R.b[i].tid) was = R.a[j].cpu_us;
		if (R.b[i].cpu_us - was < COUNTED_US / 2000) continue;   /* under half a ms a second */
		fprintf(out, "  %-16s %7.2f\n", R.b[i].tid == (int)getpid() ? "main (the core)" : R.b[i].name, (double)(R.b[i].cpu_us - was) * 1000 / (double)COUNTED_US);
	}
}

void framerec_end(double period_us)
{
	const char *path = getenv("DIATOM_FRAME_RECORD");
	framerec_data d;
	char raw[512];
	FILE *f;
	size_t i;
	int m;

	if (!R.open) return;
	__atomic_store_n(&R.open, false, __ATOMIC_RELEASE);
	d.frame = R.frame;
	d.frames = R.n;
	d.picture = R.picture;
	d.pictures = R.last_seq + 1;
	d.period_us = period_us;
	d.from = R.began + SETTLE_US;
	d.to = d.from + COUNTED_US;
	if (!(f = fopen(path, "w"))) { perror(path); return; }
	framerec_report(f, &d);
	threads_report(f);
	if (fclose(f) != 0) perror(path);

	/* Every frame, for a closer look: us from the game's start, 0 none */
	snprintf(raw, sizeof raw, "%s.tsv", path);
	if (!(f = fopen(raw, "w"))) { perror(raw); return; }
	fputs("start\tend\ttarget_us\tcpu_us\tthrottle_us\tshown\tseq\thanded\ttaken\tdrawn\tswapped\tlocked\tasked\tglass\tgpu\n", f);
#define REL(t) ((t) ? (unsigned long long)((t) - R.began) : 0ull)
	for (i = 0; i < R.n; i++) {
		const framerec_frame *r = &R.frame[i];

		fprintf(f, "%llu\t%llu\t%u\t%u\t%u\t%d\t%u\t%llu", REL(r->start), REL(r->end), r->target_us,
		        r->cpu_us, r->throttle_us, r->shown, r->seq, REL(r->handed));
		for (m = 0; m < FR_MARKS; m++) fprintf(f, "\t%llu", REL(R.picture[r->seq].at[m]));
		fputc('\n', f);
	}
#undef REL
	if (fclose(f) != 0) perror(raw);
}

/* ---- the last game's lines ------------------------------------------------ */

static uint64_t mono_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

static struct { char buf[LINES_MAX]; size_t used; uint64_t run_at; } L;

/* What came before RUN (the game's options, its display), RUN, and what
 * follows it at once (the map, the levels). A line in the middle of a game (a
 * level, the menu's) is not its start's. */
void framerec_line(const char *line)
{
	const char *path = getenv("DIATOM_LAST_GAME");
	size_t n = strlen(line) + 1;

	if (!path || !path[0] || n > sizeof L.buf) return;
	if (L.run_at && mono_us() - L.run_at > LINES_US) return;
	/* The launcher says a game's own again before each RUN, so the oldest
	 * go first */
	while (L.used + n > sizeof L.buf) {
		char *nl = memchr(L.buf, '\n', L.used);
		size_t gone = nl ? (size_t)(nl - L.buf) + 1 : L.used;

		memmove(L.buf, L.buf + gone, L.used - gone);
		L.used -= gone;
	}
	if (!strncmp(line, "RUN\t", 4)) L.run_at = mono_us();
	memcpy(L.buf + L.used, line, n - 1);
	L.buf[L.used + n - 1] = '\n';
	L.used += n;
}

void framerec_lines_done(void)
{
	const char *path = getenv("DIATOM_LAST_GAME");
	char tmp[512];
	FILE *f;

	/* One left at once is not the one to play again */
	if (path && path[0] && L.run_at && mono_us() - L.run_at > PLAYED_US) {
		snprintf(tmp, sizeof tmp, "%s.new", path);
		if ((f = fopen(tmp, "w"))) {
			bool ok = fwrite(L.buf, 1, L.used, f) == L.used;

			if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) {
				perror(tmp);
				unlink(tmp);
			}
		} else {
			perror(tmp);
		}
	}
	L.run_at = 0;
	L.used = 0;
}
