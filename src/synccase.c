/* SPDX-License-Identifier: GPL-3.0-only */
/* One name for a game's files that differ only in case (src/synccase.h) */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "synccase.h"

#define TMP_MARK ".zyperos-new"

/* One part of a path a name may have: not empty, not "." or "..", and not
 * one of Sync's temporary names */
static bool part_ok(const char *p, size_t l)
{
	size_t t = strlen(TMP_MARK);

	if (l == 0 || (l == 1 && p[0] == '.') || (l == 2 && p[0] == '.' && p[1] == '.')) return false;
	return !(l >= t && !strncmp(p + l - t, TMP_MARK, t));
}

/* A path inside the folder: relative, every part one a name may have.
 * Names come from Syncthing (another device's) and are not trusted to stay
 * inside the folder */
static bool rel_ok(const char *rel)
{
	const char *p = rel;

	if (!rel || !*rel || *rel == '/') return false;
	for (;;) {
		size_t l = strcspn(p, "/");

		if (!part_ok(p, l)) return false;
		if (!p[l]) return true;
		p += l + 1;
	}
}

/* Every folder of `rel`'s parents a plain folder under `root`, none a link
 * (lstat, never stat: nothing is followed out of the folder) */
static bool parents_plain(const char *root, const char *rel)
{
	char p[1600];
	const char *s = rel;
	struct stat st;

	while ((s = strchr(s, '/'))) {
		if (snprintf(p, sizeof p, "%s/%.*s", root, (int)(s - rel), rel) >= (int)sizeof p) return false;
		if (lstat(p, &st) || !S_ISDIR(st.st_mode)) return false;
		s++;
	}
	return true;
}

bool synccase_clash(const char *root, const char *rel, char *local, size_t ln, char *remote, size_t rn)
{
	char real[1200] = "", dir[1600];
	const char *p = rel;

	if (!root || !rel_ok(rel)) return false;
	while (*p) {
		size_t l = strcspn(p, "/");
		char want[512], found[512] = "", path[1800];
		struct dirent *e;
		struct stat st;
		DIR *d;
		bool exact = false;

		if (l >= sizeof want) return false;
		snprintf(want, sizeof want, "%.*s", (int)l, p);
		snprintf(dir, sizeof dir, "%s%s%s", root, real[0] ? "/" : "", real);
		if (!(d = opendir(dir))) return false;
		while (!exact && (e = readdir(d))) {
			size_t n = strlen(e->d_name);

			if (!part_ok(e->d_name, n)) continue;
			if (!strcmp(e->d_name, want)) exact = true;
			else if (!found[0] && !strcasecmp(e->d_name, want)) snprintf(found, sizeof found, "%s", e->d_name);
		}
		closedir(d);
		if (!exact && !found[0]) return false;
		/* What the card has there, by lstat: a link stops the walk, and
		 * only a folder is walked into */
		if (snprintf(path, sizeof path, "%s/%s", dir, exact ? want : found) >= (int)sizeof path ||
		    lstat(path, &st) || S_ISLNK(st.st_mode) || !(S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)))
			return false;
		if (!exact) {
			if (snprintf(local, ln, "%s%s%s", real, real[0] ? "/" : "", found) >= (int)ln ||
			    snprintf(remote, rn, "%s%s%s", real, real[0] ? "/" : "", want) >= (int)rn)
				return false;
			return true;
		}
		if (!S_ISDIR(st.st_mode)) return false;
		if (snprintf(real + strlen(real), sizeof real - strlen(real), "%s%s", real[0] ? "/" : "", want) >=
		    (int)(sizeof real - strlen(real)))
			return false;
		p += l;
		if (*p == '/') p++;
	}
	return false;
}

bool synccase_keep_remote(long long local_time, long long remote_time, const char *local, const char *remote)
{
	if (remote_time != local_time) return remote_time > local_time;
	return strcmp(remote, local) < 0;
}

bool synccase_rename(const char *root, const char *local, const char *remote)
{
	char from[1600], mid[1700], to[1600];
	const char *ls, *rs;
	struct stat st;

	/* Both names inside the folder, the same name in another case, in the
	 * same folder: only its case changes */
	if (!root || !rel_ok(local) || !rel_ok(remote) || strcasecmp(local, remote) || !strcmp(local, remote))
		return false;
	ls = strrchr(local, '/');
	rs = strrchr(remote, '/');
	if ((ls ? ls - local : -1) != (rs ? rs - remote : -1) || (ls && strncmp(local, remote, (size_t)(ls - local))))
		return false;
	if (snprintf(from, sizeof from, "%s/%s", root, local) >= (int)sizeof from ||
	    snprintf(mid, sizeof mid, "%s/%s" TMP_MARK, root, remote) >= (int)sizeof mid ||
	    snprintf(to, sizeof to, "%s/%s", root, remote) >= (int)sizeof to)
		return false;
	/* A plain file or folder under plain folders of the root, never a link;
	 * and no temporary of that name in the way */
	if (!parents_plain(root, local) || lstat(from, &st) || S_ISLNK(st.st_mode) ||
	    !(S_ISREG(st.st_mode) || S_ISDIR(st.st_mode)) || !lstat(mid, &st))
		return false;
	if (rename(from, mid)) return false;
	if (rename(mid, to)) {
		rename(mid, from);
		return false;
	}
	return true;
}

bool synccase_end(const char *root, const char *local, const char *remote)
{
	char from[1600], mid[1700], to[1600];
	struct stat st;

	if (!root || !rel_ok(local) || !rel_ok(remote) || strcasecmp(local, remote)) return false;
	if (snprintf(from, sizeof from, "%s/%s", root, local) >= (int)sizeof from ||
	    snprintf(mid, sizeof mid, "%s/%s" TMP_MARK, root, remote) >= (int)sizeof mid ||
	    snprintf(to, sizeof to, "%s/%s", root, remote) >= (int)sizeof to)
		return false;
	if (!lstat(to, &st) || !lstat(from, &st)) return true;
	if (!parents_plain(root, remote) || lstat(mid, &st) || !(S_ISREG(st.st_mode) || S_ISDIR(st.st_mode))) return false;
	return !rename(mid, to);
}
