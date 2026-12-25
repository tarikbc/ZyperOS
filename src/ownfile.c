/* SPDX-License-Identifier: GPL-3.0-only */
/* See ownfile.h. */
#include "ownfile.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { STEP = 64 * 1024, SECTOR = 512 };

const char *ownfile_system(void)
{
	const char *e = getenv("ZYPEROS_SYSTEM_COPY");

	return e && *e ? e : "/usr/share/zyperos/card/ZyperOS";
}

/* One version on both sides, by their VERSION files' first lines */
static int one_version(const char *root, const char *system)
{
	const char *of[2] = { root, system };
	char v[2][64] = { "", "" }, path[1024];

	for (int i = 0; i < 2; i++) {
		FILE *f;

		if (snprintf(path, sizeof path, "%s/VERSION", of[i]) >= (int)sizeof path) return 0;
		if (!(f = fopen(path, "r"))) return 0;
		if (!fgets(v[i], sizeof v[i], f)) v[i][0] = '\0';
		fclose(f);
		v[i][strcspn(v[i], "\r\n")] = '\0';
	}
	return v[0][0] && !strcmp(v[0], v[1]);
}

/* The card's file `mine` against the system's `theirs` */
static own_file compared(const char *mine, const char *theirs)
{
	own_file r = { OWN_NO_COPY, 0, -1, -1, 0 };
	char *a, *b;
	struct stat sa, sb;
	FILE *fa, *fb = fopen(theirs, "rb");

	if (!fb) return r;
	if (fstat(fileno(fb), &sb) != 0 || !(a = malloc(2 * STEP))) { fclose(fb); return r; }
	b = a + STEP;
	r.want = (long long)sb.st_size;
	if (!(fa = fopen(mine, "rb"))) {
		r.state = OWN_UNREADABLE;
		r.err = errno;
		free(a);
		fclose(fb);
		return r;
	}
	if (fstat(fileno(fa), &sa) == 0) r.size = (long long)sa.st_size;
	r.state = OWN_SAME;
	while (r.state == OWN_SAME) {
		size_t nb = fread(b, 1, STEP, fb), na, k;

		if (ferror(fb)) { r.state = OWN_NO_COPY; break; }   /* the system's own cannot be read: no judge */
		errno = 0;
		na = fread(a, 1, STEP, fa);
		for (k = 0; k < na && k < nb && a[k] == b[k]; k++) ;
		r.at += (long long)k;
		/* A program's own header (its size, its entry, its parts' sizes) is
		 * in the first sector and differs from build to build. A card that
		 * lost that sector lost the four letters it begins with too. */
		if (k < na && k < nb)
			r.state = r.at < SECTOR && na >= SECTOR && !memcmp(a, "\177ELF", 4) ? OWN_OTHER : OWN_DIFFERS;
		else if (ferror(fa)) { r.state = OWN_UNREADABLE; r.err = errno; }
		else if (na != nb) r.state = OWN_DIFFERS;
		else if (nb < STEP) break;
	}
	free(a);
	fclose(fa);
	fclose(fb);
	return r;
}

own_file ownfile_check(const char *root, const char *system, const char *name)
{
	own_file none = { OWN_NO_COPY, 0, -1, -1, 0 };
	char mine[1024], theirs[1024];

	if (snprintf(mine, sizeof mine, "%s/%s", root, name) >= (int)sizeof mine ||
	    snprintf(theirs, sizeof theirs, "%s/%s", system, name) >= (int)sizeof theirs ||
	    !one_version(root, system))
		return none;
	return compared(mine, theirs);
}

/* `from` into the new file `to`, on the card itself and out of the memory's
 * copy of it, so that the next read is the card's answer */
static bool written(const char *from, const char *to)
{
	int in = open(from, O_RDONLY | O_CLOEXEC), out, e = 0;
	char *b = malloc(STEP);
	ssize_t got = 0;

	if (in < 0 || !b) { e = errno; if (in >= 0) close(in); free(b); errno = e; return false; }
	out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755);
	if (out < 0) { e = errno; close(in); free(b); errno = e; return false; }
	while (!e && (got = read(in, b, STEP)) > 0)
		for (ssize_t done = 0, w; !e && done < got; done += w)
			if ((w = write(out, b + done, (size_t)(got - done))) <= 0) { e = w < 0 ? errno : ENOSPC; w = 0; }
	if (!e && got < 0) e = errno;
	if (!e && fsync(out) != 0) e = errno;
#ifdef POSIX_FADV_DONTNEED
	posix_fadvise(out, 0, 0, POSIX_FADV_DONTNEED);
#endif
	if (close(out) != 0 && !e) e = errno;
	close(in);
	free(b);
	errno = e;
	return !e;
}

/* A folder's own records on the card (a rename) */
static void folder_kept(const char *file)
{
	char dir[1024];
	char *slash;
	int fd;

	snprintf(dir, sizeof dir, "%s", file);
	if (!(slash = strrchr(dir, '/'))) return;
	*slash = '\0';
	if ((fd = open(dir, O_RDONLY | O_CLOEXEC)) < 0) return;
	fsync(fd);
	close(fd);
}

bool ownfile_repair(const char *root, const char *system, const char *name, char *why, size_t n)
{
	char mine[1024], theirs[1024], fresh[1040], kept[1040];
	own_file f = ownfile_check(root, system, name);

	if (n) why[0] = '\0';
	if (f.state != OWN_DIFFERS) { snprintf(why, n, "not a damaged file"); return false; }
	/* Both fit: ownfile_check asked */
	snprintf(mine, sizeof mine, "%s/%s", root, name);
	snprintf(theirs, sizeof theirs, "%s/%s", system, name);
	snprintf(fresh, sizeof fresh, "%s.new", mine);
	snprintf(kept, sizeof kept, "%s.damaged", mine);
	if (access(kept, F_OK) == 0) { snprintf(why, n, "it was damaged and written again before"); return false; }
	if (!written(theirs, fresh)) {
		snprintf(why, n, "a new one could not be written: %s", strerror(errno));
		unlink(fresh);
		return false;
	}
	f = compared(fresh, theirs);
	if (f.state != OWN_SAME) {
		snprintf(why, n, "the card gave the new one back with other bytes from byte %lld", f.at);
		unlink(fresh);
		return false;
	}
	if (rename(mine, kept) != 0) {
		snprintf(why, n, "the damaged one could not be moved: %s", strerror(errno));
		unlink(fresh);
		return false;
	}
	if (rename(fresh, mine) != 0) {
		snprintf(why, n, "the new one could not take its place: %s", strerror(errno));
		if (rename(kept, mine) != 0) fprintf(stderr, "ownfile: %s stays as %s\n", mine, kept);
		unlink(fresh);
		return false;
	}
	folder_kept(mine);
	return true;
}

void ownfile_say(const own_file *f, const char *name, char *out, size_t n)
{
	if (n) out[0] = '\0';
	switch (f->state) {
	case OWN_SAME:
		snprintf(out, n, "ZyperOS/%s on the card is the system's own", name);
		break;
	case OWN_DIFFERS:
		if (f->size >= 0 && f->size != f->want && f->at >= (f->size < f->want ? f->size : f->want))
			snprintf(out, n, "ZyperOS/%s on the card is damaged: %lld bytes of %lld", name, f->size, f->want);
		else
			snprintf(out, n, "ZyperOS/%s on the card is damaged: other bytes than the system's from "
			         "byte %lld of %lld", name, f->at, f->want);
		break;
	case OWN_OTHER:
		snprintf(out, n, "ZyperOS/%s on the card is another build than the system's", name);
		break;
	case OWN_UNREADABLE:
		snprintf(out, n, "ZyperOS/%s cannot be read from the card at byte %lld: %s", name, f->at,
		         f->err ? strerror(f->err) : "no reason given");
		break;
	case OWN_NO_COPY:
		break;
	}
}
