/* SPDX-License-Identifier: GPL-3.0-only */
/* What Syncs' BIOS group (src/syncbios.h) */
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "cableid.h"
#include "leftover.h"
#include "syncbios.h"
#include "syncconfl.h"
#include "syncfile.h"
#include "syncfolders.h"

#define CONFLICT_MARK ".sync-conflict-"

syncbios_judged syncbios_judge(const cfg_firmware *fw, int nfw, const char *rel, long long size)
{
	int i, k;

	for (i = 0; fw && i < nfw; i++) {
		if (strcasecmp(fw[i].name, rel)) continue;
		for (k = 0; k < CFG_BIOS_SIZES && fw[i].bytes[k]; k++)
			if ((long long)fw[i].bytes[k] == size) return SBJ_GOOD;
		return fw[i].bytes[0] ? SBJ_BAD : SBJ_ANY;
	}
	return SBJ_ANY;
}

bool syncbios_conflict_of(const char *rel, char *out, size_t n)
{
	const char *slash = strrchr(rel, '/'), *base = slash ? slash + 1 : rel, *m = strstr(base, CONFLICT_MARK);
	const char *t;
	int i;

	if (!m || m == base) return false;
	/* <base>.sync-conflict-YYYYMMDD-HHMMSS-<seven><ext> */
	t = m + strlen(CONFLICT_MARK);
	for (i = 0; i < 15; i++)
		if (i == 8 ? t[i] != '-' : (t[i] < '0' || t[i] > '9')) return false;
	if (t[15] != '-' || strlen(t + 16) < 7) return false;
	if (snprintf(out, n, "%.*s%s", (int)(m - rel), rel, t + 16 + 7) >= (int)n) return false;
	return true;
}

/* Syncthing's own (at the root), and Sync's and Syncthing's temporary files
 * anywhere */
static bool skipped(const char *name, int depth)
{
	size_t l = strlen(name);

	if (!strcmp(name, ".") || !strcmp(name, "..")) return true;
	if (!depth && (!strcmp(name, ".stfolder") || !strcmp(name, ".stversions") || !strcmp(name, ".stignore")))
		return true;
	if (l > 12 && !strcmp(name + l - 12, ".zyperos-new")) return true;
	/* what the card check named: no other device's by that name is the same */
	if (!fnmatch(SYNCFOLDERS_IGNORE_CHK, name, 0)) return true;
	if (!strncmp(name, SYNCFOLDERS_FILES_PART, sizeof SYNCFOLDERS_FILES_PART - 1)) return true;
	/* a kept leftover (src/leftover.h) */
	{
		char owner[NAME_MAX + 1];

		if (leftover_kept_of(name, owner, sizeof owner)) return true;
	}
	return !strncmp(name, ".syncthing.", 11) && l > 15 && !strcmp(name + l - 4, ".tmp");
}

/* A name inside Bios/: relative and with no ".." part. Names come from
 * the folder's own list and from Syncthing's, and neither is trusted to
 * stay inside the folder */
static bool rel_inside(const char *rel)
{
	const char *p = rel;

	if (!rel || !*rel || *rel == '/') return false;
	while (*p) {
		const char *e = strchr(p, '/');
		size_t l = e ? (size_t)(e - p) : strlen(p);

		if (l == 2 && p[0] == '.' && p[1] == '.') return false;
		if (!e) break;
		p = e + 1;
	}
	return true;
}

/* lstat, never stat: a link is not followed out of the folder, a link to
 * a folder is not walked, and a link is neither a file nor a folder here
 * (an exFAT card has none, but the rule does not lean on that) */
static void walk(const char *root, const char *sub, int depth, syncbios_file *out, int max, int *n)
{
	char dir[SYNCBIOS_REL + 600], rel[SYNCBIOS_REL], path[SYNCBIOS_REL + 600];
	DIR *d;
	struct dirent *e;

	snprintf(dir, sizeof dir, "%s%s%s", root, *sub ? "/" : "", sub);
	if (!(d = opendir(dir))) return;
	while ((e = readdir(d)) && *n < max) {
		struct stat st;

		if (skipped(e->d_name, depth)) continue;
		if (snprintf(rel, sizeof rel, "%s%s%s", sub, *sub ? "/" : "", e->d_name) >= (int)sizeof rel) continue;
		snprintf(path, sizeof path, "%s/%s", root, rel);
		if (lstat(path, &st) || S_ISLNK(st.st_mode)) continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < 4) walk(root, rel, depth + 1, out, max, n);
			continue;
		}
		if (!S_ISREG(st.st_mode)) continue;
		memset(&out[*n], 0, sizeof out[0]);
		snprintf(out[*n].rel, sizeof out[0].rel, "%s", rel);
		out[*n].size = (long long)st.st_size;
		out[*n].mtime = st.st_mtime;
		out[*n].conflict = syncbios_conflict_of(rel, (char[SYNCBIOS_REL]){ 0 }, SYNCBIOS_REL);
		(*n)++;
	}
	closedir(d);
}

int syncbios_list(const char *root, syncbios_file *out, int max)
{
	int n = 0;

	walk(root, "", 0, out, max, &n);
	return n;
}

/* A path as an ignore pattern from the folder's root: Syncthing's pattern
 * characters escaped (a backslash escapes off Windows) */
static void pattern(const char *rel, char *out, size_t n)
{
	size_t k = 0;

	if (n < 2) return;
	out[k++] = '/';
	for (; *rel && k + 3 < n; rel++) {
		if (strchr("\\*?[]{}", *rel)) out[k++] = '\\';
		out[k++] = *rel;
	}
	out[k] = '\0';
}

static void unpattern(const char *p, char *out, size_t n)
{
	size_t k = 0;

	if (*p == '/') p++;
	for (; *p && k + 1 < n; p++) {
		if (*p == '\\' && p[1]) p++;
		out[k++] = *p;
	}
	out[k] = '\0';
}

#define HELD_MARK "// held: not sent until another device's list of the folder is in"
#define BAD_MARK  "// a size no good copy is: never sent"

/* One name, one line: a name with a line break gets none */
static bool one_line(const char *rel) { return !rel[strcspn(rel, "\r\n")]; }

size_t syncbios_ignores(char *out, size_t n, char (*held)[SYNCBIOS_REL], int nheld,
                        char (*bad)[SYNCBIOS_REL], int nbad)
{
	char p[SYNCBIOS_REL * 2 + 4];
	size_t k = 0;
	int i, j;

#define PUT(s) do { int w_ = snprintf(out + k, k < n ? n - k : 0, "%s\n", (s)); if (w_ > 0) k += (size_t)w_; } while (0)
	if (!n) return 0;
	out[0] = '\0';
	PUT("*.zyperos-new");
	PUT(SYNCFOLDERS_IGNORE_KEPT);
	PUT(SYNCFOLDERS_IGNORE_PART);
	PUT(SYNCFOLDERS_IGNORE_CHK);
	if (nheld) PUT(HELD_MARK);
	for (i = 0; i < nheld; i++) {
		if (!one_line(held[i])) continue;
		pattern(held[i], p, sizeof p);
		PUT(p);
	}
	if (nbad) PUT(BAD_MARK);
	for (i = 0; i < nbad; i++) {
		for (j = 0; j < nheld && strcmp(held[j], bad[i]); j++) { }
		if (j < nheld || !one_line(bad[i])) continue;
		pattern(bad[i], p, sizeof p);
		PUT(p);
	}
#undef PUT
	return k < n ? k : n - 1;
}

int syncbios_held(const char *text, char (*out)[SYNCBIOS_REL], int max)
{
	const char *p = text;
	bool in = false;
	int n = 0;

	while (p && *p && n < max) {
		size_t l = strcspn(p, "\r\n");
		char line[SYNCBIOS_REL * 2 + 4];

		snprintf(line, sizeof line, "%.*s", (int)l, p);
		if (!strncmp(line, "//", 2)) in = !strcmp(line, HELD_MARK);
		else if (in && line[0] == '/') unpattern(line, out[n++], SYNCBIOS_REL);
		p += l;
		while (*p == '\r' || *p == '\n') p++;
	}
	return n;
}

syncbios_step syncbios_decide(syncbios_judged local, const syncbios_global *g)
{
	bool there = g && g->there;

	/* Rule 2: a wrong size is never sent; a good one there takes its place */
	if (local == SBJ_BAD) return there && g->judged != SBJ_BAD ? SBS_ASIDE : SBS_HOLD;
	/* Rule 1, and the same bytes (Syncthing takes the two as one) */
	if (!there || g->same) return SBS_SHARE;
	/* Rule 2 the other way: the one there is the wrong size */
	if (g->judged == SBJ_BAD) return SBS_SHARE_NEWER;
	/* Rule 3: the one already shared stays */
	return SBS_ASIDE;
}

bool syncbios_copy_wins(syncbios_judged copy, bool name_there, syncbios_judged name)
{
	return copy == SBJ_GOOD && name_there && name == SBJ_BAD;
}

static void b64(const unsigned char *in, size_t n, char *out, size_t on)
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t i, k = 0;

	for (i = 0; i < n && k + 5 < on; i += 3) {
		uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);

		out[k++] = abc[v >> 18 & 63];
		out[k++] = abc[v >> 12 & 63];
		out[k++] = i + 1 < n ? abc[v >> 6 & 63] : '=';
		out[k++] = i + 2 < n ? abc[v & 63] : '=';
	}
	out[k] = '\0';
}

bool syncbios_blocks_hash(const char *path, char *out, size_t n)
{
	struct stat st;
	size_t bs = 128 * 1024, got, nb = 0, cap;
	unsigned char *buf, *hashes, d[32];
	FILE *f;
	bool ok = true;

	if (lstat(path, &st) || !S_ISREG(st.st_mode) || !(f = fopen(path, "rb"))) return false;
	/* protocol.BlockSize: the smallest of 128 KiB to 16 MiB that keeps a
	 * file under 2000 blocks */
	while (bs < 16u * 1024 * 1024 && (long long)st.st_size >= 2000LL * (long long)bs) bs *= 2;
	cap = (size_t)(st.st_size / (off_t)bs) + 2;
	buf = malloc(bs);
	hashes = malloc(cap * 32);
	if (!buf || !hashes) ok = false;
	while (ok && (got = fread(buf, 1, bs, f)) > 0 && nb < cap) cableid_sha256(buf, got, hashes + 32 * nb++);
	if (ok && ferror(f)) ok = false;
	/* An empty file is one empty block */
	if (ok && !nb) cableid_sha256("", 0, hashes + 32 * nb++);
	if (ok) {
		cableid_sha256(hashes, nb * 32, d);
		b64(d, sizeof d, out, n);
	}
	fclose(f);
	free(buf);
	free(hashes);
	return ok;
}

bool syncbios_aside(const char *root, const char *rel, time_t t)
{
	char from[SYNCBIOS_REL + 600], dir[SYNCBIOS_REL + 700], to[SYNCBIOS_REL * 2 + 800], vname[SYNCBIOS_REL + 40];
	const char *slash = strrchr(rel, '/'), *base = slash ? slash + 1 : rel;
	int k;
	struct stat fs;

	if (!rel_inside(rel)) return false;
	if (snprintf(from, sizeof from, "%s/%s", root, rel) >= (int)sizeof from) return false;
	if (lstat(from, &fs) || !S_ISREG(fs.st_mode)) return false;
	snprintf(dir, sizeof dir, "%s/.stversions%s%.*s", root, slash ? "/" : "", slash ? (int)(slash - rel) : 0, rel);
	if (!syncfile_mkdirs(dir)) return false;
	/* A name taken already (two of one second): the next second */
	for (k = 0; k < 60; k++) {
		struct stat st;

		syncconfl_version_name(base, t + k, vname, sizeof vname);
		if (snprintf(to, sizeof to, "%s/%s", dir, vname) >= (int)sizeof to) return false;
		if (stat(to, &st)) break;
	}
	return rename(from, to) == 0;
}
