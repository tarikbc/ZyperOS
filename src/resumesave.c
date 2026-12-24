/* SPDX-License-Identifier: GPL-3.0-only */
/* See resumesave.h. */
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "recsum.h"
#include "resumesave.h"

/* diatom/src/statefile.h's save mark, the state file's last 24 bytes:
 * "DSRM", flags (u32), the save's size (u64), its mtime in seconds (i64),
 * all little-endian, as every device Diatom runs on writes them */
#define MARK_N     24
#define MARK_MAGIC "DSRM"
#define MARK_KNOWN 1u
#define MARK_THERE 2u
/* Diatom's version 2 header, 120 bytes: a file no longer than it and the
 * mark is no state with one */
#define STATE_HEADER 120
/* Two mtimes this close are the same file's. A save moves with its time:
 * Syncthing carries the writer's to the nanosecond and sets it on the file
 * it writes, File Transfer and a computer give a file put in a time of its
 * own. What a card keeps of it is the writer's time cut down: exFAT keeps
 * 10 ms (so the second never changes), a FAT folder 2 s, an even second
 * (Linux's fat_truncate_mtime), so a save that went through one can be a
 * second off. Two seconds is that step, and the window ZyperOS's Syncthing
 * folders compare in (src/syncfolders.c, modTimeWindowS 2): a save Sync
 * calls the same file is the same save here. */
#define MTIME_WINDOW 2

static uint64_t le(const unsigned char *p, int bytes)
{
	uint64_t v = 0;

	while (bytes--) v = v << 8 | p[bytes];
	return v;
}

/* The state's save mark against the save at `srm_path`: -1 no state or no
 * mark (or no save name in it), 0 the same save, 1 another */
static int mark_vs(const char *state_path, const char *srm_path)
{
	unsigned char m[MARK_N];
	struct stat st, sv;
	uint32_t flags;
	bool there, now;
	int64_t gap;
	ssize_t got;
	int fd;

	if (!state_path || !srm_path || (fd = open(state_path, O_RDONLY | O_CLOEXEC)) < 0) return -1;
	if (fstat(fd, &st) || st.st_size < STATE_HEADER + MARK_N) {
		close(fd);
		return -1;
	}
	got = pread(fd, m, sizeof m, st.st_size - MARK_N);
	close(fd);
	if (got != (ssize_t)sizeof m || memcmp(m, MARK_MAGIC, 4)) return -1;
	flags = (uint32_t)le(m + 4, 4);
	if (!(flags & MARK_KNOWN)) return -1;
	there = flags & MARK_THERE;
	now = !stat(srm_path, &sv);
	if (there != now) return 1;
	if (!there) return 0;
	gap = (int64_t)sv.st_mtime - (int64_t)le(m + 16, 8);
	return (uint64_t)sv.st_size != le(m + 8, 8) || gap > MTIME_WINDOW || gap < -MTIME_WINDOW;
}

/* diatom/src/procfile.h, after the header: 'S', the folder's length (u16) and
 * path, how many files (u32), their sum (u64) */
bool rsv_records_changed(const char *state_path)
{
	unsigned char b[STATE_HEADER + 3 + 1024 + 12];
	char     dir[1024];
	uint64_t sum;
	uint32_t files;
	size_t   n;
	ssize_t  got;
	int      fd = state_path ? open(state_path, O_RDONLY | O_CLOEXEC) : -1;

	if (fd < 0) return false;
	got = read(fd, b, sizeof b);
	close(fd);
	if (got < 12 || memcmp(b, "DIATOMST", 8) || le(b + 8, 4) != 3) return false;
	if (got < STATE_HEADER + 3 || b[STATE_HEADER] != 'S') return true;
	n = (size_t)le(b + STATE_HEADER + 1, 2);
	if (n >= sizeof dir || got < (ssize_t)(STATE_HEADER + 3 + n + 12)) return true;
	/* A game that named no folder: a load puts no record anywhere */
	if (!n) return false;
	memcpy(dir, b + STATE_HEADER + 3, n);
	dir[n] = '\0';
	return !recsum_folder(dir) || !recsum(dir, "", &sum, &files) || files != le(b + STATE_HEADER + 3 + n, 4) ||
	       sum != le(b + STATE_HEADER + 3 + n + 4, 8);
}

bool rsv_save_changed(const char *state_path, const char *srm_path)
{
	return mark_vs(state_path, srm_path) == 1;
}

bool rsv_made_with(const char *state_path, const char *srm_path)
{
	return mark_vs(state_path, srm_path) == 0;
}
