/* SPDX-License-Identifier: GPL-3.0-only */
/* ZyperOS's own older copies (src/syncolder.h) */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "safemove.h"
#include "syncolder.h"

#define TRIES 60    /* names a second apart, before it is given up */

void syncolder_stamp(time_t t, char out[SYNCOLDER_STAMP])
{
	struct tm tm;

	localtime_r(&t, &tm);
	strftime(out, SYNCOLDER_STAMP, "%Y%m%d-%H%M%S", &tm);
}

/* Where a name's ending starts (".srm"), its end when it has none */
static const char *ending(const char *file)
{
	const char *dot = strrchr(file, '.');

	return dot && dot != file ? dot : file + strlen(file);
}

void syncolder_name(const char *file, time_t t, char *out, size_t n)
{
	const char *end = ending(file);
	char at[SYNCOLDER_STAMP];

	syncolder_stamp(t, at);
	snprintf(out, n, "%.*s~%s%s", (int)(end - file), file, at, end);
}

/* "~20261226-013000" */
static bool stamped(const char *s)
{
	return s[0] == '~' && strspn(s + 1, "0123456789") == 8 && s[9] == '-' && strspn(s + 10, "0123456789") >= 6;
}

bool syncolder_of(const char *file, const char *version)
{
	const char *end = ending(file), *at;
	const size_t base = (size_t)(end - file), l = strlen(version), e = strlen(end);

	if (l < base + SYNCOLDER_STAMP + e || strncasecmp(version, file, base) || strcasecmp(version + l - e, end)) return false;
	at = version + base;
	if (!stamped(at)) return false;
	return l == base + SYNCOLDER_STAMP + e || (l == base + 2 * SYNCOLDER_STAMP + e && stamped(at + SYNCOLDER_STAMP));
}

/* `vdir` and the folders above it that are not there yet */
static bool folders(const char *vdir)
{
	char p[1200];
	size_t i;

	if (snprintf(p, sizeof p, "%s", vdir) >= (int)sizeof p) return false;
	for (i = 1; p[i]; i++)
		if (p[i] == '/') {
			p[i] = '\0';
			if (mkdir(p, 0755) && errno != EEXIST) return false;
			p[i] = '/';
		}
	return !mkdir(p, 0755) || errno == EEXIST;
}

static int folder_open(const char *p) { return open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC); }

bool syncolder_aside(const char *dir, const char *name, const char *vdir, const char *file)
{
	const time_t now = time(NULL);
	char once[900], twice[950];
	bool two = true, done = false;
	int from, to = -1, k;

	if (!folders(vdir) || (from = folder_open(dir)) < 0) return false;
	if ((to = folder_open(vdir)) < 0) k = TRIES;
	else k = 0;
	while (k < TRIES && !done) {
		int r;

		syncolder_name(file, now + k, once, sizeof once);
		syncolder_name(once, now + k, twice, sizeof twice);
		r = safemove_new_at(from, name, to, two ? twice : once);
		done = r == SAFEMOVE_DONE;
		if (r == SAFEMOVE_NOT && errno == EEXIST) k++;
		else if (r == SAFEMOVE_NOT && errno == ENAMETOOLONG && two) two = false;
		else break;
	}
	safemove_close(to);
	safemove_close(from);
	return done;
}

bool syncolder_folder(const char *vdir, const char *save, const char *stamp, char *out, size_t n)
{
	size_t l = strlen(save);

	/* Room for the time in a name of 255 bytes, and no letter cut */
	if (l > 200) for (l = 200; l && ((unsigned char)save[l] & 0xc0) == 0x80; l--) { }
	return snprintf(out, n, "%s/%.*s %s", vdir, (int)l, save, stamp) < (int)n;
}

bool syncolder_gathered(const char *vdir, const char *part, const char *save)
{
	const time_t now = time(NULL);
	const int d = folder_open(vdir);
	char to[1600], at[SYNCOLDER_STAMP];
	int k, r = SAFEMOVE_NOT;

	if (d < 0) return false;
	for (k = 0; k < TRIES; k++) {
		syncolder_stamp(now + k, at);
		if (!syncolder_folder(vdir, save, at, to, sizeof to)) break;
		r = safemove_new_at(d, part, d, strrchr(to, '/') + 1);
		if (r != SAFEMOVE_NOT || errno != EEXIST) break;
	}
	safemove_close(d);
	return r == SAFEMOVE_DONE;
}
