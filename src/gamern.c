/* SPDX-License-Identifier: GPL-3.0-only */
#include "gamern.h"
#include "card2io.h"
#include "cheevos.h"

#include "db.h"
#include "dscache.h"
#include "favorites.h"
#include "leftover.h"
#include "library.h"
#include "syncconfl.h"
#include "synchold.h"
#include "syncgroups.h"
#include "syncolder.h"
#include "titletext.h"
#include "../diatom/include/diatom_save.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ---- names ---------------------------------------------------------------- */

static const char *base_of(const char *path)
{
	const char *s = strrchr(path, '/');

	return s ? s + 1 : path;
}

/* The last part's: a dot in a folder of games' name is no extension */
static const char *ext_of(const char *name)
{
	const char *b = base_of(name);
	const char *dot = strrchr(b, '.');

	return dot && dot != b ? dot + 1 : NULL;
}

static bool ext_is(const char *name, const char *ext)
{
	const char *e = ext_of(name);

	return e && !strcasecmp(e, ext);
}

/* The launch path past the folders of games it is kept in (gd_game.dir):
 * "Pokemon.gba", or a disc folder's "FF7/ff7.cue". NULL for a `dir` that
 * is not a run of whole folder names in front of it. */
static const char *own_part(const char *file, unsigned dir)
{
	size_t len = strlen(file);

	if (!dir) return file;
	if (dir >= len || file[dir] != '/' || file[dir - 1] == '/') return NULL;
	for (const char *p = file, *s; p < file + dir; p = s + 1) {
		size_t l;

		s = memchr(p, '/', (size_t)(file + dir - p));
		if (!s) s = file + dir;
		l = (size_t)(s - p);
		if (!l || (l == 1 && p[0] == '.') || (l == 2 && p[0] == '.' && p[1] == '.')) return NULL;
	}
	return file + dir + 1;
}

/* The base without its last extension, as Diatom names a save */
static void stem_of(const char *path, char *out, size_t n)
{
	const char *b = base_of(path);
	const char *dot = strrchr(b, '.');

	snprintf(out, n, "%.*s", dot && dot != b ? (int)(dot - b) : (int)strlen(b), b);
}

bool gr_name_ok(const char *typed, char *out, size_t n)
{
	const unsigned char *p;
	size_t len;

	if (!typed || !out || !n) return false;
	while (*typed == ' ') typed++;
	len = strlen(typed);
	while (len && typed[len - 1] == ' ') len--;
	if (!len || len > GR_NAME_MAX || len >= n) return false;
	snprintf(out, n, "%.*s", (int)len, typed);
	/* A dot first is a hidden file to every shelf; a dot or a space last is
	 * one FAT and exFAT drop as they write the name */
	if (out[0] == '.' || out[len - 1] == '.') return false;
	for (p = (const unsigned char *)out; *p; ) {
		int more;

		if (*p < 0x20 || *p == 0x7f || strchr("/\\:*?\"<>|", *p)) return false;
		if (*p < 0x80) { p++; continue; }
		more = *p >= 0xf0 && *p <= 0xf4 ? 3 : *p >= 0xe0 ? 2 : *p >= 0xc2 && *p < 0xe0 ? 1 : -1;
		if (more < 0 || *p > 0xf4) return false;
		for (p++; more; more--, p++)
			if ((*p & 0xc0) != 0x80) return false;
	}
	return true;
}

/* An arcade set (its name is the game, for the core), a BIOS set, a port */
bool gr_renames(const char *core, const char *file, unsigned dir)
{
	const char *own;

	if (!core || !file || !(own = own_part(file, dir))) return false;
	/* Its own part: "Arcade/neogeo.zip" in a folder of games is the set */
	if (!strcmp(core, "port") || gd_is_bios(own)) return false;
	if (!strcmp(core, "fbneo") || !strncmp(core, "mame", 4)) return false;
	if (!strncmp(core, "flycast", 7) && !strchr(own, '/') && (ext_is(own, "zip") || ext_is(own, "7z")))
		return false;
	return true;
}

/* ---- the name shown, for a game whose file keeps its name ----------------- */

bool gr_shown_only(const char *core, const char *file, unsigned dir)
{
	return core && file && file[0] && own_part(file, dir) && !gr_renames(core, file, dir);
}

bool gr_shown_ok(const char *typed, char *out, size_t n)
{
	const unsigned char *p = (const unsigned char *)typed;

	if (!typed || !out || !n) return false;
	title_text(typed, out, n);
	/* Typed and nothing kept: broken UTF-8, which title_text refuses (white
	 * space and control characters it drops, as an empty name) */
	while (*p && (*p <= 0x20 || *p == 0x7f)) p++;
	return !*p || out[0];
}

void gr_shown_plain(const char *folder, const char *file, const char *name, char *out, size_t n)
{
	if (!out || !n) return;
	if (!db_game_title(db_lib(), folder, file, out, n)) lib_title(name ? name : "", out, n);
}

gr_why gr_shown_set(const char *folder, const char *file, const char *name, const char *typed)
{
	char want[LIB_NAME], plain[LIB_NAME], had[LIB_NAME];

	if (!gr_shown_ok(typed, want, sizeof want)) return GR_BAD_NAME;
	if (!db_lib() || !folder || !file || !name) return GR_NOT_SAVED;
	/* What it shows with no name of the player's: an empty name, or that
	 * name typed again, is that one back */
	gr_shown_plain(folder, file, name, plain, sizeof plain);
	if (!strcmp(want, plain)) want[0] = '\0';
	db_user_title(db_lib(), folder, file, had, sizeof had);
	if (!strcmp(want, had)) return GR_SAME;
	return db_user_title_set(db_lib(), folder, file, want) ? GR_OK : GR_NOT_SAVED;
}

/* ---- the plan --------------------------------------------------------------- */

/* On the second card every look, open, rename and delete goes through
 * folders opened with no link followed (src/card2io.h) */
static bool exists(const char *p)
{
	struct stat st;

	return card2io_lstat(p, &st) == 0;
}

/* The same file under two names: a change of case on a card that ignores
 * case */
static bool same_file(const char *a, const char *b)
{
	struct stat x, y;

	return card2io_stat(a, &x) == 0 && card2io_stat(b, &y) == 0 && x.st_dev == y.st_dev &&
	       x.st_ino == y.st_ino;
}

/* A path, made from a format */
static bool fmt(char *out, size_t n, const char *f, ...)
{
	va_list ap;
	int w;

	va_start(ap, f);
	w = vsnprintf(out, n, f, ap);
	va_end(ap);
	return w >= 0 && (size_t)w < n;
}

/* A cache file's move: no refusal, the caller has looked */
static void cache_pair(gr_plan *p, const char *from, const char *to)
{
	snprintf(p->from[p->n], GD_PATH, "%s", from);
	snprintf(p->to[p->n], GD_PATH, "%s", to);
	p->copy[p->n] = false;
	p->n++;
}

static void too_long(gr_plan *p)
{
	if (p->why == GR_OK) p->why = GR_TOO_MANY;
}

/* What is kept beside `from` as maybe its own data (src/leftover.h) is named by
 * it, and goes along: under the old name nothing would know the two belong
 * together when either is removed */
static void kept_along(gr_plan *p, const char *from, const char *to)
{
	const char *lf = strrchr(from, '/'), *lt = strrchr(to, '/');
	char name[NAME_MAX + 1], a[GD_PATH], b[GD_PATH];
	int i, j = 1, own = p->n - 1;

	if (!lf || !lt) return;
	for (i = 1; leftover_kept_name(name, sizeof name, lf + 1, i); i++, j++) {
		if (!fmt(a, sizeof a, "%.*s/%s", (int)(lf - from), from, name)) { too_long(p); return; }
		if (!exists(a)) return;
		do {
			if (!leftover_kept_name(name, sizeof name, lt + 1, j) ||
			    !fmt(b, sizeof b, "%.*s/%s", (int)(lt - to), to, name)) { too_long(p); return; }
		} while (exists(b) && !same_file(a, b) && ++j);
		if (p->n >= GR_MAX) { p->why = GR_TOO_MANY; return; }
		cache_pair(p, a, b);
		p->after[p->n - 1] = (unsigned char)own;
	}
}

static void pair(gr_plan *p, const char *from, const char *to, bool copy, bool must)
{
	if (p->why != GR_OK) return;
	for (int i = 0; i < p->n; i++)
		if (!strcmp(p->from[i], from)) return;               /* once */
	if (!exists(from)) {
		if (must) { p->why = GR_GONE; snprintf(p->bad, sizeof p->bad, "%s", from); }
		return;
	}
	if (exists(to) && !same_file(from, to)) {
		p->why = GR_TAKEN;
		snprintf(p->bad, sizeof p->bad, "%s", to);
		return;
	}
	if (p->n >= GR_MAX) { p->why = GR_TOO_MANY; return; }
	snprintf(p->from[p->n], GD_PATH, "%s", from);
	snprintf(p->to[p->n], GD_PATH, "%s", to);
	p->copy[p->n] = copy;
	p->n++;
	if (!copy) kept_along(p, from, to);
}

/* ---- with Sync on: what stays under the old name -------------------------- */

/* Names every one of Sync's folders ignores (src/syncfolders.h) */
#define STAGE ".zyperos-new"

unsigned gr_synced(bool on, unsigned groups)
{
	if (!on) return 0;
	return (groups & (1u << SG_SAVES) ? GD_SYNC_SAVES : 0) | (groups & (1u << SG_STATES) ? GD_SYNC_STATES : 0) |
	       (groups & (1u << SG_GAMEOPTS) ? GD_SYNC_CHEATS : 0) | (groups & (1u << SG_LISTS) ? GD_SYNC_LISTS : 0);
}

/* The files that are one version of a game: they go together or not at all.
 * `with`: a clock, a picture or a language, which go with the others and say
 * nothing of their own */
typedef struct {
	char f[8][GD_PATH], t[8][GD_PATH];
	bool with[8];
	int  n;
} save_set;

static bool set_add(gr_plan *p, save_set *s, const char *f, const char *t, bool with)
{
	if (s->n >= 8 || snprintf(s->f[s->n], GD_PATH, "%s", f) >= GD_PATH ||
	    snprintf(s->t[s->n], GD_PATH, "%s", t) >= GD_PATH) { too_long(p); return false; }
	s->with[s->n++] = with;
	return true;
}

/* A file with something in it: an empty one is none, as Diatom has it */
static bool full(const char *path)
{
	struct stat st;

	return !card2io_stat(path, &st) && S_ISREG(st.st_mode) && st.st_size > 0;
}

/* The row of a file a rename left under its old name. It says how the file was
 * then, and under which name the game's own went on */
static bool left_key(const gr_plan *p, const char *path, char *out, size_t n)
{
	const size_t s = strlen(p->saves), t = strlen(p->states);

	if (!strncmp(path, p->saves, s) && path[s] == '/') return fmt(out, n, "renamed-left.save.%s", path + s + 1);
	if (!strncmp(path, p->states, t) && path[t] == '/') return fmt(out, n, "renamed-left.state.%s", path + t + 1);
	return false;
}

/* The file's size and a sum of its bytes (FNV-1a), and not
 * its time, which a handheld with a wrong clock can write twice */
static bool file_sum(const char *path, char *out, size_t n)
{
	unsigned long long h = 14695981039346656037ULL, size = 0;
	unsigned char b[16384];
	FILE *f = card2io_fopen(path, "rb");
	size_t got;
	bool ok;

	if (!f) return false;
	while ((got = fread(b, 1, sizeof b, f)) > 0) {
		for (size_t i = 0; i < got; i++) h = (h ^ b[i]) * 1099511628211ULL;
		size += got;
	}
	ok = !ferror(f);
	fclose(f);
	return ok && fmt(out, n, "%llu %016llx", size, h);
}

/* Whether the file at `path` is still what a rename left at `left`, when the
 * game went from there to `on` */
static bool as_left(const gr_plan *p, const char *path, const char *left, const char *on)
{
	char key[GD_PATH + 32], to[GD_PATH + 32], was[GD_PATH + 128], now[GD_PATH + 128], sum[64];

	return left_key(p, left, key, sizeof key) && left_key(p, on, to, sizeof to) &&
	       db_get_str(db_lib(), key, was, sizeof was, NULL) && file_sum(path, sum, sizeof sum) &&
	       fmt(now, sizeof now, "%s %s", sum, to) && !strcmp(was, now);
}

/* The same size and, for Syncthing (modTimeWindowS), the same time: other bytes
 * in its place would be no change to the other devices */
static bool looks_same(const char *a, const char *b)
{
	struct stat x, y;

	return !card2io_stat(a, &x) && !card2io_stat(b, &y) && x.st_size == y.st_size &&
	       llabs((long long)x.st_mtime - (long long)y.st_mtime) <= SYNCCONFL_WINDOW_S;
}

/* Whether `path` is still the file that was `was` when it was opened, not
 * written since */
static bool still(const char *path, const struct stat *was)
{
	struct stat st;

	return !card2io_stat(path, &st) && st.st_dev == was->st_dev && st.st_ino == was->st_ino &&
	       st.st_size == was->st_size && st.st_mtime == was->st_mtime;
}

/* Looked at as they are open, so what is compared is what was measured. The
 * answer can end in one of the names going, so a name that has another file by
 * the end is not the same */
static bool same_bytes(const char *a, const char *b)
{
	char x[16384], y[16384];
	struct stat p, q;
	FILE *f = card2io_fopen(a, "rb"), *g = f ? card2io_fopen(b, "rb") : NULL;
	size_t n;
	bool same = g && !fstat(fileno(f), &p) && !fstat(fileno(g), &q) && p.st_size == q.st_size;

	while (same && (n = fread(x, 1, sizeof x, f)) > 0) same = fread(y, 1, n, g) == n && !memcmp(x, y, n);
	same = same && !ferror(f) && still(a, &p) && still(b, &q);
	if (f) fclose(f);
	if (g) fclose(g);
	return same;
}

static bool taken(gr_plan *p, const char *path)
{
	p->why = GR_TAKEN;
	snprintf(p->bad, sizeof p->bad, "%s", path);
	return false;
}

static void carry_step(gr_plan *p, const char *from, const char *to, gr_carry how, gr_left left)
{
	if (p->why != GR_OK) return;
	if (p->n >= GR_MAX) { p->why = GR_TOO_MANY; return; }
	snprintf(p->from[p->n], GD_PATH, "%s", from);
	snprintf(p->to[p->n], GD_PATH, "%s", to);
	p->copy[p->n] = true;
	p->carry[p->n] = (unsigned char)how;
	p->left[p->n] = (unsigned char)left;
	p->n++;
}

/* Whether Sync holds the file, or waits for it (src/synchold.h): not known yet
 * to be the one that counts. The hold is in the shared folder it lies in */
static bool sync_holds(const char *path)
{
	char root[GD_PATH], *s;
	bool yes = false;
	int up;

	snprintf(root, sizeof root, "%s", path);
	for (up = 0; up < 4 && !yes && (s = strrchr(root, '/')) && s != root; up++) {
		const char *rel = path + (s - root) + 1;
		char *h;

		*s = '\0';
		h = synchold_load(root);
		yes = h && (synchold_holds(h, rel) || synchold_waits(h, rel));
		free(h);
	}
	return yes;
}

/* The steps for the files of `s`, `owned` when a game of the new name builds
 * them too; or the name is taken. True when the new name gets this game's own
 * (and what is kept beside a save goes with it) */
static bool carry_set(gr_plan *p, const save_set *s, bool owned, bool *one_game)
{
	/* clash: a file both have, with other bytes. back: all of the new name's
	 * are what an earlier rename of this game left. behind: all of this
	 * game's are, and the new name's were played since. strange: one the new
	 * name alone has, and no rename of this game left it there. That is this
	 * game's only where the save is the same one under both (one_game) */
	bool any = false, alias = false, there = false, extra = false, unsure = false, strange = false;
	bool clash = false, back = true, behind = true;
	int k, at = 0;

	if (p->why != GR_OK) return false;
	for (k = 0; k < s->n; k++) {
		const char *from = s->f[k], *to = s->t[k];
		const bool f = full(from), t = full(to), one = same_file(from, to);
		char tmp[GD_PATH + 8];

		any |= exists(from);
		alias |= one;
		if (sync_holds(from)) {
			p->why = GR_WAITS;
			snprintf(p->bad, sizeof p->bad, "%s", from);
			return false;
		}
		/* One that comes under the new name: another name will do */
		if (sync_holds(to)) return taken(p, to);
		if (one || !t) {
			if (f && !one && !s->with[k]) behind = false;
			/* What a power cut left of a save there: with none of its own the
			 * game would take that one */
			if (!f && !one && ext_is(to, "srm") && fmt(tmp, sizeof tmp, "%s.tmp", to) && full(tmp)) {
				if (!there) at = k;
				there = unsure = true;
			}
			continue;
		}
		if (!there) at = k;
		there = true;
		if (s->with[k]) {
			/* The language the Auto there was left in, where this one has none */
			if (!f && ext_is(to, "lang")) back = false;
			continue;
		}
		if (!f) {
			extra = true;
			strange |= !as_left(p, to, to, from);
			/* A save the power cut off: a start of the game puts it right,
			 * from what Diatom wrote beside it */
			snprintf(tmp, sizeof tmp, "%s.tmp", from);
			unsure |= exists(from) || (ext_is(from, "srm") && exists(tmp));
			continue;
		}
		if (same_bytes(from, to)) { *one_game |= !k; continue; }
		if (!clash) at = k;
		clash = true;
		if (!as_left(p, to, to, from) || looks_same(from, to)) back = false;
		if (!as_left(p, from, to, from)) behind = false;
	}
	/* Also for a game with no save of its own: it would play on the other's */
	if (there && !alias && (owned || unsure || (strange && !*one_game))) return taken(p, s->t[at]);
	if (!any) return false;
	/* A change of capitals alone, where the card has one name for both: one
	 * file, and Sync's own rule for the two spellings (src/synccase.h) */
	if (alias) {
		for (k = 0; k < s->n; k++) pair(p, s->f[k], s->t[k], false, false);
		return true;
	}
	if (extra) back = false;
	if (clash && !back && !behind) return taken(p, s->t[at]);
	for (k = 0; k < s->n; k++) {
		const char *from = s->f[k], *to = s->t[k];
		const bool f = full(from), t = full(to), same = f && t && same_bytes(from, to);

		if (!f || (clash && !back && !t)) continue;
		carry_step(p, from, to, !t ? GR_CARRY_COPY : clash && back && !same ? GR_CARRY_OVER : GR_CARRY_THERE,
		           s->with[k] ? GR_LEFT_NO : clash && !back && !same ? GR_LEFT_BEFORE : GR_LEFT_SAME);
	}
	return !clash || back;
}

/* A copy beside what stays, only where the new name has none */
static void pair_left(gr_plan *p, const char *from, const char *to)
{
	if (!exists(to) || same_file(from, to)) pair(p, from, to, !same_file(from, to), false);
}

/* The plan's steps from `n` on stay when step `after` does; 0 for none */
static void tie(gr_plan *p, int n, int after)
{
	for (; n < p->n; n++)
		if (!p->after[n]) p->after[n] = (unsigned char)after;
}

/* The battery save `from`, and then what Diatom keeps beside it: the files it
 * moved aside (diatom_save_aside), and its save that has no name yet, or that
 * it put under a hidden one for that. None of those is ever alone under the
 * new name. The step that moves the save, 0 when there is none */
static int save_pair(gr_plan *p, const char *from, const char *to, bool copy, int after)
{
	char a[GD_PATH], b[GD_PATH];
	int n = p->n, srm, beside, tmp;

	pair(p, from, to, copy, false);
	srm = p->n > n ? n : 0;
	tie(p, n, after);
	beside = p->n;
	for (int i = 1; i < DIATOM_SAVE_ASIDE_MAX; i++) {
		if (!diatom_save_aside(a, sizeof a, from, i) || !diatom_save_aside(b, sizeof b, to, i)) {
			too_long(p);
			return 0;
		}
		if (exists(a)) pair(p, a, b, copy, false);
	}
	if (!diatom_save_newer(a, sizeof a, from) || !diatom_save_newer(b, sizeof b, to)) { too_long(p); return 0; }
	pair(p, a, b, copy, false);
	if (!fmt(a, sizeof a, "%s.tmp", from) || !fmt(b, sizeof b, "%s.tmp", to)) { too_long(p); return 0; }
	tmp = p->n;
	pair(p, a, b, copy, false);
	if (p->n == tmp) tmp = 0;
	tie(p, beside, srm ? srm : after);
	return srm ? srm : tmp;
}

/* The same beside a save that stays with Sync on and whose copy the new name
 * has: copies too. The step of the save that has no name yet, 0 for none */
static int beside_left(gr_plan *p, const char *from, const char *to)
{
	char a[GD_PATH], b[GD_PATH];
	int n;

	for (int i = 1; i < DIATOM_SAVE_ASIDE_MAX; i++) {
		if (!diatom_save_aside(a, sizeof a, from, i) || !diatom_save_aside(b, sizeof b, to, i)) {
			too_long(p);
			return 0;
		}
		pair_left(p, a, b);
	}
	if (!diatom_save_newer(a, sizeof a, from) || !diatom_save_newer(b, sizeof b, to)) { too_long(p); return 0; }
	pair_left(p, a, b);
	if (!fmt(a, sizeof a, "%s.tmp", from) || !fmt(b, sizeof b, "%s.tmp", to)) { too_long(p); return 0; }
	n = p->n;
	pair_left(p, a, b);
	return p->n > n ? n : 0;
}

/* The installer's backups of files of one folder (gd_backups), each to its
 * file's new name with its ending */
typedef struct {
	gr_plan           *p;
	const char        *dir;
	const char *const *from, *const *to;
	const bool        *shared;
	bool               left;          /* what is here stays (Sync on) */
} bak_mv;

static void bak_pair(void *ctx, int which, const char *entry)
{
	const bak_mv *b = ctx;
	char a[GD_PATH], t[GD_PATH];

	if (!fmt(a, sizeof a, "%s/%s", b->dir, entry) ||
	    !fmt(t, sizeof t, "%s/%s%s", b->dir, b->to[which], entry + strlen(b->from[which]))) {
		too_long(b->p);
		return;
	}
	if (b->left) pair_left(b->p, a, t);
	else pair(b->p, a, t, b->shared[which], false);
}

static void backups_pair(gr_plan *p, bool on, const char *dir, const char *const *from,
                         const char *const *to, const bool *shared, bool left, int n)
{
	bak_mv b = { p, dir, from, to, shared, left };

	if (p->why != GR_OK || !on) return;
	if (gd_backups(dir, from, n, bak_pair, &b) < 0 && p->why == GR_OK) {
		p->why = GR_TOO_MANY;
		snprintf(p->bad, sizeof p->bad, "%s", dir);
	}
}

/* What the other games share with this one, as Delete Game holds them */
static bool shares_stem(const gd_other *o, int n, const char *stem)
{
	char s[LIB_NAME];

	for (int i = 0; i < n; i++) {
		stem_of(o[i].file, s, sizeof s);
		if (!strcasecmp(s, stem)) return true;
	}
	return false;
}

/* A game on the same shelf of the same stem (a .cue and a .chd): its
 * cheat file is this one's too (src/cheats.h names them by the stem) */
static bool shares_stem_in(const gd_other *o, int n, const char *folder, const char *stem)
{
	char s[LIB_NAME];

	for (int i = 0; i < n; i++) {
		if (strcmp(o[i].folder, folder)) continue;
		stem_of(o[i].file, s, sizeof s);
		if (!strcasecmp(s, stem)) return true;
	}
	return false;
}

static bool shares_name(const gd_other *o, int n, const char *folder, const char *name)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(o[i].folder, folder) && !strcasecmp(o[i].name, name)) return true;
	return false;
}

static bool shares_state(const gd_other *o, int n, const char *folder, const char *base)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(o[i].folder, folder) &&
		    !strcasecmp(gd_state_base(o[i].file, o[i].name, o[i].hooked), base))
			return true;
	return false;
}

static bool shares_file(const gd_other *o, int n, const char *folder, const char *rel)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(o[i].folder, folder) && !strcasecmp(o[i].file, rel)) return true;
	return false;
}

bool gr_plan_make(const gd_card *card, const gd_game *g, const gd_other *others, int nothers,
                  const char *typed, gr_plan *p)
{
	static const char *const SLOTS[] = { "auto", "1", "2", "3", "4", "5", "6", "undo" };
	static const char *const MEDIA[] = { "png", "mp4", "png.swap", "png.swap2", "png.kept", "png.kept2" };
	char to[LIB_NAME], romdir[GD_PATH], stem[LIB_NAME], ob[LIB_PATH], nb[LIB_PATH], a[GD_PATH], b[GD_PATH];
	char pre[LIB_PATH];
	const char *own, *slash, *core = g->core ? g->core : "";
	bool hooked = lib_shelf_hooked(g->exts), carried = false, one_game = false;
	const bool keep = card && (card->keep_saves & GD_SYNC_SAVES), keep_st = card && (card->keep_saves & GD_SYNC_STATES);
	const bool keep_ch = card && (card->keep_saves & GD_SYNC_CHEATS);
	size_t i;

	memset(p, 0, sizeof *p);
	p->why = GR_OK;
	if (!gr_name_ok(typed, to, sizeof to)) { p->why = GR_BAD_NAME; return false; }
	if (!card || !card->roms || !card->saves || !card->states || !g->folder || !g->tag ||
	    !g->file || !g->name || !(own = own_part(g->file, g->dir))) {
		p->why = GR_TOO_MANY;
		return false;
	}
	if (!strcmp(to, g->name)) { p->why = GR_SAME; return false; }
	if (!gr_renames(core, g->file, g->dir)) { p->why = GR_KEEPS_NAME; return false; }
	snprintf(p->roms, sizeof p->roms, "%s", card->roms);
	p->shared = card->keep_saves;
	snprintf(p->saves, sizeof p->saves, "%s", card->saves);
	snprintf(p->states, sizeof p->states, "%s", card->states);
	snprintf(p->folder, sizeof p->folder, "%s", g->folder);
	snprintf(p->file, sizeof p->file, "%s", g->file);
	snprintf(p->name, sizeof p->name, "%s", g->name);
	snprintf(p->new_name, sizeof p->new_name, "%s", to);
	if (!fmt(romdir, sizeof romdir, "%s/%s", card->roms, g->folder)) { too_long(p); return false; }
	/* The folder of games it is kept in stays as it is: "Rom Hacks/" of
	 * "Rom Hacks/Pokemon.gba", nothing at the top. Only the game's own part
	 * takes the name: its file, or the disc folder that is the game. */
	if (!fmt(pre, sizeof pre, "%.*s", (int)(own - g->file), g->file)) { too_long(p); return false; }
	slash = strchr(own, '/');

	/* Another game on the shelf by that name: the covers, the video and the
	 * achievement set would be its. Any case: the card ignores it. */
	for (int k = 0; k < nothers; k++)
		if (!strcmp(others[k].folder, g->folder) && !strcasecmp(others[k].name, to)) {
			p->why = GR_TAKEN;
			snprintf(p->bad, sizeof p->bad, "%s", others[k].file);
			return false;
		}

	/* 1. The game: its file, its extension kept, or the folder that is
	 * the game, the disc in it as it is */
	if (slash) {
		if (!fmt(p->new_file, sizeof p->new_file, "%s%s%s", pre, to, slash) ||
		    !fmt(a, sizeof a, "%s/%.*s", romdir, (int)(slash - g->file), g->file) ||
		    !fmt(b, sizeof b, "%s/%s%s", romdir, pre, to)) { too_long(p); return false; }
	} else {
		const char *ext = ext_of(own);

		if (!fmt(p->new_file, sizeof p->new_file, "%s%s%s%s", pre, to, ext ? "." : "", ext ? ext : "") ||
		    !fmt(a, sizeof a, "%s/%s", romdir, g->file) ||
		    !fmt(b, sizeof b, "%s/%s", romdir, p->new_file)) { too_long(p); return false; }
	}
	pair(p, a, b, false, true);
	if (p->why != GR_OK) return false;

	/* 2. A file of its own (no disc folder): what its format keeps beside it
	 * by its stem (a .ccd's image and subchannel, an .mds's data, the .sbi
	 * PCSX ReARMed reads beside a .cue), in the same folder of games; its
	 * saves flat in Saves/ by the stem, and OpenBOR's under its own */
	stem_of(g->file, stem, sizeof stem);
	snprintf(ob, sizeof ob, "%s", gd_state_base(g->file, g->name, hooked));
	snprintf(nb, sizeof nb, "%s", gd_state_base(p->new_file, to, hooked));
	/* Sync on: its save, its clock and its Auto, which are one version of it */
	if (keep || keep_st) {
		static const char *const EXT[] = { "srm", "rtc" }, *const AUTO[] = { "state", "png", "bmp", "lang", "rew" };
		save_set v = { .n = 0 };

		for (i = 0; keep && !slash && i < sizeof EXT / sizeof EXT[0]; i++)
			if (!fmt(a, sizeof a, "%s/%s/%s.%s", card->saves, g->folder, stem, EXT[i]) ||
			    !fmt(b, sizeof b, "%s/%s/%s.%s", card->saves, g->folder, to, EXT[i]) ||
			    !set_add(p, &v, a, b, i > 0)) { too_long(p); return false; }
		/* A save at the top of Saves/ alone, and one in the console's folder
		 * under the new name, which would be read first */
		if (keep && !slash && !full(v.f[0]) && full(v.t[0]) && fmt(a, sizeof a, "%s/%s.srm", card->saves, stem) &&
		    exists(a)) return taken(p, v.t[0]);
		for (i = 0; keep_st && strcmp(ob, nb) && i < sizeof AUTO / sizeof AUTO[0]; i++)
			if (!fmt(a, sizeof a, "%s/%s/%s.auto.%s", card->states, g->folder, ob, AUTO[i]) ||
			    !fmt(b, sizeof b, "%s/%s/%s.auto.%s", card->states, g->folder, nb, AUTO[i]) ||
			    !set_add(p, &v, a, b, i > 0)) { too_long(p); return false; }
		carried = carry_set(p, &v, (keep && !slash && shares_stem_in(others, nothers, g->folder, to)) ||
		                           (keep_st && strcmp(ob, nb) && shares_state(others, nothers, g->folder, nb)), &one_game);
		if (p->why != GR_OK) return false;
	}
	if (!slash) {
		static const struct { const char *ext, *with[2]; } SIDE[] = {
			{ "ccd", { "img", "sub" } }, { "mds", { "mdf", NULL } },
			{ "mdf", { "mds", NULL } },  { "cue", { "sbi", NULL } },
		};
		/* and a cartridge's clock beside its save, in both places, which
		 * Diatom keeps there too (src/syncd.c's syncd_save_dir reads both) */
		static const char *const FLAT[] = { "srm", "sav", "dsv", "rtc" };
		static const char *const SYS[] = { "srm", "rtc" };
		bool shared = shares_stem(others, nothers, stem);
		bool shared_in = shares_stem_in(others, nothers, g->folder, stem);
		char of[4][LIB_NAME + 8], nf[4][LIB_NAME + 8], dir[GD_PATH];
		const char *ofp[4], *nfp[4];
		bool sh[4];
		int read_first = 0, top = 0;

		for (i = 0; i < sizeof SIDE / sizeof SIDE[0]; i++) {
			if (!ext_is(g->file, SIDE[i].ext)) continue;
			for (int k = 0; k < 2 && SIDE[i].with[k]; k++) {
				char rel[LIB_PATH];

				if (!fmt(rel, sizeof rel, "%s%s.%s", pre, stem, SIDE[i].with[k]) ||
				    !fmt(a, sizeof a, "%s/%s", romdir, rel) ||
				    !fmt(b, sizeof b, "%s/%s%s.%s", romdir, pre, to, SIDE[i].with[k])) { too_long(p); return false; }
				pair(p, a, b, shares_file(others, nothers, g->folder, rel), false);
			}
		}
		/* Its saves in its system's folder of Saves/, where Sync keeps them
		 * and the handheld reads first (src/syncd.h's syncd_save_dir): a game
		 * of the same stem on this shelf alone shares them. Before the ones at
		 * the top of Saves/, which stay when it does: so the new name has the
		 * save the handheld reads first, or none, and never an older one alone */
		if (!fmt(dir, sizeof dir, "%s/%s", card->saves, g->folder)) { too_long(p); return false; }
		for (i = 0; i < sizeof SYS / sizeof SYS[0]; i++) {
			if (!fmt(a, sizeof a, "%s/%s.%s", dir, stem, SYS[i]) ||
			    !fmt(b, sizeof b, "%s/%s.%s", dir, to, SYS[i])) { too_long(p); return false; }
			if (keep) {
				if (!i && (carried || !full(b))) read_first = beside_left(p, a, b);
			} else if (!i) read_first = save_pair(p, a, b, shared_in, 0);
			else {
				int n = p->n;

				pair(p, a, b, shared_in, false);
				tie(p, n, read_first);
			}
			snprintf(of[i], sizeof of[i], "%s.%s", stem, SYS[i]);
			snprintf(nf[i], sizeof nf[i], "%s.%s", to, SYS[i]);
			ofp[i] = of[i];
			nfp[i] = nf[i];
			sh[i] = shared_in;
		}
		backups_pair(p, card->backups, dir, ofp, nfp, sh, keep, (int)(sizeof SYS / sizeof SYS[0]));
		for (i = 0; i < sizeof FLAT / sizeof FLAT[0]; i++) {
			if (!fmt(a, sizeof a, "%s/%s.%s", card->saves, stem, FLAT[i]) ||
			    !fmt(b, sizeof b, "%s/%s.%s", card->saves, to, FLAT[i])) { too_long(p); return false; }
			if (!i) top = save_pair(p, a, b, shared, read_first);
			else {
				int n = p->n;

				pair(p, a, b, shared, false);
				/* Its clock goes where the save does */
				if (!strcmp(FLAT[i], "rtc")) tie(p, n, top ? top : read_first);
			}
			snprintf(of[i], sizeof of[i], "%s.%s", stem, FLAT[i]);
			snprintf(nf[i], sizeof nf[i], "%s.%s", to, FLAT[i]);
			ofp[i] = of[i];
			nfp[i] = nf[i];
			sh[i] = shared;
		}
		/* and the installer's backups of each (gd_backups) */
		backups_pair(p, card->backups, card->saves, ofp, nfp, sh, false, (int)(sizeof FLAT / sizeof FLAT[0]));
		/* and the disc it was left on (diatom/src/lastdisc.h), in both
		 * places. It is no save: one the new name has already stays, and
		 * does not stop the rename */
		for (i = 0; i < 2; i++) {
			if (!fmt(a, sizeof a, "%s/%s.disc", i ? card->saves : dir, stem) ||
			    !fmt(b, sizeof b, "%s/%s.disc", i ? card->saves : dir, to)) { too_long(p); return false; }
			if (!exists(b) || same_file(a, b)) pair(p, a, b, i ? shared : shared_in, false);
		}
		if (ext_is(g->file, "pak") && strstr(core, "OpenBOR")) {
			static const char *const OB[] = { "sav", "hi", "scr", "cfg", "inp", "controls" };
			save_set v = { .n = 0 };

			for (i = 0; i < sizeof OB / sizeof OB[0]; i++) {
				if (!fmt(a, sizeof a, "%s/openbor/Saves/%s.%s", card->saves, stem, OB[i]) ||
				    !fmt(b, sizeof b, "%s/openbor/Saves/%s.%s", card->saves, to, OB[i])) {
					too_long(p);
					return false;
				}
				/* In a folder Sync shares too */
				if (!keep) pair(p, a, b, shared, false);
				else if (!set_add(p, &v, a, b, false)) return false;
			}
			carry_set(p, &v, shares_stem(others, nothers, to), &(bool){ false });
		}
	}

	/* 2b. A zipped DS game's copy DSperate unpacked, and its tag, in
	 * .dsperate beside the zip (src/dscache.h): so the next launch maps it
	 * at once, where under the old name it would be unpacked again and the
	 * old copy left until DSperate sweeps it. Only a cache, so a file under
	 * the new name (a copy of a game deleted elsewhere) does not refuse the
	 * rename: this copy stays behind then, and DSperate sweeps it, and
	 * rebuilds the other one, whose tag names another zip. */
	if (!slash && !strcmp(g->tag, "NDS") && dsc_image(romdir, g->file, a, sizeof a) &&
	    dsc_image(romdir, p->new_file, b, sizeof b)) {
		char ta[GD_PATH + 8], tb[GD_PATH + 8];

		snprintf(ta, sizeof ta, "%s.tag", a);
		snprintf(tb, sizeof tb, "%s.tag", b);
		if (exists(a) && (!exists(b) || same_file(a, b)) && (!exists(tb) || same_file(ta, tb)) &&
		    p->n + 2 <= GR_MAX) {
			cache_pair(p, a, b);
			if (exists(ta)) {
				p->ds_tag = p->n;
				cache_pair(p, ta, tb);
			}
		}
	}

	/* 3. Its states, their pictures and saved rewinds (.rew), the six slots, Auto and Undo Load's, and the
	 * language a DS game's Auto was left in: by the launch file's base, or
	 * a hooked shelf's folder name (gd_state_base) */
	if (strcmp(ob, nb)) {
		bool shared = shares_state(others, nothers, g->folder, ob);
		/* What a state has beside it: its picture, a .bmp from before
		 * (src/picname.h), and its saved rewind */
		static const char *const WITH[] = { "png", "bmp", "rew" };

		for (i = 0; i < sizeof SLOTS / sizeof SLOTS[0]; i++) {
			save_set v = { .n = 0 };
			/* Undo Load's is this card's alone: Sync leaves it out */
			const bool stays = keep_st && strcmp(SLOTS[i], "undo");

			if (keep_st && !i) continue;                 /* Auto: above */
			if (!fmt(a, sizeof a, "%s/%s/%s.%s.state", card->states, g->folder, ob, SLOTS[i]) ||
			    !fmt(b, sizeof b, "%s/%s/%s.%s.state", card->states, g->folder, nb, SLOTS[i]))
				{ too_long(p); return false; }
			if (!stays) pair(p, a, b, shared, false);
			else if (!set_add(p, &v, a, b, false)) return false;
			for (size_t w = 0; w < sizeof WITH / sizeof WITH[0]; w++) {
				if (!fmt(a, sizeof a, "%s/%s/%s.%s.%s", card->states, g->folder, ob, SLOTS[i], WITH[w]) ||
				    !fmt(b, sizeof b, "%s/%s/%s.%s.%s", card->states, g->folder, nb, SLOTS[i], WITH[w]))
					{ too_long(p); return false; }
				if (!stays) pair(p, a, b, shared, false);
				else if (!set_add(p, &v, a, b, true)) return false;
			}
			carry_set(p, &v, shares_state(others, nothers, g->folder, nb), &one_game);
		}
		if (!fmt(a, sizeof a, "%s/%s/%s.auto.lang", card->states, g->folder, ob) ||
		    !fmt(b, sizeof b, "%s/%s/%s.auto.lang", card->states, g->folder, nb)) { too_long(p); return false; }
		if (!keep_st) pair(p, a, b, shared, false);
		/* and the picture its card shows (card_frame_path in main.c), a .bmp
		 * from before too. It is no state: one the new name has already
		 * stays, and does not stop the rename. With Sync on the old name
		 * keeps its own, as it keeps its states */
		{
			static const char *const PIC[] = { "card.png", "card.bmp" };
			bool has = false;

			for (int go = 0; go < 2; go++)
				for (i = 0; i < 2; i++) {
					if (!fmt(a, sizeof a, "%s/%s/%s.%s", card->states, g->folder, ob, PIC[i]) ||
					    !fmt(b, sizeof b, "%s/%s/%s.%s", card->states, g->folder, nb, PIC[i])) { too_long(p); return false; }
					if (!go) has |= exists(b) && !same_file(a, b);
					else if (!has) pair(p, a, b, shared || keep_st, false);
				}
		}
		/* and the installer's backups of each state and picture */
		{
			enum { NS = 4 * (sizeof SLOTS / sizeof SLOTS[0]) };
			char os_[NS][LIB_PATH + 16], ns_[NS][LIB_PATH + 16], dir[GD_PATH];
			const char *osp[NS], *nsp[NS];
			bool sh[NS];

			for (i = 0; i < NS; i++) {
				const char *x = i % 4 ? WITH[i % 4 - 1] : "state";

				if (!fmt(os_[i], sizeof os_[i], "%s.%s.%s", ob, SLOTS[i / 4], x) ||
				    !fmt(ns_[i], sizeof ns_[i], "%s.%s.%s", nb, SLOTS[i / 4], x)) { too_long(p); return false; }
				osp[i] = os_[i];
				nsp[i] = ns_[i];
				sh[i] = shared;
			}
			if (!fmt(dir, sizeof dir, "%s/%s", card->states, g->folder)) { too_long(p); return false; }
			backups_pair(p, card->backups, dir, osp, nsp, sh, keep_st, NS);
		}
	}

	/* 4. Its cover and video snap, Before's cover, and its cached
	 * achievement set, by the name */
	{
		bool shared = shares_name(others, nothers, g->folder, g->name);

		for (i = 0; i < sizeof MEDIA / sizeof MEDIA[0]; i++) {
			if (!fmt(a, sizeof a, "%s/.media/%s.%s", romdir, g->name, MEDIA[i]) ||
			    !fmt(b, sizeof b, "%s/.media/%s.%s", romdir, to, MEDIA[i])) { too_long(p); return false; }
			pair(p, a, b, shared, false);
		}
		if (!fmt(a, sizeof a, "%s/.media/.before/%s.png", romdir, g->name) ||
		    !fmt(b, sizeof b, "%s/.media/.before/%s.png", romdir, to)) { too_long(p); return false; }
		pair(p, a, b, shared, false);
		if (!fmt(a, sizeof a, "%s/.cheevos/%s.set", romdir, g->name) ||
		    !fmt(b, sizeof b, "%s/.cheevos/%s.set", romdir, to)) { too_long(p); return false; }
		pair(p, a, b, shared, false);

		/* 5. EmulationStation's pictures and video named after it, and
		 * what its gamelist.xml entry names (src/esmedia.h) */
		p->nes = es_files(card->roms, g->folder, g->file, g->name, to, p->es_rel, p->es_to, GR_ES);
		for (int k = 0; k < p->nes; k++) {
			if (!fmt(a, sizeof a, "%s/%s", romdir, p->es_rel[k]) ||
			    !fmt(b, sizeof b, "%s/%s", romdir, p->es_to[k])) { too_long(p); return false; }
			pair(p, a, b, shared, false);
		}
	}

	/* 6. Its cheats (src/cheats.h, DESIGN.md 11.66), for a file of its own
	 * (a disc folder's discs keep their names): the player's file by the
	 * stem and by the file's name (NextUI's), and libretro's folder for it,
	 * in Cheats/<console>/. A stem another game of the shelf has keeps its
	 * file where it is, a copy going with this one, and with Sync on, when
	 * it shares Cheats/, every game does; libretro's folder then stays (a
	 * download gets it again) */
	if (card->cheats && !slash) {
		const char *ob_ = strrchr(g->file, '/'), *nb_ = strrchr(p->new_file, '/');
		bool shared = keep_ch || shares_stem_in(others, nothers, g->folder, stem);

		if (!fmt(a, sizeof a, "%s/%s/%s.cht", card->cheats, g->folder, stem) ||
		    !fmt(b, sizeof b, "%s/%s/%s.cht", card->cheats, g->folder, to)) { too_long(p); return false; }
		if (keep_ch) pair_left(p, a, b);
		else pair(p, a, b, shared, false);
		if (!fmt(a, sizeof a, "%s/%s/%s.cht", card->cheats, g->folder, ob_ ? ob_ + 1 : g->file) ||
		    !fmt(b, sizeof b, "%s/%s/%s.cht", card->cheats, g->folder, nb_ ? nb_ + 1 : p->new_file))
			{ too_long(p); return false; }
		if (keep_ch) pair_left(p, a, b);
		else pair(p, a, b, false, false);
		if (!shared) {
			if (!fmt(a, sizeof a, "%s/%s/.libretro/%s", card->cheats, g->folder, stem) ||
			    !fmt(b, sizeof b, "%s/%s/.libretro/%s", card->cheats, g->folder, to)) { too_long(p); return false; }
			pair(p, a, b, false, false);
		}
	}
	return p->why == GR_OK;
}

/* ---- running it --------------------------------------------------------------- */

static bool copy_file(const char *from, const char *to)
{
	char tmp[GD_PATH + 8], buf[65536];
	int in, out;
	ssize_t r;
	bool ok = true;

	if (snprintf(tmp, sizeof tmp, "%s.part", to) >= (int)sizeof tmp) return false;
	if ((in = card2io_open(from, O_RDONLY, 0)) < 0) return false;
	/* A part a power cut left may be `to`'s own data (src/leftover.h) */
	if (card2io_drop(tmp, to) || (out = card2io_open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
		close(in);
		return false;
	}
	while (ok && (r = read(in, buf, sizeof buf)) > 0)
		ok = write(out, buf, (size_t)r) == r;
	ok = ok && r == 0 && fsync(out) == 0;
	close(in);
	ok = close(out) == 0 && ok;
	if (ok && !exists(to)) ok = card2io_rename(tmp, to) == 0;
	else ok = false;
	if (!ok) card2io_unlink(tmp);
	return ok;
}

/* `from` to `to`, never over another file, as card2io_rename answers. A
 * change of case alone goes through a name of its own: on a card that ignores
 * case, `to` is `from`, and a rename onto it leaves the old spelling. */
static int move(const char *from, const char *to)
{
	if (same_file(from, to)) {
		char tmp[GD_PATH + 16];
		int out, in, r = -1;

		if (!strcmp(from, to)) return 0;
		if (snprintf(tmp, sizeof tmp, "%s.zyperos-rn", to) >= (int)sizeof tmp || exists(tmp))
			return -1;
		/* Written down first: a power cut between the two renames is
		 * finished at the next start (src/card2io.h) */
		if (card2io_recase_note(tmp)) return -1;
		if ((out = card2io_rename(from, tmp)) >= 0) {
			if ((in = card2io_rename(tmp, to)) >= 0) r = in || out;
			else card2io_rename(tmp, from);
		}
		card2io_recase_forget();
		return r;
	}
	if (exists(to)) return -1;
	return card2io_rename(from, to);
}

static void mkdir_for(const char *path)
{
	char d[GD_PATH], *s;

	snprintf(d, sizeof d, "%s", path);
	if ((s = strrchr(d, '/'))) { *s = '\0'; card2io_mkdir(d, 0755); }
}

/* The "archive " line of the tag at `tag` naming `zip` (by its realpath, as
 * DSperate writes it), written whole beside it and renamed into place. Only
 * a tag that names a zip already; anything else is left as it is. */
static void retag(const char *tag, const char *zip)
{
	char buf[8192], out[8192 + PATH_MAX + 16], real[PATH_MAX], tmp[GD_PATH + 16];
	const char *at, *end;
	size_t n;
	FILE *f;
	int w;

	if (!(f = card2io_fopen(tag, "rb"))) return;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = '\0';
	if (!(at = strstr(buf, "\narchive "))) return;
	at += strlen("\narchive ");
	if (!(end = strchr(at, '\n'))) return;
	if (!realpath(zip, real) && snprintf(real, sizeof real, "%s", zip) >= (int)sizeof real) return;
	w = snprintf(out, sizeof out, "%.*s%s%s", (int)(at - buf), buf, real, end);
	if (w < 0 || (size_t)w >= sizeof out ||
	    snprintf(tmp, sizeof tmp, "%s.zyperos-rn", tag) >= (int)sizeof tmp ||
	    card2io_drop(tmp, tag) || !(f = card2io_fopen(tmp, "wb")))
		return;
	{
		bool ok = fwrite(out, 1, (size_t)w, f) == (size_t)w;

		ok = fclose(f) == 0 && ok;
		if (!ok || card2io_rename(tmp, tag) != 0) card2io_unlink(tmp);
	}
}

/* The steps whose old name a rename before them took away: a kept name that
 * went along, a .tmp kept aside (card2io_tell) */
typedef struct { const gr_plan *p; bool taken[GR_MAX]; } taken_ctx;

static void taken_one(void *ctx, const char *path)
{
	taken_ctx *c = ctx;

	for (int i = 0; i < c->p->n; i++)
		if (!strcmp(c->p->from[i], path)) c->taken[i] = true;
}

/* Step `i` of the plan, as move() answers; `taken` when its file was moved
 * already */
static int step(const gr_plan *p, int i, bool taken)
{
	char owner[NAME_MAX + 1], name[NAME_MAX + 1], to[GD_PATH];
	const char *slash;
	struct stat st;
	int nth;

	/* Gone: taken away by a rename before this one, or deleted */
	if (card2io_lstat(p->from[i], &st)) return errno == ENOENT && taken ? 0 : -1;
	/* A kept name's planned place may be taken by one that went along: then
	 * the next free one */
	slash = strrchr(p->to[i], '/');
	if (!slash || !(nth = leftover_kept_nth(slash + 1, owner, sizeof owner)) || !exists(p->to[i]) ||
	    same_file(p->from[i], p->to[i]))
		return move(p->from[i], p->to[i]);
	while (leftover_kept_name(name, sizeof name, owner, ++nth)) {
		if (!fmt(to, sizeof to, "%.*s/%s", (int)(slash - p->to[i]), p->to[i], name)) break;
		if (!exists(to)) return move(p->from[i], to);
	}
	return -1;
}

/* Whether step `i`, tied to one that answered `r`, stays. Not written out is
 * not moved yet, since a cut can put it back. A kept name goes where its save
 * is, and stays only when the save did */
static bool held(const gr_plan *p, int i, int r)
{
	char owner[NAME_MAX + 1];
	const char *slash = strrchr(p->from[i], '/');

	return r < 0 || (r > 0 && !(slash && leftover_kept_nth(slash + 1, owner, sizeof owner)));
}

/* The folder `path` is in, open, and its last part in *leaf: no link followed
 * on the second card (src/card2io.h) */
static int folder_open(const char *path, const char **leaf)
{
	char dir[GD_PATH + 16];
	DIR *d;
	int fd;

	if (!card2io_rel(path)) return safemove_folder(path, leaf);
	*leaf = base_of(path);
	if (!fmt(dir, sizeof dir, "%.*s", (int)(*leaf - path) - 1, path) || !(d = card2io_opendir(dir))) return -1;
	fd = fcntl(dirfd(d), F_DUPFD_CLOEXEC, 0);
	closedir(d);
	return fd;
}

/* ---- with Sync on: the copies, before anything moves ---------------------- */

static bool carries(const gr_plan *p, int i) { return p->carry[i] == GR_CARRY_COPY || p->carry[i] == GR_CARRY_OVER; }

/* The file open at `in` copied to `stage`, a leftover of `to` or free, written
 * out and with its file's own time: a save as old as the one it copies (Sync
 * and the pages of older saves go by it, and an Auto by the time of its save) */
static bool stage_copy(int in, const char *stage, const char *to)
{
	const char *leaf;
	char buf[65536];
	struct stat st;
	int out = -1, dir, err;
	ssize_t got = 0, put;
	bool ok = true;

	/* One that a power cut left can be `to`'s own data (src/leftover.h) */
	if (in < 0 || fstat(in, &st) || lseek(in, 0, SEEK_SET) || (dir = folder_open(stage, &leaf)) < 0) return false;
	if (leftover_drop_at(dir, leaf, dir, base_of(to)) ||
	    (out = openat(dir, leaf, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644)) < 0) {
		close(dir);
		return false;
	}
	while (ok && (got = read(in, buf, sizeof buf)) > 0) {
		ok = (put = write(out, buf, (size_t)got)) == got;
		if (!ok && put >= 0) errno = ENOSPC;     /* the end of the room */
	}
	{
		struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };

		ok = ok && !got && !futimens(out, t) && !fsync(out);
	}
	err = errno;
	ok = !close(out) && ok;
	if (!ok) unlinkat(dir, leaf, 0);
	close(dir);
	errno = err;
	return ok;
}

/* The older copies of the folder that Sync shares and `path` is in:
 * Saves/<console>/.stversions, and .stversions/<console> of the states */
static bool older_dir(const gr_plan *p, const char *path, char *vdir, size_t n)
{
	const size_t s = strlen(p->saves), t = strlen(p->states);
	const char *slash = strrchr(path, '/'), *top;

	if (!slash) return false;
	if (!strncmp(path, p->states, t) && path[t] == '/')
		return fmt(vdir, n, "%s/.stversions%.*s", p->states, (int)(slash - path - t), path + t);
	if (strncmp(path, p->saves, s) || path[s] != '/' || !(top = strchr(path + s + 1, '/'))) return false;
	return fmt(vdir, n, "%.*s/.stversions%.*s", (int)(top - path), path, (int)(slash - top), top);
}

/* What the copies did, for the way back: how far they came, and each file one
 * went over, open */
typedef struct {
	int  put, held[GR_MAX];
	bool full;           /* the card, or the renames' list, had no room */
} carried_to;

/* `kept`, whole in the older copies' folder `vdir`, becomes one of `file`'s
 * there, under a name nothing has: with the time in it twice, so to Syncthing
 * it is a version beside no other and stays its 30 days (src/syncolder.h).
 * GR_NAME_MAX leaves the room for both. As every file of the player's
 * (src/card2io.h): a cut inside the rename can leave both names on one data */
static bool older_put(const char *vdir, const char *kept, const char *file)
{
	char once[SYNCCONFL_NAME + 32], vname[SYNCCONFL_NAME + 48], path[GD_PATH + 16];
	const char *from;
	int at = folder_open(kept, &from), r = SAFEMOVE_NOT;
	time_t now = time(NULL);

	if (at < 0) return false;
	for (int k = 0; k < 60; k++) {
		syncolder_name(file, now + k, once, sizeof once);
		syncolder_name(once, now + k, vname, sizeof vname);
		if (!fmt(path, sizeof path, "%s/%s", vdir, vname)) break;
		r = card2io_move_at(at, from, kept, at, vname, path, false);
		if (r != SAFEMOVE_NOT || errno != EEXIST) break;
	}
	close(at);
	return r == SAFEMOVE_DONE;
}

/* `kept` in the older copies' folder, left by a power cut inside the rename
 * that gave it its name there, can be the data of one of `file`'s older copies
 * (src/leftover.h): kept aside then, never written over */
static bool older_spare(const char *kept, const char *file)
{
	const char *dot = strrchr(file, '.'), *leaf;
	const size_t n = dot ? (size_t)(dot - file) : strlen(file);
	const int at = folder_open(kept, &leaf);
	DIR *d = at < 0 ? NULL : fdopendir(at);
	struct dirent *e;
	struct stat st;
	int r = 0, err;

	if (!d) {
		if (at >= 0) close(at);
		return false;
	}
	if (fstatat(at, leaf, &st, AT_SYMLINK_NOFOLLOW)) r = errno == ENOENT ? 1 : -1;
	while (!r) {
		errno = 0;
		if (!(e = readdir(d))) { r = errno ? -1 : 1; break; }
		if (!strncmp(e->d_name, file, n) && e->d_name[n] == '~') r = leftover_spare_at(at, leaf, at, e->d_name);
	}
	err = errno;
	closedir(d);
	errno = err;
	return r > 0;
}

/* The staged copy of step `i` into its place. Over a file: a copy of that one
 * is in the older copies first, so the name has a whole file at any moment;
 * and only when it is still the one the plan saw, and not one Sync brought */
static bool carry_put(const gr_plan *p, int i, carried_to *c)
{
	const char *from, *to = base_of(p->to[i]);
	char stage[GD_PATH + 16], kept[GD_PATH + 16], vdir[GD_PATH];
	struct stat a, b;
	int at, r;
	bool over = false;

	snprintf(stage, sizeof stage, "%s" STAGE, p->to[i]);
	if (p->carry[i] == GR_CARRY_OVER) {
		if ((c->held[i] = card2io_open(p->to[i], O_RDONLY | O_NOFOLLOW | O_CLOEXEC, 0)) < 0 ||
		    !older_dir(p, p->to[i], vdir, sizeof vdir) ||
		    !fmt(kept, sizeof kept, "%s/%s" STAGE, vdir, to)) return false;
		mkdir_for(vdir);
		mkdir_for(kept);
		if (!older_spare(kept, to) || !stage_copy(c->held[i], kept, p->to[i])) {
			c->full = errno == ENOSPC;
			return false;
		}
		if (p->left[i] != GR_LEFT_NO && !as_left(p, kept, p->to[i], p->from[i])) {
			card2io_unlink(kept);
			return false;
		}
		if (!older_put(vdir, kept, to)) {
			c->full = card2io_list_full();
			card2io_unlink(kept);
			return false;
		}
		if (fstat(c->held[i], &a) || card2io_stat(p->to[i], &b) || a.st_ino != b.st_ino || a.st_size != b.st_size ||
		    a.st_mtime != b.st_mtime) return false;
		over = true;
	} else if (!card2io_stat(p->to[i], &b) && !b.st_size) over = true;      /* an empty one is none */
	if ((at = folder_open(stage, &from)) < 0) return false;
	/* As every file of the player's (src/card2io.h): the one it goes over may
	 * have its data under a kept name too */
	r = card2io_move_at(at, from, stage, at, to, p->to[i], over);
	close(at);
	if (r != SAFEMOVE_NOT) c->put = i + 1;
	else c->full = card2io_list_full();
	return r == SAFEMOVE_DONE;
}

static void carry_close(const gr_plan *p, carried_to *c)
{
	for (int i = 1; i < p->n; i++)
		if (c->held[i] >= 0) close(c->held[i]);
}

/* The new name as it was: the copies gone, and what one went over back */
static void carry_back(const gr_plan *p, carried_to *c)
{
	char stage[GD_PATH + 16];

	for (int i = 1; i < p->n; i++) {
		if (!carries(p, i)) continue;
		snprintf(stage, sizeof stage, "%s" STAGE, p->to[i]);
		if (i >= c->put) card2io_unlink(stage);
		else if (c->held[i] < 0) card2io_unlink(p->to[i]);
		else if (stage_copy(c->held[i], stage, p->to[i])) {
			const char *from;
			int at = folder_open(stage, &from);

			if (at < 0) continue;
			card2io_move_at(at, from, stage, at, base_of(p->to[i]), p->to[i], true);
			close(at);
		}
	}
}

/* The saves and states that stay, copied to the new name: every copy whole
 * beside its place first, so a card with no room or a power cut leaves the old
 * name as it was and never half a file under the new one */
static bool gr_saves_carry(const gr_plan *p, carried_to *c)
{
	char stage[GD_PATH + 16];
	bool ok = true;

	c->put = 0;
	c->full = false;
	for (int i = 0; i < GR_MAX; i++) c->held[i] = -1;
	for (int i = 1; i < p->n && ok; i++) {
		int in;

		if (!carries(p, i)) continue;
		snprintf(stage, sizeof stage, "%s" STAGE, p->to[i]);
		in = card2io_open(p->from[i], O_RDONLY | O_CLOEXEC, 0);
		ok = stage_copy(in, stage, p->to[i]);
		if (!ok) c->full = errno == ENOSPC;
		if (in >= 0) close(in);
	}
	for (int i = 1; i < p->n && ok; i++)
		if (carries(p, i)) ok = carry_put(p, i, c);
	return ok;
}

/* What the library says of each file left under the old name (as_left): only
 * where the new name has its bytes, or what came after them. Any other says
 * nothing, and a later rename to that name takes it for a save of its own */
static void carry_rows(const gr_plan *p)
{
	char at[GD_PATH + 32], on[GD_PATH + 32], v[GD_PATH + 128], a[64], b[64];

	db_begin(db_lib());
	for (int i = 1; i < p->n; i++) {
		bool say;

		if (p->left[i] == GR_LEFT_NO || !left_key(p, p->from[i], at, sizeof at) ||
		    !left_key(p, p->to[i], on, sizeof on)) continue;
		if (p->left[i] == GR_LEFT_BEFORE)
			say = as_left(p, p->from[i], p->to[i], p->from[i]) && file_sum(p->from[i], a, sizeof a);
		else
			say = file_sum(p->from[i], a, sizeof a) && file_sum(p->to[i], b, sizeof b) && !strcmp(a, b);
		db_del(db_lib(), on);
		if (say && fmt(v, sizeof v, "%s %s", a, on)) db_set_str(db_lib(), at, v);
		else db_del(db_lib(), at);
	}
	db_commit(db_lib());
}

void gr_plan_run(const gr_plan *p, gr_done *d)
{
	/* What each step's move answered, as move() does; -1 when it was held */
	signed char went[GR_MAX] = { 0 };
	taken_ctx c = { p, { false } };
	carried_to carried;

	memset(d, 0, sizeof *d);
	if (p->why != GR_OK || p->n <= 0) return;
	/* Before the renames' list: a cut in the copies has no rename to finish */
	if (!gr_saves_carry(p, &carried)) {
		d->full = carried.full;
		carry_back(p, &carried);
		carry_close(p, &carried);
		d->failed = 1;
		return;
	}
	const char *was[GR_MAX], *will[GR_MAX];
	int k = 0;

	for (int i = 0; i < p->n; i++)
		if (!p->copy[i]) { was[k] = p->from[i]; will[k] = p->to[i]; k++; }
	/* The renames' lines in one write (src/card2io.h) */
	if (card2io_many(was, will, k)) {
		d->full = card2io_list_full();
		carry_back(p, &carried);
		carry_close(p, &carried);
		d->failed = 1;
		return;
	}
	card2io_tell(taken_one, &c);
	/* Each step is on the card before the next starts (src/safemove.h) */
	int r = move(p->from[0], p->to[0]);

	d->game_moved = r >= 0;
	if (!d->game_moved) {
		d->full = card2io_list_full();
		card2io_tell(NULL, NULL);
		card2io_many_done();
		carry_back(p, &carried);
		carry_close(p, &carried);
		d->failed = 1;
		return;
	}
	carry_close(p, &carried);
	carry_rows(p);
	if (r) d->unsynced++;
	for (int i = 1; i < p->n; i++) {
		if (p->carry[i]) { d->copied += carries(p, i); continue; }
		if (p->after[i] && held(p, i, went[p->after[i]])) { went[i] = -1; d->failed++; continue; }
		mkdir_for(p->to[i]);
		r = p->copy[i] ? (copy_file(p->from[i], p->to[i]) ? 0 : -1) : step(p, i, c.taken[i]);
		went[i] = (signed char)r;
		if (r < 0) d->failed++;
		else if (p->copy[i]) d->copied++;
		else d->moved++;
		if (r > 0) d->unsynced++;
	}
	card2io_tell(NULL, NULL);
	card2io_many_done();
	/* The DS copy's tag names its zip by its whole path (DSperate's
	 * make_tag: realpath of the zip): the new one now, or DSperate would
	 * take the copy for another zip's and unpack the game again. Its other
	 * lines (the zip's size and time, the entry's name, CRC and size) are
	 * the same after a rename. */
	if (p->ds_tag > 0) retag(p->to[p->ds_tag], p->to[0]);
	/* gamelist.xml's entry, with what moved of its */
	d->es_list = es_list_rename(p->roms, p->folder, p->file, p->name, p->new_file,
	                            (char (*)[ES_PATH])p->es_rel, (char (*)[ES_PATH])p->es_to, p->nes);
}

/* ---- the library -------------------------------------------------------------- */

/* What a game has by its system and launch path, "<name>.<tag>.<file>" in the
 * library's settings: its Pak, buttons, D-pad as Stick, hotkeys, Rumble, Left
 * Stick as D-pad, cheats and achievements' pop-ups (src/hkstore.h,
 * src/rumble.h, src/lstick.h, src/cheats.h, src/cheevos.h).
 * "fav.<tag>\t<file>" and the sessions beside them, and its Core choice in
 * the device's (gr_follow_core) */
static const char *const PER_GAME[] = { "pak", "map", "stick", "hotkeys", "hotkeys2", "rumble", "lstick", "rate", "n64timing",
                                        "cheats", "cheats-asked", "cheats-crash", CHV_UNLOCK_POPUPS_KEY };
#define PER_GAME_N ((int)(sizeof PER_GAME / sizeof PER_GAME[0]))

/* Whether Sync, sharing `shared`, sends the row `key` to the other devices
 * (src/syncgroups.c, src/synclists.h) */
static bool row_shared(const char *key, unsigned shared)
{
	if (!strncmp(key, "fav.", 4)) return shared & GD_SYNC_LISTS;
	return (!strncmp(key, "cheats.", 7) || !strncmp(key, "core.", 5)) && (shared & GD_SYNC_CHEATS);
}

/* The mark beside a row that a rename leaves under the name before (DB_LEFT_ROW).
 * It tells that row from one that another device's game of the name has, which
 * no rename here may take away */
static bool stayed(db *d, const char *key)
{
	char k[LIB_PATH * 2 + 96];

	snprintf(k, sizeof k, DB_LEFT_ROW "%s", key);
	return db_has(d, k);
}

static void stayed_set(db *d, const char *key, bool on)
{
	char k[LIB_PATH * 2 + 96];

	snprintf(k, sizeof k, DB_LEFT_ROW "%s", key);
	if (on) db_set_str(d, k, "1");
	else if (db_has(d, k)) db_del(d, k);
}

/* The row `a` as `b`. One that Sync shares stays as `a` too. With no `a`
 * there, a `b` that an earlier rename left goes: the player has taken it off
 * since. True when there was one */
static bool row_follow(db *d, const char *a, const char *b, unsigned shared)
{
	const bool stays = row_shared(a, shared);
	bool had = db_has(d, a);

	if (!row_shared(a, ~0u) || !strcmp(a, b)) return db_key_move(d, a, b);
	if (had) {
		/* The marks first: a cut then never leaves `b` this game's and marked */
		stayed_set(d, a, stays);
		stayed_set(d, b, false);
		had = stays ? db_key_copy(d, a, b) : db_key_move(d, a, b);
	} else if (stayed(d, b)) {
		db_del(d, b);
		stayed_set(d, b, false);
	}
	return had;
}

typedef struct key_row { char key[LIB_PATH + 128]; int of; struct key_row *next; } key_row;
typedef struct { const gr_keyed *m; int n; key_row *head; } sess_ctx;

/* The tag and file of "sess.<start>.<t0>.<tag>\t<file>" (stats.c) */
static bool sess_parts(const char *key, const char **tag, size_t *tl, const char **file)
{
	const char *dot = strchr(key + strlen("sess."), '.'), *tab;

	if (!dot || !(dot = strchr(dot + 1, '.')) || !(tab = strchr(dot + 1, '\t'))) return false;
	*tag = dot + 1;
	*tl = (size_t)(tab - dot - 1);
	*file = tab + 1;
	return true;
}

static bool sess_row(const char *key, const char *value, void *ctx)
{
	sess_ctx *c = ctx;
	const char *tag, *file;
	size_t tl;
	key_row *r;
	int i;

	(void)value;
	if (!sess_parts(key, &tag, &tl, &file)) return true;
	for (i = 0; i < c->n; i++)
		if (strlen(c->m[i].tag) == tl && !strncmp(tag, c->m[i].tag, tl) && !strcmp(file, c->m[i].file))
			break;
	if (i == c->n) return true;
	if (!(r = malloc(sizeof *r))) return false;
	snprintf(r->key, sizeof r->key, "%s", key);
	r->of = i;
	r->next = c->head;
	c->head = r;
	return true;
}

int gr_follow_many(const gr_keyed *m, int n)
{
	char a[LIB_PATH * 2 + 64], b[LIB_PATH * 2 + 64];
	sess_ctx c = { m, n, NULL };
	bool fav = false;
	key_row *r;
	int moved = 0;

	if (!db_lib() || !m || n <= 0) return 0;
	for (int i = 0; i < n; i++) {
		const bool was = fav_is(m[i].tag, m[i].file);

		snprintf(a, sizeof a, "fav.%s\t%s", m[i].tag, m[i].file);
		if (m[i].aside) {
			if (was) {
				db_aside(db_lib(), m[i].aside, a);
				fav_forget(m[i].tag, m[i].file);
			}
		} else if (strcmp(m[i].file, m[i].new_file)) {
			/* As row_follow, on the favorites in memory */
			const bool there = fav_is(m[i].tag, m[i].new_file);
			bool stays = was && row_shared(a, m[i].shared);

			snprintf(b, sizeof b, "fav.%s\t%s", m[i].tag, m[i].new_file);
			if (was && !stays) fav_forget(m[i].tag, m[i].file);
			if (was && !there && !fav_toggle(m[i].tag, m[i].new_file) && stays) {
				/* No room for both: the game that is here */
				stays = false;
				fav_forget(m[i].tag, m[i].file);
				fav_toggle(m[i].tag, m[i].new_file);
			}
			if (!was && there && stayed(db_lib(), b)) {
				fav_forget(m[i].tag, m[i].new_file);
				fav = true;
			}
			if (was) stayed_set(db_lib(), a, stays);
			stayed_set(db_lib(), b, false);
		}
		if (was) {
			fav = true;
			moved++;
		}
		for (int k = 0; k < PER_GAME_N; k++) {
			snprintf(a, sizeof a, "%s.%s.%s", PER_GAME[k], m[i].tag, m[i].file);
			if (m[i].aside) {
				moved += db_aside(db_lib(), m[i].aside, a);
				continue;
			}
			snprintf(b, sizeof b, "%s.%s.%s", PER_GAME[k], m[i].tag, m[i].new_file);
			moved += row_follow(db_lib(), a, b, m[i].shared);
		}
	}
	if (fav) fav_save();
	/* Collected first, then moved: the listing does not see its own writes.
	 * One pass over the sessions, however many games move */
	db_each_prefix(db_lib(), "sess.", sess_row, &c);
	while ((r = c.head)) {
		size_t keep = strlen(r->key) - strlen(m[r->of].file);

		c.head = r->next;
		if (m[r->of].aside) {
			moved += db_aside(db_lib(), m[r->of].aside, r->key);
		} else {
			snprintf(b, sizeof b, "%.*s%s", (int)keep, r->key, m[r->of].new_file);
			moved += db_key_move(db_lib(), r->key, b);
		}
		free(r);
	}
	return moved;
}

void gr_follow_core(const char *tag, const char *file, const char *new_file, unsigned shared)
{
	char a[LIB_PATH + 64], b[LIB_PATH + 64];

	if (!db_dev()) return;
	snprintf(a, sizeof a, "core.%s.%s", tag, file);
	snprintf(b, sizeof b, "core.%s.%s", tag, new_file);
	row_follow(db_dev(), a, b, shared);
}

void gr_core_aside(const char *why, const char *tag, const char *file)
{
	char a[LIB_PATH + 64];

	snprintf(a, sizeof a, "core.%s.%s", tag, file);
	db_aside(db_dev(), why, a);
}

typedef struct {
	db *d;
	const char *why, *file, *new_file;
	unsigned shared;
} back_ctx;

static void a_row_back(const char *key, const char *value, void *ctx)
{
	back_ctx *c = ctx;
	char to[LIB_PATH * 2 + 64];
	size_t n = strlen(key), f = strlen(c->file);

	/* Every key ends with the launch path */
	if (strncmp(key, "coll.", 5) && n >= f && !strcmp(key + n - f, c->file) &&
	    snprintf(to, sizeof to, "%.*s%s", (int)(n - f), key, c->new_file) < (int)sizeof to) {
		const bool other = strcmp(key, to) && row_shared(key, ~0u), both = other && row_shared(key, c->shared);

		/* Aside, it was not told as taken away (db_aside_has); back, it is under both.
		 * The old name's first: a finish cut in between finds it there. The
		 * one aside goes over what is under the new name, as row_follow */
		if (both) stayed_set(c->d, key, true);
		if (both && !db_has(c->d, key)) db_set_str(c->d, key, value);
		if (both || (other && stayed(c->d, to))) db_del(c->d, to);
		if (other) stayed_set(c->d, to, false);
		db_aside_back(c->d, c->why, key, to);
	} else
		db_aside_back(c->d, c->why, key, NULL);
}

void gr_bring_back(db *d, const char *why, const char *tag, const char *file, const char *new_file,
                   unsigned shared)
{
	static const char *const SHARED[] = { "fav.%s\t%s", "cheats.%s.%s", "core.%s.%s" };
	back_ctx c = { d, why, file, new_file, shared };
	char a[LIB_PATH + 64], b[LIB_PATH + 64];

	/* One it did not have, as row_follow. A row that is under the old name
	 * and not aside came since, or a finish that was cut put it there */
	for (size_t i = 0; tag && strcmp(file, new_file) && i < sizeof SHARED / sizeof SHARED[0]; i++) {
		snprintf(a, sizeof a, SHARED[i], tag, file);
		snprintf(b, sizeof b, SHARED[i], tag, new_file);
		if (db_has(d, a) || db_aside_has(d, a) || !stayed(d, b)) continue;
		db_del(d, b);
		stayed_set(d, b, false);
	}

	db_aside_each(d, why, a_row_back, &c);
}

typedef struct {
	const char *tag;
	size_t skip;                 /* the key's bytes before the file */
	void (*fn)(const char *file, void *ctx);
	void *ctx;
} kept_ctx;

static bool kept_key(const char *key, const char *value, void *ctx)
{
	kept_ctx *c = ctx;

	(void)value;
	c->fn(key + c->skip, c->ctx);
	return true;
}

static bool kept_session(const char *key, const char *value, void *ctx)
{
	kept_ctx *c = ctx;
	const char *tag, *file;
	size_t tl;

	(void)value;
	if (sess_parts(key, &tag, &tl, &file) && strlen(c->tag) == tl && !strncmp(tag, c->tag, tl))
		c->fn(file, c->ctx);
	return true;
}

void gr_stayed_files(const char *tag, void (*fn)(const char *file, void *ctx), void *ctx)
{
	kept_ctx c = { tag, 0, fn, ctx };
	char p[128];

	c.skip = (size_t)snprintf(p, sizeof p, DB_LEFT_ROW "cheats.%s.", tag);
	db_each_prefix(db_lib(), p, kept_key, &c);
	c.skip = (size_t)snprintf(p, sizeof p, DB_LEFT_ROW "fav.%s\t", tag);
	db_each_prefix(db_lib(), p, kept_key, &c);
	c.skip = (size_t)snprintf(p, sizeof p, DB_LEFT_ROW "core.%s.", tag);
	db_each_prefix(db_dev(), p, kept_key, &c);
}

void gr_kept_files(const char *tag, const char *folder, void (*fn)(const char *file, void *ctx),
                   void *ctx)
{
	kept_ctx c = { tag, 0, fn, ctx };
	char p[128];

	for (int k = 0; k < PER_GAME_N; k++) {
		c.skip = (size_t)snprintf(p, sizeof p, "%s.%s.", PER_GAME[k], tag);
		db_each_prefix(db_lib(), p, kept_key, &c);
	}
	c.skip = (size_t)snprintf(p, sizeof p, "fav.%s\t", tag);
	db_each_prefix(db_lib(), p, kept_key, &c);
	c.skip = (size_t)snprintf(p, sizeof p, "core.%s.", tag);
	db_each_prefix(db_dev(), p, kept_key, &c);
	db_each_prefix(db_lib(), "sess.", kept_session, &c);
	db_game_files(db_lib(), folder, fn, ctx);
}

int gr_follow(const char *folder, const char *tag, const char *file, const char *name,
              const char *new_file, const char *new_name, unsigned shared)
{
	char a[LIB_PATH * 2 + 64], b[LIB_PATH * 2 + 64];
	int n = 0;

	if (!db_lib() || !folder || !tag || !file || !name || !new_file || !new_name) return 0;
	if (db_game_move(db_lib(), folder, file, new_file)) n++;
	{
		gr_keyed one = { tag, file, new_file, NULL, shared };

		n += gr_follow_many(&one, 1);
	}
	gr_follow_core(tag, file, new_file, shared);
	snprintf(a, sizeof a, "artsrc.%s/%s", folder, name);
	snprintf(b, sizeof b, "artsrc.%s/%s", folder, new_name);
	n += db_key_move(db_lib(), a, b);
	snprintf(a, sizeof a, "artbefore.%s/%s", folder, name);
	snprintf(b, sizeof b, "artbefore.%s/%s", folder, new_name);
	n += db_key_move(db_lib(), a, b);
	return n;
}
