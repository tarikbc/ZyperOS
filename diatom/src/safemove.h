/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/safemove.h, which is where it is changed: a rename on a card is written out
 * by the same rule in the launcher and in Diatom. Copy it back here whole;
 * tools/check-copies.py compares. */
#ifndef ZYPEROS_SAFEMOVE_H
#define ZYPEROS_SAFEMOVE_H

/* A file or a folder put, moved or renamed on a card, written out before the
 * caller says it is done.
 *
 * A rename alone stays in memory until the kernel writes it back, up to about
 * half a minute. On FAT32 (a second card) the order it then takes matters:
 * Linux's vfat writes the new name with no start cluster and no size
 * (fs/fat/namei_vfat.c, vfat_rename), and those only with the moved entry's
 * own write, which an fsync of the folder does not do. So, in this order:
 *
 *   1. fsync the file or folder, under its old name
 *   2. rename
 *   3. fsync it again: its own entry, under the new name
 *   4. fsync the new folder
 *   5. fsync the old folder, if it is another
 *
 * Each step needs the ones before it on the card, so one that fails ends it
 * there. exFAT and ext4 take the same calls.
 *
 * A file the rename replaces is held open until the last of them. Closed, the
 * rename would give its place on the card back at once: on FAT32 that is
 * written in another sector than the folder's, and a card that writes that
 * one first, with the power gone between them, has the old name on a place
 * marked free: the file cannot be read, and Linux makes the card read-only.
 * Held, the place is given back at the close.
 *
 * No SDL and no other file of ours, so the small checks that link one source
 * need nothing more. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
/* The kernel's own numbers for it, where the C library's headers are older
 * than the call */
#ifndef SYS_renameat2
#if defined(__NR_renameat2)
#define SYS_renameat2 __NR_renameat2
#elif defined(__aarch64__)
#define SYS_renameat2 276
#elif defined(__arm__)
#define SYS_renameat2 382
#endif
#endif
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1 << 0)
#endif
#endif

/* The answers. A caller that puts something back after a failure does so for
 * SAFEMOVE_NOT alone, and any answer but SAFEMOVE_DONE is a failure to show */
#define SAFEMOVE_DONE      0
#define SAFEMOVE_NOT     (-1)   /* not renamed: errno */
#define SAFEMOVE_UNSYNCED  1    /* renamed, and not written out: errno */

/* The check's recorder stands in for it (tools/safemove-check.c) */
#ifndef SAFEMOVE_FSYNC
#define SAFEMOVE_FSYNC(fd) fsync(fd)
#endif

static inline void safemove_close(int fd)
{
	int err = errno;

	if (fd >= 0) close(fd);
	errno = err;
}

/* The one call that refuses a taken name: 0, or -1 (errno) */
static inline int safemove_no_replace(int from_dir, const char *from, int to_dir, const char *to)
{
#if defined(__linux__) && defined(SYS_renameat2)
	return (int)syscall(SYS_renameat2, from_dir, from, to_dir, to, RENAME_NOREPLACE);
#elif defined(__APPLE__)
	return renameatx_np(from_dir, from, to_dir, to, RENAME_EXCL);
#else
	(void)from_dir, (void)from, (void)to_dir, (void)to;
	errno = ENOSYS;
	return -1;
#endif
}

/* The check stands in a file system without it (tools/safemove-check.c) */
#ifndef SAFEMOVE_NO_REPLACE
#define SAFEMOVE_NO_REPLACE safemove_no_replace
#endif

/* renameat(2) for a name that must be free: -1 with EEXIST where something
 * has it, and nothing is changed */
static inline int safemove_rename_new(int from_dir, const char *from, int to_dir, const char *to)
{
	struct stat st;

	if (!SAFEMOVE_NO_REPLACE(from_dir, from, to_dir, to)) return 0;
	/* ENOSYS from a kernel before 3.15, EINVAL from a file system that
	 * does not know the flag (an out-of-tree exFAT driver), ENOTSUP the
	 * same on macOS */
	if (errno != ENOSYS && errno != EINVAL && errno != ENOTSUP) return -1;
	/* No such call here: look, then rename */
	if (!fstatat(to_dir, to, &st, AT_SYMLINK_NOFOLLOW)) {
		errno = EEXIST;
		return -1;
	}
	if (errno != ENOENT) return -1;
	return renameat(from_dir, from, to_dir, to);
}

static inline int safemove_move(int from_dir, const char *from, int to_dir, const char *to, int fresh,
                                int synced)
{
	struct stat st, a, b;
	int fd = -1, old = -1, r = SAFEMOVE_UNSYNCED;

	if (fstatat(from_dir, from, &st, AT_SYMLINK_NOFOLLOW)) return SAFEMOVE_NOT;
	/* A link, a FIFO or a device has no bytes of its own to write */
	if (S_ISREG(st.st_mode) || S_ISDIR(st.st_mode)) {
		fd = openat(from_dir, from, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) return SAFEMOVE_NOT;
		if (!synced && SAFEMOVE_FSYNC(fd)) {
			safemove_close(fd);
			return SAFEMOVE_NOT;
		}
	}
	/* The one it replaces, held (above). Where there is none, or it is not
	 * one that can be opened (a link, no permission), the rename is made all
	 * the same, and that one's place is not held. With no descriptor or
	 * memory left to hold it, the rename is not made */
	if (!fresh) {
		old = openat(to_dir, to, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
		if (old < 0 && (errno == EMFILE || errno == ENFILE || errno == ENOMEM)) {
			safemove_close(fd);
			return SAFEMOVE_NOT;
		}
	}
	if (fresh ? safemove_rename_new(from_dir, from, to_dir, to)
	          : renameat(from_dir, from, to_dir, to)) {
		safemove_close(old);
		safemove_close(fd);
		return SAFEMOVE_NOT;
	}
	/* The descriptor is the same file under its new name */
	if ((fd < 0 || !SAFEMOVE_FSYNC(fd)) && !SAFEMOVE_FSYNC(to_dir) &&
	    !fstat(from_dir, &a) && !fstat(to_dir, &b) &&
	    ((a.st_dev == b.st_dev && a.st_ino == b.st_ino) || !SAFEMOVE_FSYNC(from_dir)))
		r = SAFEMOVE_DONE;
	safemove_close(old);
	safemove_close(fd);
	return r;
}

/* `from` in the folder open at from_dir, to `to` in the one open at to_dir */
static inline int safemove_at(int from_dir, const char *from, int to_dir, const char *to)
{
	return safemove_move(from_dir, from, to_dir, to, 0, 0);
}

/* The same for a file its caller has just written out (fsync): that first
 * step is not repeated */
static inline int safemove_synced_at(int from_dir, const char *from, int to_dir, const char *to)
{
	return safemove_move(from_dir, from, to_dir, to, 0, 1);
}

/* The same for a name that must be free: SAFEMOVE_NOT with EEXIST where
 * something has it */
static inline int safemove_new_at(int from_dir, const char *from, int to_dir, const char *to)
{
	return safemove_move(from_dir, from, to_dir, to, 1, 0);
}

/* The folder `path`'s last part is in, opened, and that part in *leaf */
static inline int safemove_folder(const char *path, const char **leaf)
{
	const char *slash = strrchr(path, '/');
	char dir[4096];
	size_t n;

	if (!slash) {
		*leaf = path;
		return open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	}
	*leaf = slash + 1;
	n = slash == path ? 1 : (size_t)(slash - path);
	if (n >= sizeof dir) {
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(dir, path, n);
	dir[n] = '\0';
	return open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

/* rename(2), written out */
static inline int safe_rename(const char *from, const char *to)
{
	const char *lf, *lt;
	int df = safemove_folder(from, &lf), dt, r;

	if (df < 0) return SAFEMOVE_NOT;
	dt = safemove_folder(to, &lt);
	r = dt < 0 ? SAFEMOVE_NOT : safemove_at(df, lf, dt, lt);
	safemove_close(df);
	safemove_close(dt);
	return r;
}

/* mkdirat(2), and the new folder's name written out with the folder it is in,
 * so what is moved into it next has somewhere to be */
static inline int safemove_mkdirat(int dir, const char *name, mode_t mode)
{
	if (mkdirat(dir, name, mode)) return -1;
	return SAFEMOVE_FSYNC(dir) ? -1 : 0;
}

#endif
