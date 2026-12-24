/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recsum.h, which is where it is changed: the
 * launcher compares the sum a state has with the card's own. Copy it back
 * here whole; tools/check-copies.py compares. */
/* What a Java game's records hold, in a number. A state of such a game says
 * it for the records it was made with (diatom/src/procfile.h), and the
 * launcher resumes from the state only while the card's are the same
 * (src/resumesave.h). The bytes themselves and not a time: nothing else says
 * for sure that a record was written since. */
#ifndef ZYPEROS_RECSUM_H
#define ZYPEROS_RECSUM_H

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* A record on its way to its place (diatom/src/procrecords.h): none yet */
#define RECSUM_NEW ".zynew"

/* Not a record of the game's: one on its way, or what a power cut left on
 * another's data, kept aside under a hidden name (src/leftover.h) */
static inline bool recsum_not_one(const char *name)
{
	const size_t n = strlen(name), k = strlen(RECSUM_NEW);

	return (n > k && !strcmp(name + n - k, RECSUM_NEW)) || (name[0] == '.' && strstr(name, ".zyperos-kept"));
}

/* `dir`, as the app or a state file names it, is a game's own folder of its
 * records, ".../rms/<game>", with no way up out of it: files in it are
 * deleted at a load, the game's part of the name is the jar's to choose, and
 * a state can come from any card. Nothing else is read or written. */
static inline bool recsum_folder(const char *dir)
{
	const char *game = strrchr(dir, '/');

	return dir[0] == '/' && game - dir >= 4 && !strncmp(game - 4, "/rms", 4) && game[1] &&
	       strcmp(game + 1, ".") && strcmp(game + 1, "..") && !strstr(dir, "/../");
}

/* A sum of one file: `name`, and all the bytes at `path`. False: it could not
 * be read */
static inline bool recsum_file(const char *path, const char *name, uint64_t *h)
{
	uint8_t buf[8192];
	ssize_t got, i;
	int     fd = open(path, O_RDONLY | O_CLOEXEC);

	*h = 0xcbf29ce484222325ULL;   /* FNV-1a */
	if (fd < 0) return false;
	/* The name's 0 too, so no name and bytes run into each other */
	for (i = 0; i <= (ssize_t)strlen(name); i++) *h = (*h ^ (uint8_t)name[i]) * 0x100000001b3ULL;
	while ((got = read(fd, buf, sizeof buf)) > 0)
		for (i = 0; i < got; i++) *h = (*h ^ buf[i]) * 0x100000001b3ULL;
	close(fd);
	return got == 0;
}

/* A sum of `dir`'s files, their names and all their bytes, in any order, and
 * how many: those whose name starts with `prefix`, which is not part of the
 * name. A folder that is not there has none. False: something in it could not
 * be read, so nothing is known of it. */
static inline bool recsum(const char *dir, const char *prefix, uint64_t *sum, uint32_t *files)
{
	struct dirent *e;
	DIR *d = opendir(dir);
	bool ok = true;

	*sum = 0;
	*files = 0;
	if (!d) return errno == ENOENT;
	for (errno = 0; ok && (e = readdir(d)); errno = 0) {
		const char *name = e->d_name + strlen(prefix);
		uint64_t h;
		char     path[2048];
		struct stat st;

		if (strncmp(e->d_name, prefix, strlen(prefix)) || recsum_not_one(e->d_name)) continue;
		if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= sizeof path || stat(path, &st)) {
			ok = false;
			break;
		}
		if (!S_ISREG(st.st_mode)) continue;
		if (!recsum_file(path, name, &h)) { ok = false; break; }
		*sum += h;
		++*files;
	}
	if (errno) ok = false;
	closedir(d);
	return ok;
}

#endif
