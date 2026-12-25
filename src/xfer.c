/* SPDX-License-Identifier: GPL-3.0-only */
/* See xfer.h for why every path the browser sends comes through here. */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "xfer.h"

#include "i18n.h"

static xfer_root g_roots[9];
static str_id    g_label[9];        /* each root's label, as a string's ID */
static int       g_nroots;
static char      g_card_dir[XFER_PATH_MAX];   /* the system card's top */

/* The second card (xfer_set_card2, xfer_card2_set) */
static char       g_card2_mount[XFER_PATH_MAX];
static bool     (*g_card2_known)(const char *folder);
static xfer_card2 g_card2;
static char       g_card2_games[XFER_PATH_MAX];

static void add_root(const char *name, str_id label, const char *fmt,
                     const char *base, bool no_cfg)
{
	xfer_root *r;

	if (g_nroots >= (int)(sizeof g_roots / sizeof g_roots[0])) return;
	r = &g_roots[g_nroots];
	memset(r, 0, sizeof *r);
	r->no_cfg = no_cfg;
	snprintf(r->name,  sizeof r->name,  "%s", name);
	r->label = T(label);
	g_label[g_nroots] = label;
	if (snprintf(r->path, sizeof r->path, fmt, base) >= (int)sizeof r->path)
		return;                       /* a root that does not fit is no root */
	g_nroots++;
}

void xfer_init(const char *roms_dir, const char *card_dir,
               const char *shared_dir)
{
	g_nroots = 0;
	snprintf(g_card_dir, sizeof g_card_dir, "%s", card_dir);
	/* cores/ is deliberately not among these. A .so uploaded there
	 * is dlopen'd into the launcher's own address space on the next launch,
	 * which makes an upload form a way to run code as root and a way to break
	 * the device past the point where the launcher can fix it. The configs
	 * are out for the milder version of the same reason: a bad systems.cfg is
	 * a launcher that does not start, and the way to recover it is the card
	 * reader this feature exists to avoid needing. */
	add_root("roms",  S_TRANSFER_ROOT_ROMS,  "%s", roms_dir, false);
	/* The second card, after the system card's games, where a handheld
	 * has one (xfer_set_card2) */
	if (g_card2_mount[0]) {
		add_root("card2", S_TRANSFER_ROOT_CARD2, "%s", g_card2_mount, false);
		g_roots[g_nroots - 1].card2 = true;
	}
	/* MP4 reads nothing but these two folders, and the card's top level is
	 * not a root, so without them music and books were the one thing on the
	 * card that still needed the card pulled. */
	add_root("music", S_TRANSFER_ROOT_MUSIC, "%s/Music", card_dir, false);
	add_root("books", S_TRANSFER_ROOT_BOOKS, "%s/Audiobooks", card_dir, false);
	/* And MP4's films and series, its third folder, for the same reason. */
	add_root("videos", S_TRANSFER_ROOT_VIDEOS, "%s/Videos", card_dir, false);
	/* The menu music's own folder (src/bgm.h), filled from here as Music is
	 * (2026-11-13: a folder of its own for the owner's songs, filled from
	 * Flash Drive, the card or this page) */
	add_root("bgm",   S_TRANSFER_ROOT_BGM,   "%s/Menu Music", card_dir, false);
	add_root("bios",  S_TRANSFER_ROOT_BIOS,  "%s/Bios",  card_dir, false);
	/* Two different things, both called saves in conversation.
	 *
	 * Saves/ is battery saves - the .srm a cartridge would have had - and is
	 * flat, one file per game. Contra has none, because Contra had no
	 * battery; looking there for it is how this gap was found.
	 *
	 * Save States/ is the launcher's own: 185 files on the test device, in
	 * per-system folders, and the ones whose only backup is a copy somebody
	 * made by hand over ADB. Leaving them unreachable made the feature miss
	 * the data most worth carrying off the device.
	 *
	 * That directory also holds cheevos.cfg and favorites.cfg, which the
	 * launcher writes and which are not save states. cheevos.cfg is the only
	 * record of an unlock the account has not seen yet, so it is not
	 * something a stray tap should be able to delete: no_cfg keeps every .cfg
	 * under this root out of listings and out of every path that resolves. */
	add_root("saves",  S_TRANSFER_ROOT_SAVES,  "%s/Saves", card_dir, false);
	add_root("states", S_TRANSFER_ROOT_STATES, "%s/.zyperos", shared_dir, true);
}

int xfer_root_count(void) { return g_nroots; }

const char *xfer_card_top(const xfer_root *rt)
{
	return rt->card2 ? g_card2_mount : g_card_dir;
}

void xfer_set_card2(const char *mount, bool (*known)(const char *folder))
{
	/* A mount that does not fit is no place, as a root that does not fit */
	if (!mount || snprintf(g_card2_mount, sizeof g_card2_mount, "%s", mount) >=
	              (int)sizeof g_card2_mount)
		g_card2_mount[0] = '\0';
	g_card2_known = known;
	g_card2 = XFER_CARD2_NONE;
	g_card2_games[0] = '\0';
}

void xfer_card2_set(xfer_card2 state, const char *games)
{
	/* In only with its games folder, on the card: anything else is out */
	if (state == XFER_CARD2_IN) {
		size_t n = strlen(g_card2_mount);

		if (!g_card2_mount[0] || !games || strncmp(games, g_card2_mount, n) ||
		    (games[n] != '\0' && games[n] != '/') ||
		    snprintf(g_card2_games, sizeof g_card2_games, "%s", games) >= (int)sizeof g_card2_games)
			state = XFER_CARD2_OUT;
	}
	if (state != XFER_CARD2_IN) g_card2_games[0] = '\0';
	g_card2 = g_card2_mount[0] ? state : XFER_CARD2_NONE;
}

xfer_card2  xfer_card2_state(void) { return g_card2; }
const char *xfer_card2_games(void) { return g_card2_games; }

/* A root a path can be in now: the second card's only while it is in */
static bool reachable(const xfer_root *r)
{
	return !r->card2 || g_card2 == XFER_CARD2_IN;
}

static bool (*g_known)(const char *folder);

void xfer_set_systems(bool (*known)(const char *folder))
{
	g_known = known;
}

/* The root `abs` is in, by its longest path, and how many folders below it
 * `abs` is (0: the root itself); NULL outside every root */
static const xfer_root *root_of(const char *abs, int *depth)
{
	const xfer_root *root = NULL;
	size_t best = 0;
	const char *p;
	int i;

	*depth = 0;
	for (i = 0; i < g_nroots; i++) {
		size_t n = strlen(g_roots[i].path);

		if (!reachable(&g_roots[i])) continue;
		if (n > best && !strncmp(abs, g_roots[i].path, n) &&
		    (abs[n] == '\0' || abs[n] == '/')) {
			root = &g_roots[i];
			best = n;
		}
	}
	if (!root) return NULL;
	for (p = abs + best; *p; p++)
		if (*p == '/' && p[1]) (*depth)++;
	return root;
}

bool xfer_console(const char *abs)
{
	char name[XFER_NAME_MAX + 1];
	const xfer_root *root;
	const char *base;
	size_t n;
	int depth;

	if (!(root = root_of(abs, &depth))) return false;
	/* On the second card, directly in its games folder: its top, or the
	 * roms/ there */
	if (root->card2) {
		size_t gl = strlen(g_card2_games);

		if (strncmp(abs, g_card2_games, gl) || abs[gl] != '/' || !abs[gl + 1]) return false;
		base = abs + gl + 1;
		n = strcspn(base, "/");
		if (base[n] && base[n + 1]) return false;          /* deeper */
		if (n > XFER_NAME_MAX) return false;
		memcpy(name, base, n);
		name[n] = '\0';
		return !g_card2_known || g_card2_known(name);
	}
	if (depth != 1) return false;
	if (strcmp(root->name, "roms") != 0 && strcmp(root->name, "states") != 0) return false;
	if (!g_known) return !strcmp(root->name, "roms");
	/* Its name alone, a trailing slash off ("Roms/GBA/") */
	base = abs + strlen(root->path) + 1;
	n = strcspn(base, "/");
	if (n > XFER_NAME_MAX) return false;
	memcpy(name, base, n);
	name[n] = '\0';
	return g_known(name);
}

xfer_del xfer_delete_rule(const char *abs, const char **why)
{
	const xfer_root *root;
	int depth;

	if (why) *why = "";
	if (!(root = root_of(abs, &depth))) {
		if (why) *why = T(S_TRANSFER_WHY_OUTSIDE);
		return XFER_DEL_NO;
	}
	if (depth == 0) {
		if (why) *why = T(S_TRANSFER_WHY_ROOT);
		return XFER_DEL_NO;
	}
	/* A console's own folder stays, even empty: the shelf looks for its
	 * games there by name (xfer_console) */
	if (xfer_console(abs)) {
		if (why) *why = T(S_TRANSFER_WHY_CONSOLE);
		return XFER_DEL_NO;
	}
	/* The second card as ROMs is: its games folder stays, as the ROMs
	 * root does, since the shelf reads the card by it; a folder at the top
	 * of the card or of its games folder only once it is empty; anything
	 * deeper whole */
	if (root->card2) {
		size_t gl = strlen(g_card2_games);
		const char *p;

		if (!strcmp(abs, g_card2_games) ||
		    (!strncmp(abs, g_card2_games, gl) && abs[gl] == '/' && !abs[gl + 1])) {
			if (why) *why = T(S_TRANSFER_WHY_GAMES);
			return XFER_DEL_NO;
		}
		if (!strncmp(abs, g_card2_games, gl) && abs[gl] == '/' && gl > strlen(root->path))
			for (depth = 0, p = abs + gl; *p; p++)
				if (*p == '/' && p[1]) depth++;
		if (depth >= 2) return XFER_DEL_ALL;
		if (why) *why = T(S_TRANSFER_WHY_EMPTY);
		return XFER_DEL_EMPTY;
	}
	if (!strcmp(root->name, "roms")) {
		if (depth >= 2) return XFER_DEL_ALL;
		if (why) *why = T(S_TRANSFER_WHY_EMPTY);
		return XFER_DEL_EMPTY;
	}
	if (!strcmp(root->name, "music") || !strcmp(root->name, "books") ||
	    !strcmp(root->name, "bgm"))
		return XFER_DEL_ALL;
	if (why) *why = T(S_TRANSFER_WHY_EMPTY);
	return XFER_DEL_EMPTY;
}

const xfer_root *xfer_root_at(int i)
{
	if (i < 0 || i >= g_nroots) return NULL;
	/* In the language that is on now, not the one File Transfer opened in:
	 * it goes on behind the shelf, where MENU can change it */
	g_roots[i].label = T(g_label[i]);
	return &g_roots[i];
}

static int hexval(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

/* Percent-decode into `out`. False on a malformed escape, on a decoded NUL,
 * or on anything that will not fit.
 *
 * A malformed escape is refused rather than passed through as a literal '%'.
 * Passing it through is what most decoders do and it is how "%2%65" becomes
 * "%2e" becomes "." one layer later; refusing means there is exactly one
 * reading of any string that gets this far.
 *
 * Public, so a rename's destination goes through the same decoder as a path
 * rather than through a second one written to look like it. */
bool xfer_decode(const char *in, char *out, size_t outn)
{
	size_t o = 0;

	for (; *in; in++) {
		int c = (unsigned char)*in;

		if (c == '%') {
			int hi = hexval((unsigned char)in[1]);
			int lo = hi < 0 ? -1 : hexval((unsigned char)in[2]);

			if (lo < 0) return false;
			c = hi * 16 + lo;
			in += 2;
		}
		/* Control bytes never name a file anyone meant. NUL would truncate
		 * the string somewhere after this check and turn one path into
		 * another; the rest are refused with it rather than reasoned about
		 * one at a time. */
		if (c < 0x20 || c == 0x7f) return false;
		if (o + 1 >= outn) return false;
		out[o++] = (char)c;
	}
	out[o] = '\0';
	return true;
}

bool xfer_name_ok(const char *name)
{
	size_t n;

	if (!name || !*name) return false;
	if (!strcmp(name, ".") || !strcmp(name, "..")) return false;
	if (strchr(name, '/')) return false;
	n = strlen(name);
	if (n >= XFER_NAME_MAX) return false;
	/* Trailing dots and spaces are legal to ASK for and not legal to HAVE on
	 * vfat, which silently stores something else - so a rename to "x " would
	 * report success and produce a file the next listing cannot find by the
	 * name it was given. */
	if (name[n - 1] == ' ' || name[n - 1] == '.') return false;
	for (; *name; name++) {
		if ((unsigned char)*name < 0x20 || (unsigned char)*name == 0x7f)
			return false;
		/* The rest of what vfat will not store. The trailing-dot rule above
		 * was already here for this reason and stopped one character short of
		 * the actual set: a colon or a question mark reached open() and came
		 * back EINVAL, which the upload route reported as 507 "could not write
		 * that to the card" - a message that says the card is full about a
		 * file the card would never have taken under that name. Names like
		 * "Game: Subtitle.zip" are ordinary enough to arrive on the first
		 * real transfer. */
		if (strchr("\\:*?\"<>|", *name)) return false;
	}
	return true;
}

bool xfer_inside(const char *abs)
{
	char dir[XFER_PATH_MAX], rdir[PATH_MAX], rroot[PATH_MAX];
	const xfer_root *root;
	const char *p, *seg;
	size_t n;
	int depth;

	if (!abs || abs[0] != '/' || !(root = root_of(abs, &depth))) return false;
	/* Name by name past the root, as xfer_resolve decides them: the root's
	 * own path is the launcher's, and realpath below speaks for it */
	p = abs + strlen(root->path);
	if (*p != '/') return false;                     /* the root itself */
	do {
		seg = ++p;
		while (*p && *p != '/') p++;
		n = (size_t)(p - seg);
		if (!n || (n == 1 && seg[0] == '.') || (n == 2 && seg[0] == '.' && seg[1] == '.'))
			return false;
	} while (*p);
	/* Its folder where the links take it, under where they take the root */
	if (snprintf(dir, sizeof dir, "%s", abs) >= (int)sizeof dir) return false;
	*strrchr(dir, '/') = '\0';
	if (!realpath(dir, rdir) || !realpath(root->path, rroot)) return false;
	n = strlen(rroot);
	return !strncmp(rdir, rroot, n) && (rdir[n] == '\0' || rdir[n] == '/');
}

bool xfer_resolve(const char *url_path, char *out, size_t outn)
{
	char dec[XFER_PATH_MAX];
	const xfer_root *root = NULL;
	char *p, *seg;
	size_t used;
	int i;

	if (!url_path || !out || outn == 0) return false;
	if (!xfer_decode(url_path, dec, sizeof dec)) return false;

	/* An absolute path is not a request for a root-relative one that happens
	 * to start with a slash; it is a request for somewhere else. */
	if (dec[0] == '/') return false;

	p = dec;
	seg = p;
	while (*p && *p != '/') p++;
	if (*p == '/') *p++ = '\0';
	for (i = 0; i < g_nroots; i++)
		if (!strcmp(seg, g_roots[i].name)) { root = &g_roots[i]; break; }
	if (!root || !reachable(root)) return false;

	used = strlen(root->path);
	if (used >= outn) return false;
	memcpy(out, root->path, used + 1);

	/* Component by component, so "..", "." and "" are decided one at a time
	 * rather than by pattern-matching the whole string - which is the check
	 * that misses "a/../../b" because it only looked at the front. */
	while (*p) {
		size_t n;

		seg = p;
		while (*p && *p != '/') p++;
		if (*p == '/') *p++ = '\0';

		if (!*seg || !strcmp(seg, ".")) continue;   /* "a//b" and "a/./b" */
		if (!strcmp(seg, "..")) return false;
		n = strlen(seg);
		if (n >= XFER_NAME_MAX) return false;
		/* Refused, not merely hidden from listings: a name absent from a list
		 * is still a name somebody can type, and the delete route acts on
		 * whatever it is handed. Checked per COMPONENT, because by this point
		 * `dec` has been cut into pieces by the tokenizer above - testing the
		 * whole string here would have tested the root's name. */
		if (root->no_cfg && n >= 4 && !strcmp(seg + n - 4, ".cfg")) return false;
		if (used + 1 + n >= outn) return false;
		out[used++] = '/';
		memcpy(out + used, seg, n + 1);
		used += n;
	}
	/* A card that may have links (xfer.h): each name past the root, where
	 * it is on the card. The first that is not there ends the look, since
	 * nothing below a name that is not there is there either. */
	if (root->card2) {
		size_t at = strlen(root->path);

		while (out[at] == '/') {
			struct stat st;
			char *next = strchr(out + at + 1, '/');
			int got;

			if (next) *next = '\0';
			got = lstat(out, &st);
			if (got == 0 && S_ISLNK(st.st_mode)) {
				if (next) *next = '/';
				return false;
			}
			if (got != 0 && errno != ENOENT && errno != ENOTDIR) {
				if (next) *next = '/';
				return false;            /* the card would not say */
			}
			if (next) *next = '/';
			if (got != 0) break;
			at = next ? (size_t)(next - out) : used;
		}
	}
	return true;
}

bool xfer_card2_out(const char *url_path)
{
	char dec[XFER_PATH_MAX];
	size_t n;

	if (g_card2 != XFER_CARD2_OUT || !url_path ||
	    !xfer_decode(url_path, dec, sizeof dec))
		return false;
	n = strcspn(dec, "/");
	return n == 5 && !strncmp(dec, "card2", 5);
}
