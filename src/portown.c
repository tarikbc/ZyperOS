/* SPDX-License-Identifier: GPL-3.0-only */
/* A port's own libraries that cannot load here: src/portown.h */
#include "portown.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "card2io.h"
#include "portinfo.h"

/* How far down a library is one that may give way: "folder/lib/aarch64/x" is
 * two folders below the port's own. Four of PortMaster's 1,131 ports with
 * libraries have some lower, for programs of their own (Java's, Mono's) */
#define DEEP 3
/* ...and how far down one is looked for that must be missing: everywhere. A
 * port with folders below this is one that is not read */
#define DEEPEST 32
/* More of either is a port that is not read: with a part of its libraries
 * unread, one that is there would count as missing */
#define MAX_FILES 512
#define MAX_ENTRIES 20000
#define MAX_NEEDS 96

typedef struct {
	char *path;              /* the file */
	const char *name;        /* its last part: what the loader opens it by */
	bool near;               /* one that may give way (DEEP) */
	bool read;               /* what follows was read from it */
	bool bad;                /* ...or could not be, whole */
	int machine;             /* 64 or 32, OTHER; 0 for no library */
	int bits;                /* the same once it asks for our C library */
	char *soname;            /* DT_SONAME, NULL for none */
	char *needs[MAX_NEEDS];  /* DT_NEEDED */
	int nneeds;
	const char *asks;        /* what nobody has, once it surely cannot load */
} own_lib;
#define OTHER (-1)               /* a program's or library's for another system */

typedef struct {
	own_lib lib[MAX_FILES];
	int n, entries, reads;
	bool whole;              /* every folder of the port, not the first look */
	bool unread;             /* more than are read, or one that could not be */
	bool weston;
} own_port;

static uint64_t rd(const unsigned char *p, int bytes)
{
	uint64_t v = 0;
	int i;

	for (i = bytes - 1; i >= 0; i--) v = v << 8 | p[i];
	return v;
}

static bool at(int fd, void *buf, size_t n, uint64_t off)
{
	return off < (uint64_t)1 << 40 && pread(fd, buf, n, (off_t)off) == (ssize_t)n;
}

/* Where in the file the address `v` is, from the segments that are loaded */
static bool in_file(const unsigned char *ph, int count, size_t one, bool wide, uint64_t v, uint64_t *off)
{
	int i;

	for (i = 0; i < count; i++, ph += one) {
		uint64_t from = wide ? rd(ph + 16, 8) : rd(ph + 8, 4);
		uint64_t size = wide ? rd(ph + 32, 8) : rd(ph + 16, 4);

		if (rd(ph, 4) != 1 || v < from || v - from >= size) continue;    /* PT_LOAD */
		*off = (wide ? rd(ph + 8, 8) : rd(ph + 4, 4)) + (v - from);
		return true;
	}
	return false;
}

/* The name at `off` of the file's names, NULL where there is none */
static char *name_at(int fd, uint64_t str, uint64_t off)
{
	char s[128];
	ssize_t got = off < (uint64_t)1 << 32 ? pread(fd, s, sizeof s, (off_t)(str + off)) : -1;

	return got > 0 && memchr(s, '\0', (size_t)got) ? strdup(s) : NULL;
}

/* What the file asks for and what it calls itself, read as the loader reads
 * it: its segments, its dynamic table, the names. A few KB of its front and of
 * its tables, never the rest of it. OTHER is a computer's, and one that asks
 * for another C library than this system's: Android's (libc.so), which a port
 * loads with a loader of its own */
static void read_lib(own_lib *l)
{
	unsigned char h[64], ph[56 * 32], dyn[16 * 512];
	uint64_t phoff, doff = 0, dsize = 0, strtab = 0, soname = 0, str = 0;
	uint64_t name[MAX_NEEDS];
	size_t one, step, k;
	int count, i, n = 0, bits;
	bool wide, whole, ours = false, other = false;
	/* A pipe with a library's name must not hold the launcher */
	int fd = card2io_open(l->path, O_RDONLY | O_CLOEXEC | O_NONBLOCK, 0);
	ssize_t got;

	l->read = l->bad = true;
	if (fd < 0) return;
#ifdef POSIX_FADV_RANDOM
	posix_fadvise(fd, 0, 0, POSIX_FADV_RANDOM);       /* the card reads no more than is asked for */
#endif
	if ((got = pread(fd, h, sizeof h, 0)) < 0) goto out;
	if (got < 4 || memcmp(h, "\177ELF", 4)) { l->bad = false; goto out; }        /* no library at all */
	if (got < 52) goto out;
	wide = h[4] == 2;
	if (h[5] != 1 || rd(h + 18, 2) != (wide ? 183u : 40u)) {
		l->machine = l->bits = OTHER;
		l->bad = false;
		goto out;
	}
	if (wide && got < 64) goto out;
	l->machine = bits = wide ? 64 : 32;
	phoff = wide ? rd(h + 32, 8) : rd(h + 28, 4);
	one = (size_t)rd(h + (wide ? 54 : 42), 2);
	count = (int)rd(h + (wide ? 56 : 44), 2);
	if (one != (wide ? 56u : 32u) || count < 1 || count > 32 || !at(fd, ph, one * (size_t)count, phoff)) goto out;
	for (i = 0; i < count; i++) {
		const unsigned char *p = ph + one * (size_t)i;

		if (rd(p, 4) != 2) continue;                                      /* PT_DYNAMIC */
		doff = wide ? rd(p + 8, 8) : rd(p + 4, 4);
		dsize = wide ? rd(p + 32, 8) : rd(p + 16, 4);
	}
	if (!dsize) { l->bad = false; goto out; }                                 /* asks for nothing, has no name */
	whole = dsize <= sizeof dyn;
	if (!whole) dsize = sizeof dyn;
	if (!at(fd, dyn, (size_t)dsize, doff)) goto out;
	step = wide ? 16 : 8;
	for (k = 0; k + step <= dsize; k += step) {
		uint64_t tag = rd(dyn + k, (int)step / 2), v = rd(dyn + k + step / 2, (int)step / 2);

		if (!tag) { whole = true; break; }
		if (tag == 5) strtab = v;                                          /* DT_STRTAB */
		if (tag == 14) soname = v;                                         /* DT_SONAME */
		if (tag != 1) continue;                                            /* DT_NEEDED */
		if (n == MAX_NEEDS) goto out;
		name[n++] = v;
	}
	if (!whole || ((n || soname) && !in_file(ph, count, one, wide, strtab, &str))) goto out;
	if (soname && !(l->soname = name_at(fd, str, soname))) goto out;
	for (i = 0; i < n; i++) {
		const char *s = l->needs[i] = name_at(fd, str, name[i]);

		if (!s) goto out;
		l->nneeds = i + 1;
		if (!strcmp(s, "libc.so.6")) ours = true;
		if (!strncmp(s, "libc.so", 7) || !strncmp(s, "libc.musl", 9)) other = true;
	}
	if (ours) l->bits = bits;
	else if (other) l->bits = OTHER;
	l->bad = false;
out:
	close(fd);
}

/* Every library's name in `path` and the folders below it, `near` where one
 * may give way. The first look is at the folders a port's own are in; the
 * whole one at all of them, the hidden ones too, and at a name in any case: a
 * card's exFAT opens "LibBSD.so.0" for "libbsd.so.0". What cannot be looked
 * into may hold what is looked for */
static void walk(own_port *p, const char *path, int deep, bool near)
{
	DIR *d = card2io_opendir(path);
	struct dirent *e;

	if (!d) {
		if (deep || errno != ENOENT) p->unread = true;
		return;
	}
	while (!p->unread) {
		char sub[1024];
		struct stat st;
		bool lib, hidden;

		errno = 0;
		if (!(e = readdir(d))) {
			if (errno) p->unread = true;
			break;
		}
		hidden = e->d_name[0] == '.';
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || (hidden && !p->whole)) continue;
		if (++p->entries > MAX_ENTRIES) { p->unread = true; break; }
		lib = (p->whole ? strcasestr(e->d_name, ".so") : strstr(e->d_name, ".so")) != NULL;
		if (!lib && ((deep == DEEP && !p->whole) || e->d_type == DT_REG)) continue;
		if (snprintf(sub, sizeof sub, "%s/%s", path, e->d_name) >= (int)sizeof sub ||
		    card2io_lstat(sub, &st) != 0) { p->unread = true; break; }
		if (S_ISDIR(st.st_mode)) {
			if (deep < (p->whole ? DEEPEST : DEEP)) walk(p, sub, deep + 1, near && !hidden && deep < DEEP);
			else if (p->whole) p->unread = true;
		} else if (lib) {
			own_lib *l = &p->lib[p->n];

			if (p->n == MAX_FILES || !(l->path = strdup(sub))) { p->unread = true; break; }
			l->name = strrchr(l->path, '/') + 1;
			l->near = near && !hidden;
			p->n++;
		} else if (p->whole && S_ISLNK(st.st_mode) && (card2io_stat(sub, &st) != 0 || !S_ISREG(st.st_mode))) {
			p->unread = true;                /* a link to a folder: not followed */
		}
	}
	closedir(d);
}

static int by_path(const void *a, const void *b)
{
	return strcmp(((const own_lib *)a)->path, ((const own_lib *)b)->path);
}

static void forget(own_port *p)
{
	int i, k;

	for (i = 0; i < p->n; i++) {
		for (k = 0; k < p->lib[i].nneeds; k++) free(p->lib[i].needs[k]);
		free(p->lib[i].soname);
		free(p->lib[i].path);
	}
	memset(p->lib, 0, (size_t)p->n * sizeof *p->lib);
	p->n = p->entries = 0;
}

/* The names of the port's libraries, from its `n` folders of `dir`. False
 * where not all could be seen */
static bool look(own_port *p, const char *dir, char (*folders)[PI_NAME], int n, bool whole)
{
	int i;

	forget(p);
	p->whole = whole;
	for (i = 0; i < n && !p->unread; i++) {
		char folder[1024];

		if (snprintf(folder, sizeof folder, "%s/%s", dir, folders[i]) < (int)sizeof folder) walk(p, folder, 0, true);
		else p->unread = true;
	}
	if (!p->unread) qsort(p->lib, (size_t)p->n, sizeof *p->lib, by_path);
	return !p->unread;
}

/* The system's file of that name, where its loader looks */
static bool system_lib(int bits, const char *name, char *out, size_t n)
{
	static const char *const WIDE[] = { "/lib", "/usr/lib" };
	const char *root = getenv("ZYPEROS_LIBROOT");
	char path[1024];
	struct stat st;
	int i;

	for (i = 0; i < (bits == 64 ? 2 : 1); i++) {
		const char *dir = bits == 64 ? WIDE[i] : "/usr/lib32";

		if (snprintf(path, sizeof path, "%s%s/%s", root ? root : "", dir, name) >= (int)sizeof path) continue;
		if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || !st.st_size) continue;
		return !out || snprintf(out, n, "%s", path) < (int)n;
	}
	return false;
}

/* What Weston brings in the folder it is mounted on: a window system's
 * libraries and OpenGL for it (weston_pkg_0.2's lib_aarch64 and
 * mesa_x11_stub), which are nowhere before the port's script has started it */
static bool window_name(const char *name)
{
	static const char *const HEAD[] = { "libX", "libxcb", "libxkb", "libwayland", "libGL", "libEGL", "libICE", "libSM" };
	size_t i;

	for (i = 0; i < sizeof HEAD / sizeof *HEAD; i++)
		if (!strncmp(name, HEAD[i], strlen(HEAD[i]))) return true;
	return false;
}

/* Whether the loader may take `o` for the library `name` of the width `bits`:
 * by its file's name, or by the name it calls itself, by which the loader
 * knows one that is loaded already. A file that could not be read, or that
 * asks for no C library at all, is one that may */
static bool answers(const own_port *p, const own_lib *o, const char *name, int bits)
{
	if (!(p->whole ? strcasecmp(o->name, name) : strcmp(o->name, name))) return !o->bits || o->bits == bits;
	return o->soname && !strcmp(o->soname, name) && (o->bits ? o->bits : o->machine) == bits;
}

/* The name nobody has that `l` cannot load for, NULL for none. Of the port's,
 * each one that is asked for is read the first time */
static const char *lacks(own_port *p, const own_lib *l)
{
	int i, k;

	for (i = 0; i < l->nneeds; i++) {
		const char *name = l->needs[i], *deeper = NULL;
		bool there = strchr(name, '/') || (p->weston && window_name(name)) || system_lib(l->bits, name, NULL, 0);

		for (k = 0; k < p->n && !there; k++) {
			own_lib *o = &p->lib[k];

			if (!o->read && !strcmp(o->name, name)) {
				read_lib(o);
				p->reads++;
			}
			if (!answers(p, o, name, l->bits)) continue;
			if (o->asks) deeper = o->asks;
			else there = true;
		}
		if (!there) return deeper ? deeper : name;
	}
	return NULL;
}

/* Whether any of the port's that may give way surely cannot load, with a
 * system's of its name. One that cannot load may be what another asks for:
 * round again until nothing changes. Two that ask for each other are not
 * missing */
static bool settle(own_port *p)
{
	bool more = true, any = false;
	int i;

	while (more) {
		int reads = p->reads;

		more = false;
		for (i = 0; i < p->n; i++) {
			own_lib *l = &p->lib[i];

			if (l->bits > 0 && !l->asks && (l->asks = lacks(p, l))) more = true;
		}
		if (p->reads != reads) more = true;
	}
	for (i = 0; i < p->n && !any; i++) {
		const own_lib *l = &p->lib[i];

		any = l->near && l->asks && system_lib(l->bits, l->name, NULL, 0);
	}
	return any;
}

static bool starts_weston(const char *dir, const char *script)
{
	char path[1024], *text;
	bool found = false;
	FILE *f;
	size_t n;

	if (snprintf(path, sizeof path, "%s/%s", dir, script) >= (int)sizeof path ||
	    !(f = card2io_fopen(path, "rb"))) return false;
	if ((text = malloc((256u << 10) + 1))) {
		n = fread(text, 1, 256u << 10, f);
		text[n] = '\0';
		found = strstr(text, "weston") != NULL;
		free(text);
	}
	fclose(f);
	return found;
}

int portown_find(const char *dir, const char *script, portown_lib *out, int max)
{
	char (*mine)[PI_NAME] = malloc(PI_ITEMS * sizeof *mine);
	pi_port *ports = malloc(PI_MAX * sizeof *ports);
	own_port *p = calloc(1, sizeof *p);
	int i, nm = 0, n = 0;
	bool any = false;

	if (mine && ports && p && !pi_runtime(script))
		nm = pi_folders(dir, ports, pi_scan(dir, ports, PI_MAX), script, mine, PI_ITEMS);
	/* Most ports bring none the system has too, and none of theirs is opened.
	 * Of the others only these are, and what they ask for */
	if (nm > 0 && look(p, dir, mine, nm, false)) {
		for (i = 0; i < p->n; i++) {
			if (!system_lib(64, p->lib[i].name, NULL, 0) && !system_lib(32, p->lib[i].name, NULL, 0)) continue;
			read_lib(&p->lib[i]);
			any = true;
		}
		if (any) p->weston = starts_weston(dir, script);
		any = any && settle(p);
	}
	/* One would give way: only now the whole port, for what is missing under
	 * another name or in a folder that no library was expected in */
	if (any && (any = look(p, dir, mine, nm, true))) {
		for (i = 0; i < p->n && any; i++) {
			read_lib(&p->lib[i]);
			any = !p->lib[i].bad;
		}
		any = any && settle(p);
	}
	for (i = 0; any && i < p->n && n < max; i++) {
		const own_lib *l = &p->lib[i];

		/* A tab or a line's end in a name would be another line of the list */
		if (!l->near || !l->asks || strpbrk(l->path, "\t\n") || strpbrk(l->asks, "\t\n") ||
		    !system_lib(l->bits, l->name, out[n].ours, sizeof out[n].ours) ||
		    snprintf(out[n].theirs, sizeof out[n].theirs, "%s", l->path) >= (int)sizeof out[n].theirs) continue;
		snprintf(out[n].asks, sizeof out[n].asks, "%s", l->asks);
		n++;
	}
	if (p) forget(p);
	free(p);
	free(ports);
	free(mine);
	return n;
}

int portown_write(const char *path, const char *dir, const char *script)
{
	portown_lib *l = malloc(PORTOWN_MAX * sizeof *l);
	int n = l ? portown_find(dir, script, l, PORTOWN_MAX) : 0, i;
	char part[1024];
	bool ok = l != NULL;
	FILE *f = NULL;

	unlink(path);
	if (n > 0) {
		ok = snprintf(part, sizeof part, "%s.part", path) < (int)sizeof part && (f = fopen(part, "w"));
		for (i = 0; ok && i < n; i++)
			ok = fprintf(f, "%s\t%s\t%s\n", l[i].ours, l[i].theirs, l[i].asks) > 0;
		if (f && fclose(f) != 0) ok = false;
		if (ok) ok = rename(part, path) == 0;
		if (!ok && f) unlink(part);
	}
	free(l);
	return ok ? n : -1;
}
