/* SPDX-License-Identifier: GPL-3.0-only
 * zystart: the start's first program, in /sbin/init's place (/init of the
 * kernel's own search is not used). It starts busybox's init itself.
 *
 * After a start that ended well it has the last home on the panel first: the
 * kernel starts it, it puts the logo there, reads the home's files with every
 * core, mounts what the launcher needs (the card's games partition too, a
 * clean one) and starts the launcher at once, which draws the home from what
 * the start before kept behind the image (ZyperOS's src/startword.h). init
 * follows when the home is there, when the launcher ends, or after HOLD_MS
 * whatever happened, and does everything else as ever.
 *
 * Any doubt is a start as without this program (gate.h): init at once. A
 * child does the work, so whatever breaks in it, init still runs.
 *
 * What it leaves for the scripts, each a file that says a step is done:
 *   /dev/early.mounts    /proc, /sys, /run and the others (inittab)
 *   /dev/early.card      the games partition, clean (datapart)
 *   /dev/early.starting  the start before's marker, as it was (crashlog)
 *   /dev/early.turn      the log's turn is done (launch.sh)
 *   /dev/early.seed      the random numbers' seed is this program's (datapart)
 *   /dev/early.own       the launcher is this program's to start; early.over,
 *                        it is there and early.pid has its number; early.end
 *                        says its end (launch.sh)
 *   /dev/early.logo      the logo is there or its splash (splash.init)
 *   /dev/early.pic       the logo is in the frame buffer (the launcher)
 * and the launcher's own /dev/early.shown: its home is on the panel. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/random.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include DEVICE_H
#include "gate.h"
#include "hot.h"
#include "zytheme.h"

#define HOLD_MS 3000
#define CARD "/mnt/SDCARD"
#define USERDATA CARD "/.userdata/" DEV
#define ZYPEROS CARD "/ZyperOS"
#define SEED "/usr/share/zyperos/card/ZyperOS"
#define LAUNCHER SEED "/zyperos.elf"
#define LIBRARY CARD "/.userdata/shared/.zyperos/library.db"
#define SHOWN "/dev/early.shown"
#define GATE "/dev/early.gate"
#define SHADERS "/dev/mc"        /* where the driver keeps the launcher's shaders */
#define READERS 4

/* What both processes know of each other, in memory they share. The mounts:
 * the child takes them before its first one; process 1 takes them when it has
 * waited long enough, and then the child leaves. While the child mounts,
 * process 1 waits for the end, well or not: so init's scripts never run
 * beside a mount, and the files in /dev are the whole truth when they begin.
 * The way: what this start is, asked before anything is drawn, and PLAIN too
 * when the card itself says no. */
enum { NOBODY, CHILD_MOUNTS, INIT_MOUNTS, MOUNTED };
enum { ASKING, FAST, PLAIN };
static struct { int mounts, way, card_no; } *both;

static char root_dev[32];       /* the partition this start runs from */
static char data_dev[32];
static unsigned root_part;      /* its number; 0: the root is not on the card */
static int kmsg = -1;

static int is_way(int w) { return __atomic_load_n(&both->way, __ATOMIC_ACQUIRE) == w; }
static void set_way(int w) { __atomic_store_n(&both->way, w, __ATOMIC_RELEASE); }
/* The answer, unless process 1 gave up waiting for it (main) */
static void answer(int w)
{
	int n = ASKING;

	__atomic_compare_exchange_n(&both->way, &n, w, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
static int mounts_are(int m) { return __atomic_load_n(&both->mounts, __ATOMIC_ACQUIRE) == m; }
static void mounts_end(void) { __atomic_store_n(&both->mounts, MOUNTED, __ATOMIC_RELEASE); }
static int mounts_take(int who)
{
	int n = NOBODY;

	return __atomic_compare_exchange_n(&both->mounts, &n, who, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

static long now_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_BOOTTIME, &t);
	return t.tv_sec * 1000000L + t.tv_nsec / 1000;
}

/* A line for the kernel's log, whole in one write */
static void say(const char *f, ...)
{
	char b[200];
	va_list a;
	int n = snprintf(b, sizeof b, "zystart: %ld ", now_us() / 1000);

	va_start(a, f);
	n += vsnprintf(b + n, sizeof b - (size_t)n, f, a);
	va_end(a);
	if (n > (int)sizeof b - 1) n = sizeof b - 1;
	if (kmsg >= 0 && write(kmsg, b, (size_t)n) < 0) { }
}

/* The sum each record in the room has of itself */
static uint32_t sum_of(const void *from, size_t n)
{
	const uint8_t *b = from;
	uint32_t s = 2166136261u;

	for (size_t i = 0; i < n; i++) s = (s ^ b[i]) * 16777619u;
	return s;
}

#include "picture.h"

static int there(const char *f) { return !access(f, F_OK); }
static int home_shown(void) { return there(SHOWN); }

static int put(const char *f, const char *w)
{
	int fd = open(f, O_WRONLY | O_CREAT | O_CLOEXEC, 0644), r;

	if (fd < 0) return -1;
	r = write(fd, w, strlen(w)) < 0 ? -1 : 0;
	close(fd);
	return r;
}

/* The card first for this thread and what it starts: 0 the most urgent of
 * the real-time class, 7 the least */
static void card_class(int level) { syscall(SYS_ioprio_set, 1, 0, 1 << 13 | level); }

/* A file into the page cache */
static void eat(const char *f)
{
	char b[65536];
	int fd = open(f, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return;
	while (read(fd, b, sizeof b) > 0) { }
	close(fd);
}

static int thread(pthread_t *t, void *(*f)(void *))
{
	pthread_t own;
	int r = !pthread_create(t ? t : &own, NULL, f, NULL);

	if (r && !t) pthread_detach(own);
	return r;
}

/* ---- the programs' files, by every core (hot.h) ---- */

static pthread_t reader[READERS];
static pthread_mutex_t hot_lock = PTHREAD_MUTEX_INITIALIZER;
static int hot_run, hot_block, small_done;
static int hot_fd[HOT_FILES];   /* 0: not open yet; -1: not there */
static long hot_bytes;

/* The next piece for whichever reader is free */
static int hot_next(int *fd, off_t *at)
{
	int r = 0;

	pthread_mutex_lock(&hot_lock);
	while (hot_run < hot.runs && hot_run < HOT_RUNS) {
		const int f = hot.run[hot_run].file;

		if (f >= HOT_FILES) break;
		if (!hot_fd[f]) {
			char name[sizeof hot.file[0]];

			for (size_t i = 0; i < sizeof name; i++) name[i] = hot.file[f][i];
			name[sizeof name - 1] = 0;
			hot_fd[f] = open(name, O_RDONLY | O_CLOEXEC);
			if (hot_fd[f] < 0) say("no %s", name);
		}
		if (hot_fd[f] < 0 || hot_block >= hot.run[hot_run].blocks) {
			hot_run++;
			hot_block = 0;
			continue;
		}
		*fd = hot_fd[f];
		*at = (off_t)(hot.run[hot_run].at + hot_block++) * HOT_BLOCK;
		r = 1;
		break;
	}
	pthread_mutex_unlock(&hot_lock);
	return r;
}

/* The small files have the card for themselves once the launcher's own are
 * in: beside the graphics' large ones each waited 5 to 10 ms for those under
 * way. 0.3 s at most */
static void small_wait(void)
{
	const long t0 = now_us();

	while (!__atomic_load_n(&small_done, __ATOMIC_ACQUIRE) && now_us() - t0 < 300000) usleep(500);
}

static void *hot_read(void *u)
{
	char *b = malloc(HOT_BLOCK);
	off_t at;
	int fd;

	(void)u;
	card_class(4);
	while (b) {
		ssize_t n;

		if (__atomic_load_n(&hot_run, __ATOMIC_RELAXED) >= hot.first) small_wait();
		if (!hot_next(&fd, &at)) break;
		if ((n = pread(fd, b, HOT_BLOCK, at)) > 0) __atomic_fetch_add(&hot_bytes, n, __ATOMIC_RELAXED);
	}
	free(b);
	return NULL;
}

/* ---- the room behind the image (startword.h) ---- */

static int room_open(int flags) { return open(root_dev, flags | O_CLOEXEC | O_DIRECT); }

/* What the first home is drawn from before the card is there: the image's own
 * faces, its record, then the icons it names and the first one's large pose
 * out of the store in use */
static void *home_read(void *u)
{
	static char b[HOME_SIZE];
	static union { struct { struct room_icons h; struct room_icon it[ICONS_MOST]; } p; char b[4096]; } a[2];
	struct room_home home;
	int fd, k = -1;
	long all = 0;

	(void)u;
	card_class(0);
	eat(SEED "/menu.ttf");
	eat(SEED "/title.ttf");
	if ((fd = open(root_dev, O_RDONLY | O_CLOEXEC)) < 0) return NULL;
	if (pread(fd, b, sizeof b, ROOM_AT(ROOM_HOME)) != (ssize_t)sizeof b) goto out;
	memcpy(&home, b, sizeof home);
	if (home.magic != HOME_MAGIC) goto out;
	for (int n = 0; n < 2; n++)
		if (pread(fd, &a[n], sizeof a[n], ROOM_AT(ROOM_ICONS(n))) == (ssize_t)sizeof a[n] && a[n].p.h.magic == ICONS_MAGIC &&
		    a[n].p.h.n <= ICONS_MOST && (k < 0 || a[n].p.h.turn > a[k].p.h.turn)) k = n;
	/* The ninth: the first one's pose */
	for (int n = 0; k >= 0 && n < 9; n++)
		for (uint32_t i = 0; i < a[k].p.h.n; i++) {
			const struct room_icon *it = &a[k].p.it[i];
			off_t at = ROOM_AT(ROOM_ICONS(k)) + (n < 8 ? it->at : it->pose);
			long left = n < 8 ? (long)it->words * 4 : (long)it->cell * it->cell * 4;

			if (it->id != home.icons[n % 8]) continue;
			while (left > 0 && left < 2000000) {
				ssize_t g = pread(fd, b, left < (long)sizeof b ? (size_t)left : sizeof b, at);

				if (g <= 0) break;
				at += g;
				left -= g;
				all += g;
			}
			break;
		}
out:
	close(fd);
	say("the first home's pixels are read, %ld KB", all / 1024);
	return NULL;
}

/* The pages of the library's database that a start reads, some sixty all
 * over it: learned once from a start that had none, and again when the file
 * has another size. Only read ahead: a list that is wrong costs time alone. */
#define PAGES_MAGIC 0x3150595au  /* "ZYP1" */
#define PAGES_MOST 1000
static union {
	struct { uint32_t magic, pages, n, sum; struct { uint16_t at, n; } run[PAGES_MOST]; } p;
	char b[4096];
} pages __attribute__((aligned(4096)));
static int pages_known;

static void pages_read(void)
{
	struct stat st;
	char b[65536];
	long k = 0;
	int room = room_open(O_RDONLY), fd = open(LIBRARY, O_RDONLY | O_CLOEXEC);

	if (room >= 0 && fd >= 0 && !fstat(fd, &st) && pread(room, &pages, sizeof pages, ROOM_AT(ROOM_PAGES)) == (ssize_t)sizeof pages &&
	    pages.p.magic == PAGES_MAGIC && pages.p.n <= PAGES_MOST && pages.p.sum == sum_of(pages.p.run, pages.p.n * sizeof pages.p.run[0]) &&
	    pages.p.pages == (uint32_t)((st.st_size + 4095) / 4096)) {
		pages_known = 1;
		for (uint32_t i = 0; i < pages.p.n; i++)
			for (int p = pages.p.run[i].at, e = p + pages.p.run[i].n; p < e; p += 16) {
				ssize_t g = pread(fd, b, (size_t)(e - p < 16 ? e - p : 16) * 4096, (off_t)p * 4096);

				if (g > 0) k += g;
			}
		say("%ld KB of the library's pages, %u runs", k / 1024, pages.p.n);
	}
	if (fd >= 0) close(fd);
	if (room >= 0) close(room);
}

/* After the home: nothing here waits for it, and a write holds the card */
static void pages_learn(void)
{
	struct stat st;
	unsigned char *in = NULL;
	void *m = MAP_FAILED;
	long all = 0;
	int fd = open(LIBRARY, O_RDONLY | O_CLOEXEC), a = -1, room;

	if (pages_known || fd < 0 || fstat(fd, &st) || !(all = (st.st_size + 4095) / 4096) || all > 60000) goto out;
	m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_SHARED, fd, 0);
	in = calloc(1, (size_t)all + 1);
	if (m == MAP_FAILED || !in || mincore(m, (size_t)st.st_size, in)) goto out;
	memset(&pages, 0, sizeof pages);
	for (int i = 0; i <= all && pages.p.n < PAGES_MOST; i++) {
		const int is_in = i < all && (in[i] & 1);

		if (is_in && a < 0) a = i;
		if (is_in || a < 0) continue;
		pages.p.run[pages.p.n].at = (uint16_t)a;
		pages.p.run[pages.p.n++].n = (uint16_t)(i - a);
		a = -1;
	}
	pages.p.magic = PAGES_MAGIC;
	pages.p.pages = (uint32_t)all;
	pages.p.sum = sum_of(pages.p.run, pages.p.n * sizeof pages.p.run[0]);
	if ((room = room_open(O_WRONLY | O_DSYNC)) >= 0) {
		say("%u runs of the library's pages are %skept", pages.p.n,
		    pwrite(room, &pages, sizeof pages, ROOM_AT(ROOM_PAGES)) == (ssize_t)sizeof pages ? "" : "NOT ");
		close(room);
	}
out:
	if (m != MAP_FAILED) munmap(m, (size_t)st.st_size);
	free(in);
	if (fd >= 0) close(fd);
}

/* The launcher's shaders, which the graphics' driver makes on this chip and
 * keeps in a folder: put back before it asks for the first, and kept once a
 * start has made them. Each file as its name, its size and its pages that
 * are not empty (the driver's index is 2 MB with some keys in it). An
 * update's image has another driver or none of these: startword.h's
 * room_take lets them go with the rest. */
#define SHADERS_MAGIC 0x3147595au   /* "ZYG1" */
#define SHADERS_ROOM ((size_t)(ROOM_SHADERS_END - ROOM_SHADERS) * 4096)
struct shaders { uint32_t magic, sum, bytes, files; };
struct shader { char name[120]; uint32_t size, pages; };
static int shaders_known;

static void dirs_for(char *path)
{
	for (char *s = path + 1; (s = strchr(s, '/')); s++) {
		*s = 0;
		mkdir(path, 0755);
		*s = '/';
	}
}

static int shaders_back(const char *b, size_t n)
{
	size_t at = sizeof(struct shaders);
	int files = 0;

	while (at + sizeof(struct shader) <= n) {
		struct shader s;
		char p[200];
		int fd;

		memcpy(&s, b + at, sizeof s);
		at += sizeof s;
		if (s.pages > (n - at) / 4100 || !memchr(s.name, 0, sizeof s.name) || strstr(s.name, "..")) break;
		snprintf(p, sizeof p, SHADERS "/%s", s.name);
		dirs_for(p);
		fd = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
		if (fd >= 0 && ftruncate(fd, s.size)) { }
		for (uint32_t i = 0; i < s.pages; i++, at += 4100) {
			uint32_t page, len;

			memcpy(&page, b + at, 4);
			if (fd < 0 || page >= (s.size + 4095) / 4096) continue;
			len = s.size - page * 4096 < 4096 ? s.size - page * 4096 : 4096;
			if (pwrite(fd, b + at + 4, len, (off_t)page * 4096) < 0) { }
		}
		if (fd >= 0) close(fd);
		files++;
	}
	return files;
}

static void *shaders_read(void *u)
{
	const char *zone = getenv("zyzone");
	struct shaders h;
	char *b = NULL;
	int fd;

	(void)u;
	card_class(0);
	/* The launcher's clock reads it before the library: 40 ms when it is
	 * not there yet */
	if (zone && strcmp(zone, "-") && !strstr(zone, "..")) {
		char z[200];

		snprintf(z, sizeof z, "/usr/share/zoneinfo/%s", zone);
		eat(z);
	}
	mkdir(SHADERS, 0755);
	if ((fd = room_open(O_RDONLY)) < 0) return NULL;
	if (!posix_memalign((void **)&b, 4096, SHADERS_ROOM) && pread(fd, b, 4096, ROOM_AT(ROOM_SHADERS)) == 4096) {
		memcpy(&h, b, sizeof h);
		if (h.magic == SHADERS_MAGIC && h.bytes >= sizeof h && h.bytes <= SHADERS_ROOM &&
		    pread(fd, b, (h.bytes + 4095) & ~4095u, ROOM_AT(ROOM_SHADERS)) >= (ssize_t)h.bytes &&
		    h.sum == sum_of(b + 8, h.bytes - 8)) {
			shaders_known = shaders_back(b, h.bytes);
			say("%d files of the shaders are there", shaders_known);
		}
	}
	free(b);
	close(fd);
	return NULL;
}

/* One folder of the driver's into b, from *at on; the files, or -1 when they
 * do not fit */
static int shaders_pack(const char *dir, char *b, size_t *at)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int files = 0;

	while (d && files >= 0 && (e = readdir(d))) {
		static const char none[4096];
		struct shader s;
		struct stat st;
		char p[200], page[4096];
		size_t head = *at;
		int fd, more;

		if (e->d_name[0] == '.' || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || stat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) {
			more = shaders_pack(p, b, at);
			files = more < 0 ? -1 : files + more;
			continue;
		}
		memset(&s, 0, sizeof s);
		if (snprintf(s.name, sizeof s.name, "%s", p + sizeof SHADERS) >= (int)sizeof s.name || !st.st_size) continue;
		if (*at + sizeof s > SHADERS_ROOM || (fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) {
			files = -1;
			break;
		}
		s.size = (uint32_t)st.st_size;
		*at += sizeof s;
		for (uint32_t i = 0; i < (s.size + 4095) / 4096; i++) {
			memset(page, 0, sizeof page);
			if (pread(fd, page, sizeof page, (off_t)i * 4096) <= 0 || !memcmp(page, none, sizeof page)) continue;
			if (*at + 4100 > SHADERS_ROOM) {
				files = -1;
				break;
			}
			memcpy(b + *at, &i, 4);
			memcpy(b + *at + 4, page, sizeof page);
			*at += 4100;
			s.pages++;
		}
		close(fd);
		if (files < 0) break;
		memcpy(b + head, &s, sizeof s);
		files++;
	}
	if (d) closedir(d);
	return files;
}

/* Written when there are more than were put back. The head goes last and on
 * its own, so half a record has none */
static void shaders_keep(void)
{
	struct shaders h = { SHADERS_MAGIC, 0, 0, 0 };
	char *b = NULL;
	size_t at = sizeof h, all;
	int n, fd;

	if (posix_memalign((void **)&b, 4096, SHADERS_ROOM)) return;
	memset(b, 0, SHADERS_ROOM);
	n = shaders_pack(SHADERS, b, &at);
	if (n > shaders_known && (fd = room_open(O_WRONLY | O_DSYNC)) >= 0) {
		h.bytes = (uint32_t)at;
		h.files = (uint32_t)n;
		memcpy(b, &h, sizeof h);
		h.sum = sum_of(b + 8, at - 8);
		memcpy(b, &h, sizeof h);
		all = (at + 4095) & ~(size_t)4095;
		if ((all == 4096 || pwrite(fd, b + 4096, all - 4096, ROOM_AT(ROOM_SHADERS) + 4096) == (ssize_t)(all - 4096)) &&
		    pwrite(fd, b, 4096, ROOM_AT(ROOM_SHADERS)) == 4096) shaders_known = n;
		say("%d files of the shaders are %skept, %zu KB", n, shaders_known == n ? "" : "NOT ", at / 1024);
		close(fd);
	}
	free(b);
}

/* The word stays as long as homes come: nothing is written then. No home
 * after 2.5 s takes it back, and so does a launcher that ends before one. How
 * often goes with it, and whether the home came after all (startword.h). A
 * start that dies before this is seen by the next one in the power chip
 * (gate.h). ended: the launcher is gone, so no home of it comes any more */
static pthread_mutex_t word_one = PTHREAD_MUTEX_INITIALIZER;
static int word_done, word_was, word_ended;
static void word_back(int ended)
{
	static union { struct word w; char b[4096]; } k __attribute__((aligned(4096)));
	int fd;

	/* Whoever comes second waits for the first one's write: the child may
	 * end right after */
	pthread_mutex_lock(&word_one);
	word_ended |= ended;
	if (!word_done && (fd = room_open(O_RDWR | O_DSYNC)) >= 0) {
		if (pread(fd, &k, sizeof k, (off_t)WORD_AT) != (ssize_t)sizeof k) memset(&k, 0, sizeof k);
		word_taken(&k.w);
		say("%s: the next start is %s", home_shown() ? "the launcher ended by itself" : "no home in time",
		    pwrite(fd, &k, sizeof k, (off_t)WORD_AT) == (ssize_t)sizeof k ? "a plain one" : "NOT TOLD");
		close(fd);
		word_done = word_was = 1;
	}
	pthread_mutex_unlock(&word_one);
}

/* The home came after that: only late, which counts for less. The launcher's
 * end after it is news again, whoever wrote the word last */
static void word_late(void)
{
	static union { struct word w; char b[4096]; } k __attribute__((aligned(4096)));
	int fd;

	pthread_mutex_lock(&word_one);
	if (!word_ended && (fd = room_open(O_RDWR | O_DSYNC)) >= 0) {
		if (pread(fd, &k, sizeof k, (off_t)WORD_AT) == (ssize_t)sizeof k && word_came(&k.w))
			say("the home came late%s", pwrite(fd, &k, sizeof k, (off_t)WORD_AT) == (ssize_t)sizeof k ? "" : ": NOT kept");
		close(fd);
		word_done = 0;
	}
	pthread_mutex_unlock(&word_one);
}

/* The word was taken back in this start before its home came */
static int word_is_late(void)
{
	int was;

	pthread_mutex_lock(&word_one);
	was = word_was;
	pthread_mutex_unlock(&word_one);
	return was;
}

static void *word_watch(void *u)
{
	(void)u;
	for (int i = 0; i < 500 && !home_shown() && !is_way(PLAIN); i++) usleep(5000);
	if (is_way(PLAIN) || home_shown()) return NULL;
	word_back(0);
	while (!is_way(PLAIN) && !home_shown()) usleep(20000);
	if (!is_way(PLAIN)) word_late();
	return NULL;
}

/* ---- the card ---- */

/* The kernel's random numbers need the seed that the last start kept, and
 * the graphics' driver waits for them: given now, and written new when the
 * home is there (seed_new). seedrng does both at once, and its flush stops
 * every read of the card for 0.1 s. A power cut between the two gives the
 * next start the same seed: the clock goes in before it, so no two starts
 * have the same numbers. */
#define SEEDS CARD "/.plastron/seedrng"
static void seed_use(void)
{
	struct { struct rand_pool_info i; unsigned char b[512]; } p;
	struct timespec t[2];
	int fd = open(SEEDS "/seed.credit", O_RDONLY | O_CLOEXEC);
	ssize_t k = fd >= 0 ? read(fd, p.b, sizeof p.b) : 0;

	if (fd >= 0) close(fd);
	if (k < 32) {
		say("no seed");
		return;
	}
	clock_gettime(CLOCK_REALTIME, &t[0]);
	clock_gettime(CLOCK_MONOTONIC_RAW, &t[1]);
	if ((fd = open("/dev/urandom", O_RDWR | O_CLOEXEC)) < 0) return;
	if (write(fd, t, sizeof t) < 0) { }
	p.i.entropy_count = 256;
	p.i.buf_size = (int)k;
	memmove((char *)p.i.buf, p.b, (size_t)k);
	if (ioctl(fd, RNDADDENTROPY, &p.i)) say("the seed was not taken: %s", strerror(errno));
	close(fd);
}

static void seed_new(void)
{
	pid_t c = fork();

	if (c) return;
	c = open("/dev/null", O_RDWR);
	dup2(c, 1);
	dup2(c, 2);
	mkdir(SEEDS, 0755);
	execl("/bin/busybox", "seedrng", "-d", SEEDS, (char *)NULL);
	_exit(127);
}

/* One turn of the log a power-on, here or in launch.sh: before the launcher
 * opens it */
static void log_turn(void)
{
	rename(USERDATA "/logs/zyperos.log", USERDATA "/logs/zyperos.log.prev");
	close(open(USERDATA "/logs/zyperos.log", O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
	put("/dev/early.turn", "");
}

/* What the library's scan opens beside the databases: the collections' lists
 * (files), and which folders there are, `deep` levels down */
static void walk(const char *dir, int deep, int files)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	struct stat st;
	char p[900];

	while (d && (e = readdir(d))) {
		if (e->d_name[0] == '.' || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
		if (files) eat(p);
		else if (deep && !stat(p, &st) && S_ISDIR(st.st_mode)) walk(p, deep - 1, 0);
	}
	if (d) closedir(d);
}

static void *walks(void *u)
{
	(void)u;
	walk(CARD "/Collections", 0, 1);
	walk(CARD "/Screenshots", 1, 0);
	walk(CARD "/Music", 2, 0);
	walk(CARD "/Audiobooks", 2, 0);
	walk(CARD "/Videos", 1, 0);
	return NULL;
}

/* No: the launcher, which waits at the gate and has touched nothing, is
 * ended (early), and the start goes on as a plain one */
static void card_no(const char *why)
{
	say("the card: %s", why);
	__atomic_store_n(&both->card_no, 1, __ATOMIC_RELEASE);
	set_way(PLAIN);
}

static void card_work(void)
{
	/* What the home looks at in its first pass: found, or known not to be
	 * there */
	static const char *const first[] = {
		ZYPEROS "/.last", CARD "/.last", USERDATA "/zyperos.db", USERDATA "/home-last", ZYPEROS "/menu.ttf",
		ZYPEROS "/title.ttf", USERDATA "/home-stills", ZYPEROS "/systems.cfg", USERDATA "/saved-library",
	}, *const then[] = {
		USERDATA "/update/status", USERDATA "/update/update_channel", USERDATA "/update/drive-refused", USERDATA "/update/result",
		USERDATA "/update/latest.txt", USERDATA "/update/latest-system.txt", ZYPEROS "/VERSION", CARD "/ZyperOS.prev/VERSION",
		ZYPEROS "/.input_debug",
	};
	const char *no;
	struct dirent *e;
	char b[512];
	ssize_t n;
	DIR *d;
	int fd;

	card_class(0);
	put("/sys/block/" CARD_DISK "/queue/read_ahead_kb", "256");
	/* Clean, or gate_before had said no; the repair is datapart's */
	if (mount(data_dev, CARD, "exfat", MS_NOATIME, "")) {
		card_no(strerror(errno));
		return;
	}
	close(open("/dev/early.card", O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
	say("the card is there");
	if ((no = gate_card(CARD, SEED, DEV))) {
		card_no(no);
		return;
	}
	log_turn();
	/* The start before left its marker (crashlog): the launcher removes it
	 * at the home, and crashlog runs after that now */
	if ((fd = open(CARD "/.plastron/starting.txt", O_RDONLY | O_CLOEXEC)) >= 0) {
		n = read(fd, b, sizeof b - 1);
		close(fd);
		b[n > 0 ? n : 0] = 0;
		put("/dev/early.starting", b);
	}
	put("/dev/early.seed", "");
	mounts_end();           /* after the answer: early() looks at it once this is said */
	seed_use();
	fd = open(GATE, O_RDWR | O_CLOEXEC);    /* held open until this process ends: the gate stays open */
	say("the gate is open");
	for (size_t i = 0; i < sizeof first / sizeof *first; i++) eat(first[i]);
	pages_read();
	say("the databases are read");
	__atomic_store_n(&small_done, 1, __ATOMIC_RELEASE);     /* the graphics' files go on */
	thread(NULL, walks);
	for (size_t i = 0; i < sizeof then / sizeof *then; i++) eat(then[i]);
	if ((d = opendir(ZYPEROS "/system-icons"))) {
		while ((e = readdir(d)))
			if (strstr(e->d_name, "-still.png")) {
				char p[400];

				snprintf(p, sizeof p, ZYPEROS "/system-icons/%s", e->d_name);
				eat(p);
			}
		closedir(d);
	}
}

static void *card_run(void *u)
{
	(void)u;
	card_work();
	__atomic_store_n(&small_done, 1, __ATOMIC_RELEASE);
	mounts_end();
	return NULL;
}

/* ---- the start ---- */

static int chip_reg(int fd, int reg)
{
	union i2c_smbus_data d;
	struct i2c_smbus_ioctl_data q = { I2C_SMBUS_READ, (uint8_t)reg, I2C_SMBUS_BYTE_DATA, &d };

	return fd >= 0 && !ioctl(fd, I2C_SLAVE_FORCE, CHIP_ADDR) && !ioctl(fd, I2C_SMBUS, &q) ? d.byte : -1;
}

/* The kernel keeps 10 lines in 5 s of each file that writes to its log and
 * drops the rest, until somebody says "on". The launcher does (src/klog.c),
 * so a start whose launcher never came that far lost the very lines that say
 * why. /proc is there while this runs */
static void log_whole(void)
{
	int fd = open("/proc/sys/kernel/printk_devkmsg", O_WRONLY | O_CLOEXEC);

	if (fd < 0) return;
	if (write(fd, "on\n", 3) < 0) { /* ten lines, then */ }
	close(fd);
}

/* All that can be asked before the card's mount (gate.h). /proc is there for
 * the one read only: the mounts are made when the start is a fast one, or by
 * init */
static void ask(void)
{
	static char line[2048];
	struct before q = { -1, root_part, NULL, -1, -1, -1 };
	const char *no = "the root is not the card's";
	int fd;

	if (!mount("proc", "/proc", "proc", 0, "")) {
		if ((fd = open("/proc/cmdline", O_RDONLY | O_CLOEXEC)) >= 0) {
			if (read(fd, line, sizeof line - 1) > 0) q.line = line;
			close(fd);
		}
		log_whole();
		umount("/proc");
	}
	if (root_part) {
		q.root = open(root_dev, O_RDONLY | O_CLOEXEC);
		q.data = open(data_dev, O_RDONLY | O_CLOEXEC);
		/* One block each, not the 128 KB after it */
		posix_fadvise(q.root, 0, 0, POSIX_FADV_RANDOM);
		posix_fadvise(q.data, 0, 0, POSIX_FADV_RANDOM);
		fd = open(CHIP_BUS, O_RDWR | O_CLOEXEC);
		q.on = chip_reg(fd, CHIP_ON);
		q.off = chip_reg(fd, CHIP_OFF);
		if (fd >= 0) close(fd);
		no = gate_before(&q);
		if (q.root >= 0) close(q.root);
		if (q.data >= 0) close(q.data);
	}
	say("on 0x%02x, off 0x%02x: %s%s", q.on & 0xff, q.off & 0xff, no ? "a plain start, " : "a fast start", no ? no : "");
	answer(no ? PLAIN : FAST);
	if (!no && is_way(PLAIN)) say("too late: a plain start");
}

/* What inittab's lines mount, the same way (etc/fstab) */
static void mounts(void)
{
	int bad = 0;

	mkdir("/dev/pts", 0755);
	mkdir("/dev/shm", 01777);
	bad |= mount("proc", "/proc", "proc", 0, "");
	bad |= mount("sysfs", "/sys", "sysfs", 0, "");
	bad |= mount("devpts", "/dev/pts", "devpts", 0, "gid=5,mode=620,ptmxmode=0666");
	bad |= mount("tmpfs", "/dev/shm", "tmpfs", 0, "mode=1777");
	bad |= mount("tmpfs", "/tmp", "tmpfs", 0, "mode=1777");
	bad |= mount("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755");
	/* Left to init: its own go over these, which have nothing in them yet */
	if (bad) say("a mount failed: %s", strerror(errno));
	else close(open("/dev/early.mounts", O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
}

/* The launcher's words, as launch.sh and the handheld's device.sh give them
 * (tools/zystart-check.sh compares), and the start's own */
static const char *const words[][2] = {
	{ "PATH", "/sbin:/usr/sbin:/bin:/usr/bin" },
	{ "SHELL", "/bin/sh" },
	{ "USER", "root" },
	{ "SDCARD", CARD },
	{ "USERDATA_PATH", USERDATA },
	{ "BIOS_PATH", CARD "/Bios" },
	{ "ROMS_PATH", CARD "/Roms" },
	{ "SAVES_PATH", CARD "/Saves" },
	{ "CORES_PATH", ZYPEROS "/cores" },
	{ "SHARED_USERDATA_PATH", CARD "/.userdata/shared" },
	{ "LOGS_PATH", USERDATA "/logs" },
	{ "HOME", USERDATA },
	{ "ZYPEROS_DIATOM_SOCKET", "/tmp/diatom.sock" },
	{ "MESA_SHADER_CACHE_DIR", SHADERS },
	{ "ZYPEROS_GATE", GATE },
	{ "ZYPEROS_GATE_CWD", ZYPEROS },
	{ "ZYPEROS_GATE_LOG", USERDATA "/logs/zyperos.log" },
	{ "ZYPEROS_VIDTHREAD", "1" },
};

static void words_set(void)
{
	const char *z = getenv("zyzone");

	for (size_t i = 0; i < sizeof words / sizeof *words; i++) setenv(words[i][0], words[i][1], 1);
	for (size_t i = 0; i < sizeof dev_words / sizeof *dev_words; i++) setenv(dev_words[i][0], dev_words[i][1], 1);
	if (z && strcmp(z, "-")) setenv("TZ", z, 1);
}

static pid_t launcher_start(void)
{
	pid_t c = fork();
	int fd;

	if (c) return c;
	if ((fd = open("/dev/early.log", O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
		dup2(fd, 1);
		dup2(fd, 2);
		if (fd > 2) close(fd);
	}
	if ((fd = open("/dev/null", O_RDONLY)) >= 0) {
		dup2(fd, 0);
		if (fd > 2) close(fd);
	}
	execl(LAUNCHER, LAUNCHER, (char *)NULL);
	_exit(127);
}

static void launcher_wait(pid_t l)
{
	int st;

	while (waitpid(l, &st, 0) < 0 && errno == EINTR) { }
}

/* Whether it ends within ms, or before the home when that is waited for.
 * Looked at often: launch.sh waits for a launcher that has ended */
static int launcher_ends(pid_t l, int ms, int until_home)
{
	int st;

	for (; ms > 0 && !(until_home && home_shown()); ms -= 5) {
		if (waitpid(l, &st, WNOHANG)) return 1;
		usleep(5000);
	}
	return 0;
}

/* Every trace of the launcher gone, so launch.sh starts one as ever */
static void launcher_undo(pid_t l, pthread_t card)
{
	static const char *const f[] = { "/dev/early.pid", "/dev/early.log", GATE, "/dev/early.end" };

	kill(l, SIGKILL);
	launcher_wait(l);
	pthread_join(card, NULL);
	for (size_t i = 0; i < sizeof f / sizeof *f; i++) unlink(f[i]);
	rmdir("/dev/early.over");
	rmdir("/dev/early.own");
	say("the launcher is ended: a plain start");
}

/* What launch.sh does next because the player asked for it: such an end is no
 * failed start. launch.sh takes these away once it knows of the end */
static int end_asked(void)
{
	return there("/tmp/zyperos_poweroff") || there("/tmp/zyperos_reboot") || there("/tmp/zyperos_port") ||
	       there("/tmp/zyperos_usbdrive") || there("/tmp/zyperos_restart");
}

/* The launcher from its first card read to its end */
static void launcher_rest(pid_t l)
{
	int over = 0;

	/* However late the home is: what follows asks for it */
	while (!over && !home_shown()) over = launcher_ends(l, HOLD_MS, 1);
	/* This child ends with it, and its word_watch too. A home that came
	 * right before that end is a home: asked below */
	if (over && !home_shown()) {
		word_back(1);
		return;
	}
	/* What the next start wants, once this one's home is there: the card is
	 * the player's from here on, so each only when there is something new.
	 * Nothing waits for them */
	if (!over) {
		seed_new();
		pages_learn();
		if (!(over = launcher_ends(l, 10000, 0))) shaders_keep();
	}
	/* Ended on its way into a game, or soon after a late home, and nobody
	 * asked for that */
	if (over && (there("/dev/early.game") || word_is_late()) && !end_asked()) word_back(1);
	if (!over) launcher_wait(l);
}

/* The child: a fast start, up to its launcher's end */
static int early(void)
{
	pthread_t card;
	pid_t l;
	char num[24];
	int fd, st;

	ask();
	if (is_way(PLAIN)) return 1;
	thread(NULL, home_read);
	for (int i = 0; i < READERS; i++) thread(&reader[i], hot_read);
	card_class(0);
	if (!mounts_take(CHILD_MOUNTS)) {
		say("too late: init has begun");
		return 1;
	}
	if (mkdir("/dev/early.own", 0755)) {
		mounts_end();
		return 1;
	}
	thread(NULL, word_watch);
	mounts();
	mkfifo(GATE, 0600);
	mkfifo("/dev/early.end", 0600);
	if (!thread(&card, card_run)) {
		rmdir("/dev/early.own");
		card_no("no thread for it");
		mounts_end();
		return 1;
	}
	thread(NULL, shaders_read);
	words_set();
	l = launcher_start();
	say("the launcher begins");
	/* Its number first, then the word that it is here; launch.sh gave up
	 * waiting for that one: this one goes again */
	snprintf(num, sizeof num, "%d\n", (int)l);
	put("/dev/early.pid", num);
	if (l < 0 || mkdir("/dev/early.over", 0755)) {
		if (l > 0) kill(l, SIGKILL);
		return 1;
	}
	/* The card's answer comes before the gate opens, so the launcher is
	 * still outside when it is no */
	while (!__atomic_load_n(&both->card_no, __ATOMIC_ACQUIRE) && !mounts_are(MOUNTED) && waitpid(l, &st, WNOHANG) == 0) usleep(500);
	if (__atomic_load_n(&both->card_no, __ATOMIC_ACQUIRE)) {
		launcher_undo(l, card);
		return 1;
	}
	for (int i = 0; i < READERS; i++) pthread_join(reader[i], NULL);
	say("%ld KB of the programs' files are read", hot_bytes / 1024);
	launcher_rest(l);
	if ((fd = open("/dev/early.end", O_WRONLY | O_NONBLOCK)) >= 0) {
		if (write(fd, "1\n", 2) < 0) { }
		close(fd);
	}
	return 0;
}

/* The logo at rest until the home is over it. A start that turns plain and
 * one with no home after HOLD_MS get the splash: it moves, and it says what
 * a repair or an update is doing. Not over the last home, drawn while the
 * graphics are still on their way: the launcher's own stands there, and
 * launch.sh ends one that is stuck.
 * The launcher ends a splash it knows of (early.splash), with its first
 * picture and once more after early.shown is made. early.splash is made here
 * before the last look at early.shown, so one of the two sees the other's */
static void logo(void)
{
	const char *t = getenv("zytheme"), *z = getenv("zyzone");
	time_t now = time(NULL);
	struct tm tm;
	uint32_t *pic;
	int w = 0, h = 0, n;

	while (is_way(ASKING)) usleep(200);
	if (is_way(PLAIN)) _exit(0);
	mkdir("/dev/early.logo", 0755);
	if (!thread(NULL, color_run)) color_done = 1;
	if (z && strcmp(z, "-")) setenv("TZ", z, 1);
	n = localtime_r(&now, &tm) ? tm.tm_hour * 60 + tm.tm_min : -1;
	pic = pic_read(splash_zytheme_light(t, n) ? "/usr/lib/zyperos/logo-light.pic" : "/usr/lib/zyperos/logo-dark.pic", &w, &h);
	if (pic && !pic_show(pic, w, h)) {
		for (n = 0; n < (there("/dev/early.drawn") ? 130000 : HOLD_MS) / 5 && !is_way(PLAIN) && !home_shown(); n++) usleep(5000);
		if (home_shown()) {
			usleep(300000);
			_exit(0);
		}
	}
	put("/dev/early.splash", "");
	if (home_shown() || (there("/dev/early.drawn") && !is_way(PLAIN))) _exit(0);
	execl("/usr/lib/zyperos/splash", "/usr/lib/zyperos/splash", (char *)NULL);
	_exit(127);
}

static int init(char **argv)
{
	argv[0] = "init";
	execv("/bin/busybox", argv);
	return 127;             /* no init: the kernel says so and starts again */
}

/* The partitions, from the root's own number: its slot and the games' */
static void root_find(void)
{
	struct stat st;

	if (stat("/", &st) || major(st.st_dev) != CARD_MAJOR) return;
	root_part = minor(st.st_dev);
	snprintf(root_dev, sizeof root_dev, "/dev/" CARD_PART "%u", root_part);
	snprintf(data_dev, sizeof data_dev, "/dev/" CARD_PART "%d", GAMES_PART);
}

int main(int argc, char **argv)
{
	const long t0 = now_us();
	pid_t child, l;
	int st;

	(void)argc;
	/* Not the kernel's: poweroff, reboot and init's other names */
	if (getpid() != 1) return init(argv);
	both = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (both == MAP_FAILED) return init(argv);
	/* No console here: it would be file 0, which a child closes */
	kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	if (kmsg >= 0 && kmsg < 10) {
		st = fcntl(kmsg, F_DUPFD_CLOEXEC, 10);
		close(kmsg);
		kmsg = st;
	}
	root_find();
	if (!(l = fork())) {
		st = open("/dev/null", O_RDWR);
		dup2(st, 0);
		dup2(st, 1);
		dup2(st, 2);
		setsid();
		if (nice(5) < 0) { }
		card_class(0);
		logo();
	}
	if (l < 0) return init(argv);
	if (!(child = fork())) {
		setsid();
		_exit(early());
	}
	if (child < 0) set_way(PLAIN);
	/* The home, or the child's end (a plain start's comes at once, and one
	 * that the card refused has its launcher ended by then), or the time,
	 * unless it mounts just now */
	while (child > 0 && !home_shown()) {
		if (waitpid(child, &st, WNOHANG) == child) {
			set_way(PLAIN);
			break;
		}
		if (now_us() - t0 >= HOLD_MS * 1000L && (mounts_take(INIT_MOUNTS) || !mounts_are(CHILD_MOUNTS))) {
			/* Init's: the child has not mounted, and leaves */
			if (mounts_are(INIT_MOUNTS)) set_way(PLAIN);
			break;
		}
		usleep(is_way(FAST) ? 5000 : 200);
	}
	say("init begins");
	return init(argv);
}
