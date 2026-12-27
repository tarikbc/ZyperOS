/* Rename, on a card made of small files (src/gamern.h).
 *
 *   make check-gamern
 *
 * Each rename lists the card before and after: what moved must be exactly
 * the game's (its file or folder, its saves, states, Auto's language, cover,
 * video, Before's cover, achievement set, and the EmulationStation pictures
 * and video named after it), each under the new name; what another game
 * shares is copied, so that game keeps its own; and the library rows follow
 * (details with the title emptied, favorite, play sessions, Pak, where the
 * covers came from). Refused with nothing moved: a name no card takes, the
 * name it has, another game's name on the shelf, a path that would land on
 * another file, an arcade set, a BIOS set and a port. A change of case is a
 * rename even where the file system ignores case.
 *
 * On those last three only the name shown changes (gr_shown_set): their
 * files stay, a download of names keeps the player's name, a rescan shows
 * it, an empty name (or the name it had, typed) gives the one before back,
 * and it goes with the game deleted, or with a file renamed.
 *
 * In a folder of games (game_entry.dir): the folder stays and only the
 * game's own part takes the name, its file or its disc folder; what its
 * format keeps beside it is looked for in that folder of games; a name
 * another game has in any folder of the shelf is taken.
 *
 * With Sync on (sync_on): the saves and states stay under the old name, byte
 * for byte and with their times, since another device takes a file renamed
 * for one deleted; the new name has copies of them. A rename back takes the
 * place of the save it left there, which goes to the older copies; one that
 * was played since stays; and any other save under the new name refuses the
 * rename. A power cut at every step, and a card that fails at every step: both
 * names have their saves whole.
 *
 * Links src/gamern.c, src/gamedel.c, src/esmedia.c, src/library.c,
 * src/db.c, src/favorites.c, src/stats.c, src/portinfo.c and
 * src/syncconfl.c, and not SDL.
 */
#include "../src/card2io.h"
#include "../src/db.h"
#include "../src/favorites.h"
#include "../src/gamern.h"
#include "../src/library.h"
#include "../src/stats.h"
#include "../src/syncconfl.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

static char root[] = "/tmp/zyperos-gamern-check-XXXXXX";
static char roms[300], saves[300], states[300], cheats[300];
static int failures;

#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void put(const char *rel, const char *text)
{
	char p[1200], *s;
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	for (s = p + strlen(root) + 1; (s = strchr(s, '/')); s++) {
		*s = '\0';
		mkdir(p, 0755);
		*s = '/';
	}
	if (!(f = fopen(p, "wb"))) { perror(p); exit(1); }
	fputs(text, f);
	fclose(f);
}

/* Two names on one data as a cut leaves them: one text, one time */
static void twin(const char *rel, const char *copy, const char *text)
{
	char a[1200], b[1200];
	struct stat st;

	put(rel, text);
	put(copy, text);
	snprintf(a, sizeof a, "%s/%s", root, rel);
	snprintf(b, sizeof b, "%s/%s", root, copy);
	CHECK(!stat(a, &st));
	struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };
	CHECK(!utimensat(AT_FDCWD, a, t, 0) && !utimensat(AT_FDCWD, b, t, 0));
}

static bool there(const char *rel)
{
	char p[1200];

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return access(p, F_OK) == 0;
}

static bool reads(const char *rel, const char *text)
{
	char p[1200], got[64];
	FILE *f;
	size_t n;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	if (!(f = fopen(p, "rb"))) return false;
	n = fread(got, 1, sizeof got - 1, f);
	got[n] = '\0';
	fclose(f);
	return !strcmp(got, text);
}

/* The name a directory lists for `rel`'s last part, exactly (a card that
 * ignores case finds either spelling) */
static bool listed(const char *dir, const char *name)
{
	char cmd[1500], line[600];
	FILE *f;
	bool found = false;

	snprintf(cmd, sizeof cmd, "ls '%s/%s'", root, dir);
	if (!(f = popen(cmd, "r"))) return false;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = '\0';
		if (!strcmp(line, name)) found = true;
	}
	pclose(f);
	return found;
}

typedef struct { const char *folder, *tag, *core, *exts; } shelf;
static const shelf GB = { "Game Boy", "GB", "mgba", "gb,dmg,zip" };
static const shelf GBC = { "Game Boy Color", "GBC", "mgba", "gbc,cgb,zip" };
static const shelf PS1 = { "PlayStation", "PS1", "pcsx_rearmed", "cue,chd,pbp,m3u,ccd,toc,iso" };
static const shelf ARC = { "Arcade", "ARCADE", "fbneo", "zip,7z" };
static const shelf SCUMM = { "ScummVM", "SCUMMVM", "scummvm", "scummvm" };
static const shelf NDS = { "nds", "NDS", "dsperate", "nds,zip" };
static const shelf PRT = { "Ports", "PRT", "port", "sh" };
static const shelf PSP = { "PSP", "PSP", "ppsspp", "iso,cso,chd,pbp" };

static const shelf BOR = { "OpenBOR", "OPENBOR", "OpenBOR", "pak" };

static const shelf *ALL[] = { &GB, &GBC, &PS1, &ARC, &SCUMM, &NDS, &PRT, &PSP, &BOR };
#define NSHELVES ((int)(sizeof ALL / sizeof ALL[0]))

/* Rename game `file` of `s` to `to`, against every other game on the card's
 * shelves as lib_scan_listing lists them; `p` holds the plan after */
static gr_plan P;
/* The rename stops where the file whose path ends so was to be moved, NULL for
 * nowhere: the plan's steps before it are done, and no other */
static const char *g_stop;
/* What Sync shares (gd_card.keep_saves) */
static unsigned g_sync;
/* A power cut: the process ends at this call of fsync. A card that fails: it
 * answers with an error from this one on. A full system card: the list of
 * renames, and it alone, cannot be flushed. The Makefile builds this check with
 * -Dfsync=check_fsync, so no call of it flushes anything */
static int g_cut, g_fail, g_synced;
static const char *g_full;   /* the list, while its card is full */
int fsync(int fd)
{
	struct stat a, b;

	if (g_full && !fstat(fd, &a) && !stat(g_full, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino) {
		errno = ENOSPC;
		return -1;
	}
	g_synced++;
	if (g_cut && g_synced == g_cut) kill(getpid(), SIGKILL);
	if (g_fail && g_synced == g_fail) { errno = EIO; return -1; }
	return 0;
}

static const char *g_lose;                  /* gone between the plan and the run */

static bool rename_game(const shelf *s, const char *file, const char *to, gr_why *why, gr_done *done)
{
	static game_list lists[NSHELVES];
	static gd_other others[512];
	int no = 0, i, k;
	gd_card card = { roms, saves, states, cheats, g_sync, true };
	const game_entry *me = NULL;

	for (i = 0; i < NSHELVES; i++) {
		lib_free(&lists[i]);
		lib_scan_listing(roms, ALL[i]->folder, ALL[i]->exts, &lists[i]);
		for (k = 0; k < lists[i].count; k++) {
			const game_entry *e = &lists[i].items[k];

			if (ALL[i] == s && !strcmp(e->file, file)) { me = e; continue; }
			others[no++] = (gd_other){ ALL[i]->folder, e->file, e->name,
			                           lib_shelf_hooked(ALL[i]->exts), e->dir };
		}
	}
	if (!me) { printf("  (no %s on %s)\n", file, s->folder); *why = GR_GONE; return false; }
	{
		gd_game g = { s->folder, s->tag, s->core, s->exts, me->file, me->name, me->dir };
		char old_file[LIB_PATH], old_name[LIB_NAME];

		snprintf(old_file, sizeof old_file, "%s", me->file);
		snprintf(old_name, sizeof old_name, "%s", me->name);
		if (!gr_plan_make(&card, &g, others, no, to, &P)) { *why = P.why; return false; }
		*why = GR_OK;
		for (i = 0; g_stop && i < P.n; i++) {
			size_t l = strlen(P.from[i]), c = strlen(g_stop);

			if (l >= c && !strcmp(P.from[i] + l - c, g_stop)) P.n = i;
		}
		if (g_lose) {
			char p[1200];

			snprintf(p, sizeof p, "%s/%s", root, g_lose);
			CHECK(!unlink(p));
		}
		gr_plan_run(&P, done);
		gr_follow(s->folder, s->tag, old_file, old_name, P.new_file, P.new_name);
	}
	return done->game_moved;
}

static void session(const char *tag, const char *file, int t)
{
	char key[600];

	snprintf(key, sizeof key, "sess.%d.%d.%s\t%s", t, t, tag, file);
	db_set_str(db_lib(), key, "60\texit");
}

/* ---- with Sync on --------------------------------------------------------- */

#define GBS "Saves/Game Boy/"
#define GBT "shared/.zyperos/Game Boy/"

/* `text` at `rel`, written `ago` seconds ago */
static void put_ago(const char *rel, const char *text, long ago)
{
	char p[1200];
	struct timeval tv[2];

	put(rel, text);
	snprintf(p, sizeof p, "%s/%s", root, rel);
	gettimeofday(&tv[0], NULL);
	tv[0].tv_sec -= ago;
	tv[0].tv_usec = 0;
	tv[1] = tv[0];
	utimes(p, tv);
}

static long age(const char *rel)
{
	char p[1200];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	return stat(p, &st) ? -1 : (long)(time(NULL) - st.st_mtime);
}

/* How many files in the folder `dir` have `part` in their name, and whether
 * one of them reads `text` (NULL: any) */
static int with(const char *dir, const char *part, const char *text)
{
	char p[1200], rel[1500];
	struct dirent *e;
	int n = 0;
	DIR *d;

	snprintf(p, sizeof p, "%s/%s", root, dir);
	if (!(d = opendir(p))) return 0;
	while ((e = readdir(d))) {
		snprintf(rel, sizeof rel, "%s/%s", dir, e->d_name);
		if (strstr(e->d_name, part) && (!text || reads(rel, text))) n++;
	}
	closedir(d);
	return n;
}

static void unlink_rel(const char *rel)
{
	char p[1200];

	snprintf(p, sizeof p, "%s/%s", root, rel);
	unlink(p);
}

/* Every file of the games `name` and "<name> Two", and what the library says */
static void sweep(const char *name)
{
	static const char *const IN[] = { "Roms/Game Boy", "Saves/Game Boy", "Saves/Game Boy/.stversions",
	                                  "shared/.zyperos/Game Boy", "shared/.zyperos/.stversions/Game Boy" };
	char p[1200], rel[1500];

	for (size_t i = 0; i < sizeof IN / sizeof IN[0]; i++) {
		struct dirent *e;
		DIR *d;

		snprintf(p, sizeof p, "%s/%s", root, IN[i]);
		if (!(d = opendir(p))) continue;
		while ((e = readdir(d))) {
			if (strncmp(e->d_name, name, strlen(name))) continue;
			snprintf(rel, sizeof rel, "%s/%s", IN[i], e->d_name);
			unlink_rel(rel);
		}
		closedir(d);
	}
}

/* A game `name` with a save, its clock, an Auto with its picture and slot 1,
 * each reading "<name> <what>" */
static void game(const char *name)
{
	static const struct { const char *in, *end, *what; } F[] = {
		{ GBS, ".srm", "save" }, { GBS, ".rtc", "clock" }, { GBT, ".gb.auto.state", "auto" },
		{ GBT, ".gb.auto.bmp", "picture" }, { GBT, ".gb.1.state", "slot" },
	};
	char rel[400], text[200];

	snprintf(rel, sizeof rel, "Roms/Game Boy/%s.gb", name);
	put(rel, "rom");
	for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
		snprintf(rel, sizeof rel, "%s%s%s", F[i].in, name, F[i].end);
		snprintf(text, sizeof text, "%s %s", name, F[i].what);
		put_ago(rel, text, 7200);
	}
}

/* Whether the name `at` has all five, as `of` had them */
static bool whole(const char *at, const char *of)
{
	char rel[5][400], text[5][200];
	static const char *const WHAT[] = { "save", "clock", "auto", "picture", "slot" };
	bool ok = true;

	snprintf(rel[0], sizeof rel[0], GBS "%s.srm", at);
	snprintf(rel[1], sizeof rel[1], GBS "%s.rtc", at);
	snprintf(rel[2], sizeof rel[2], GBT "%s.gb.auto.state", at);
	snprintf(rel[3], sizeof rel[3], GBT "%s.gb.auto.bmp", at);
	snprintf(rel[4], sizeof rel[4], GBT "%s.gb.1.state", at);
	for (int i = 0; i < 5; i++) {
		snprintf(text[i], sizeof text[i], "%s %s", of, WHAT[i]);
		if (reads(rel[i], text[i])) continue;
		printf("  (%s is not \"%s\")\n", rel[i], text[i]);
		ok = false;
	}
	return ok;
}

/* The rename in a process of its own, to be cut off (SQLite is not for a forked
 * one): this program again, on the same card. Its status, as waitpid has it.
 * "cut" and "fail": at the `n`th fsync. "size" and "full": no file goes past
 * byte `n`, and the process dies there, or the write fails */
static const char *g_self;
static int apart(const char *how, int n, const char *file, const char *to)
{
	char num[16];
	pid_t pid;
	int st = 0;

	snprintf(num, sizeof num, "%d", n);
	fflush(stdout);
	if (!(pid = fork())) {
		execl(g_self, g_self, root, how, num, file, to, (char *)NULL);
		_exit(9);
	}
	return pid > 0 && waitpid(pid, &st, 0) == pid ? st : -1;
}

/* The other end of it: 0 refused or failed, 1 renamed, 3 never came to `n` */
static int apart_run(char **v)
{
	const int n = atoi(v[3]);
	gr_done done = { 0 };
	gr_why why;
	bool r;

	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
	if (!strcmp(v[2], "size") || !strcmp(v[2], "full")) {
		struct rlimit rl = { (rlim_t)n, (rlim_t)n };

		signal(SIGXFSZ, !strcmp(v[2], "size") ? SIG_DFL : SIG_IGN);
		setrlimit(RLIMIT_FSIZE, &rl);
		return rename_game(&GB, v[4], v[5], &why, &done) ? 1 : 0;
	}
	g_synced = 0;
	if (!strcmp(v[2], "cut")) g_cut = n;
	else g_fail = n;
	r = rename_game(&GB, v[4], v[5], &why, &done);
	return g_synced < n ? 3 : r ? 1 : 0;
}

/* ---- every case of one file, and of two -----------------------------------
 *
 * A file of the game "F", which is renamed to "T": what the old name has, what
 * the new one has, and what a rename before this one wrote down of each. */
enum { O_NONE, O_SAVE, O_EMPTY, O_CUT, OS };              /* O_CUT: its .tmp alone */
enum { N_NONE, N_SAME, N_OTHER, N_CUT, NS_ };             /* N_CUT: the same */
/* The new name's: this game left it; it did, with the bytes this one still has,
 * and that one was played since; with bytes neither has; another game left it */
enum { L_NO, L_THIS, L_BEHIND, L_PLAYED, L_ANOTHER, LS };
enum { B_NO, B_LEFT, BS };   /* the old name's, left by this game too: that alone tells nothing of the new one's */
typedef struct { int o, n, l, b; } cell;
enum { IS_TAKEN, IS_COPY, IS_OVER, IS_THERE, IS_NOTHING };

/* What a cell must come to */
static int cell_is(const cell *c)
{
	if (c->n == N_NONE) return c->o == O_SAVE ? IS_COPY : IS_NOTHING;
	if (c->n == N_CUT) return c->o == O_SAVE ? IS_COPY : IS_TAKEN;
	if (c->o == O_EMPTY || c->o == O_CUT) return IS_TAKEN;
	if (c->o == O_NONE) return c->l == L_THIS ? IS_THERE : IS_TAKEN;
	if (c->n == N_SAME) return IS_THERE;
	return c->l == L_THIS ? IS_OVER : c->l == L_BEHIND ? IS_THERE : IS_TAKEN;
}

static bool cell_real(const cell *c)
{
	if ((c->n == N_NONE || c->n == N_CUT) && c->l) return false;
	if (c->n == N_SAME && c->o != O_SAVE) return false;
	if (c->l == L_BEHIND && (c->o != O_SAVE || c->n != N_OTHER)) return false;
	return !(c->b && c->o != O_SAVE);
}

static const struct { const char *in, *end; } KIND[] = {
	{ GBS, ".srm" }, { GBT, ".gb.auto.state" }, { GBT, ".gb.3.state" },
};

static char *file_of(char out[400], const char *name, int kind, const char *more)
{
	snprintf(out, 400, "%s%s%s%s", KIND[kind].in, name, KIND[kind].end, more);
	return out;
}

/* A rename of `from` to `to` with the files `text` says, for what it writes
 * down; then none of the files is left */
static void left_by(const char *from, const char *to, int nk, const int *kinds, const char *const *text)
{
	char rel[400], rom[300];
	gr_done done;
	gr_why why;
	bool any = false;

	snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", from);
	put(rom, "rom");
	for (int i = 0; i < nk; i++) if (text[i]) { put_ago(file_of(rel, from, kinds[i], ""), text[i], 9000); any = true; }
	if (any) {
		snprintf(rom, sizeof rom, "%s.gb", from);
		CHECK(rename_game(&GB, rom, to, &why, &done) && !done.failed);
		for (int i = 0; i < nk; i++) {
			unlink_rel(file_of(rel, from, kinds[i], ""));
			unlink_rel(file_of(rel, to, kinds[i], ""));
		}
		snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", to);
		unlink_rel(rom);
	} else unlink_rel(rom);
}

/* The cells `c` of `nk` files, one game: false when one is wrong, and said */
static bool cells(int nk, const int *kinds, const cell *c)
{
	static int serial;
	char f[32], t[32], g[32], rel[400], rom[64], old[3][32], new[3][32];
	const char *text[3];
	gr_done done = { 0 };
	gr_why why = GR_OK;
	bool ok = true, went, whole_ = true;

	snprintf(f, sizeof f, "Cell %05d", ++serial);
	snprintf(t, sizeof t, "Cell %05d T", serial);
	snprintf(g, sizeof g, "Cell %05d G", serial);
	for (int i = 0; i < nk; i++) {
		snprintf(old[i], sizeof old[i], "%s", c[i].o == O_SAVE ? "the old one" : "");
		snprintf(new[i], sizeof new[i], "%s", c[i].n == N_SAME ? "the old one" : c[i].n == N_OTHER ? "the new one" : "");
	}
	/* What each earlier rename wrote down, by the renames themselves */
	for (int i = 0; i < nk; i++) text[i] = c[i].l == L_ANOTHER ? new[i] : NULL;
	left_by(t, g, nk, kinds, text);
	for (int i = 0; i < nk; i++) text[i] = c[i].b == B_LEFT ? old[i] : NULL;
	left_by(f, t, nk, kinds, text);
	for (int i = 0; i < nk; i++) text[i] = c[i].l == L_THIS ? new[i] : c[i].l == L_BEHIND ? old[i] : c[i].l == L_PLAYED ? "before" : NULL;
	left_by(t, f, nk, kinds, text);

	snprintf(rom, sizeof rom, "Roms/Game Boy/%s.gb", f);
	put(rom, "rom");
	for (int i = 0; i < nk; i++) {
		if (c[i].o == O_SAVE || c[i].o == O_EMPTY) put_ago(file_of(rel, f, kinds[i], ""), old[i], 7200);
		if (c[i].o == O_CUT) put_ago(file_of(rel, f, kinds[i], ".tmp"), "cut off", 7100);
		if (c[i].n == N_CUT) put_ago(file_of(rel, t, kinds[i], ".tmp"), "cut off there", 3500);
		else if (c[i].n) put_ago(file_of(rel, t, kinds[i], ""), new[i], 3600);
	}
	snprintf(rom, sizeof rom, "%s.gb", f);
	went = rename_game(&GB, rom, t, &why, &done);
	if (went ? done.failed : why != GR_TAKEN) ok = false;
	for (int i = 0; i < nk; i++) {
		const int is = cell_is(&c[i]);
		char base[64];
		const bool aside = (snprintf(base, sizeof base, "%s%s~", t, kinds[i] ? kinds[i] == 1 ? ".gb.auto" : ".gb.3" : ""),
		                    with(kinds[i] ? GBT "../.stversions/Game Boy" : GBS ".stversions", base, "the new one") == 1);

		/* The old name has what it had, always */
		if (c[i].o == O_SAVE) ok &= reads(file_of(rel, f, kinds[i], ""), old[i]);
		/* and nothing the new name had is gone */
		if (c[i].n == N_CUT) ok &= reads(file_of(rel, t, kinds[i], ".tmp"), "cut off there");
		if (c[i].n == N_OTHER) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]) || aside;
		if (!went) {
			if (c[i].n && c[i].n != N_CUT) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]);
			else ok &= !there(file_of(rel, t, kinds[i], ""));
			continue;
		}
		/* What the game plays on is its own */
		if (c[i].n && c[i].n != N_CUT && !reads(file_of(rel, t, kinds[i], ""), old[i])) {
			const bool own = c[i].l == L_THIS || c[i].l == L_BEHIND;

			ok &= own || (nk > 1 && c[0].n == N_SAME && c[i].o == O_NONE);
		}
		if (nk == 1) {
			whole_ &= is != IS_TAKEN;
			if (is == IS_COPY || is == IS_OVER) ok &= reads(file_of(rel, t, kinds[i], ""), old[i]);
			if (is == IS_THERE) ok &= reads(file_of(rel, t, kinds[i], ""), new[i]);
			if (is == IS_NOTHING) ok &= !there(file_of(rel, t, kinds[i], ""));
			ok &= aside == (is == IS_OVER);
		}
	}
	for (int i = 0; went && i < nk; i++) ok &= c[i].n != N_CUT || c[i].o == O_SAVE;
	if (nk == 1) ok &= went == (cell_is(&c[0]) != IS_TAKEN) && whole_;
	/* The save and its Auto are of one time: not the one new and the other old */
	if (went && nk == 2 && kinds[1] == 1 && c[0].o == O_SAVE && c[1].o == O_SAVE && c[0].n == N_OTHER && c[1].n == N_OTHER) {
		char r2[400];

		ok &= reads(file_of(rel, t, 0, ""), "the old one") == reads(file_of(r2, t, 1, ""), "the old one");
	}
	if (!ok) {
		printf("  (%s:", went ? "renamed" : "refused");
		for (int i = 0; i < nk; i++) printf(" %s old %d new %d left %d/%d", KIND[kinds[i]].end, c[i].o, c[i].n, c[i].l, c[i].b);
		printf(")\n");
	}
	sweep(f);
	return ok;
}

static bool next_cell(cell *c)
{
	do {
		if (++c->b < BS) continue;
		c->b = 0;
		if (++c->l < LS) continue;
		c->l = 0;
		if (++c->n < NS_) continue;
		c->n = 0;
		if (++c->o < OS) continue;
		c->o = 0;
		return false;
	} while (!cell_real(c));
	return true;
}

static void every_case(void)
{
	int n = 0, bad = 0;

	for (int k = 0; k < 3; k++) {
		cell c = { 0 };

		do {
			if (k && (c.o == O_CUT || c.n == N_CUT)) continue;             /* a save's alone (Diatom writes a state otherwise) */
			n++;
			bad += !cells(1, &k, &c);
		} while (next_cell(&c));
	}
	/* a save, with its Auto and with a slot */
	for (int k = 1; k < 3; k++) {
		const int kinds[2] = { 0, k };
		cell c[2] = { { 0 } };

		do {
			c[1] = (cell){ 0 };
			do {
				if (c[1].o == O_CUT || c[1].n == N_CUT) continue;
				n++;
				bad += !cells(2, kinds, c);
			} while (next_cell(&c[1]));
		} while (next_cell(&c[0]));
	}
	printf("  %d cases\n", n);
	CHECK(!bad);
}

static void with_sync_on(void)
{
	gr_why why;
	gr_done done;

	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;

	printf("with Sync on, the old name keeps its saves and states:\n");
	game("Moss");
	put(GBS "Moss.srm.unread", "old");
	put(GBS "Moss.srm.bak", "backup");
	put(GBT "Moss.gb.undo.state", "undo");
	put("Cheats/Game Boy/Moss.cht", "cht");
	put("Cheats/Game Boy/.libretro/Moss/a.cht", "cht");
	put("Roms/Game Boy/.media/Moss.png", "png");
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && why == GR_OK && !done.failed);
	CHECK(whole("Moss", "Moss") && whole("Moss Two", "Moss"));
	/* as old as they were: an Auto goes on only from the save of its time */
	CHECK(age(GBS "Moss Two.srm") > 7000 && age(GBT "Moss Two.gb.auto.state") > 7000 && age(GBS "Moss.srm") > 7000);
	CHECK(there(GBS "Moss.srm.unread") && there(GBS "Moss Two.srm.unread"));
	CHECK(there(GBS "Moss.srm.bak") && there(GBS "Moss Two.srm.bak"));
	CHECK(there("Cheats/Game Boy/Moss.cht") && there("Cheats/Game Boy/Moss Two.cht"));
	CHECK(there("Cheats/Game Boy/.libretro/Moss/a.cht"));
	/* what is this card's alone moves as it does with Sync off */
	CHECK(!there(GBT "Moss.gb.undo.state") && there(GBT "Moss Two.gb.undo.state"));
	CHECK(!there("Roms/Game Boy/Moss.gb") && there("Roms/Game Boy/.media/Moss Two.png") &&
	      !there("Roms/Game Boy/.media/Moss.png"));
	CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));

	printf("back again, and to a name left before:\n");
	/* not played since: the same bytes are there */
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed && whole("Moss", "Moss"));
	CHECK(!there(GBS ".stversions"));
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && !done.failed);
	/* played under the new name: that one wins, the one before goes to the
	 * older copies, its slot 1 stays the same */
	put_ago(GBS "Moss Two.srm", "played as Two", 50);
	put_ago(GBT "Moss Two.gb.auto.state", "auto as Two", 49);
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss.srm", "played as Two") && reads(GBT "Moss.gb.auto.state", "auto as Two") &&
	      reads(GBT "Moss.gb.1.state", "Moss slot"));
	CHECK(with(GBS ".stversions", "Moss~", "Moss save") == 1);
	CHECK(with("shared/.zyperos/.stversions/Game Boy", "Moss.gb.auto~", "Moss auto") == 1);
	CHECK(reads(GBS "Moss Two.srm", "played as Two"));                    /* left there */
	/* and the same to the name left behind just now */
	put_ago(GBS "Moss.srm", "played as Moss", 20);
	CHECK(rename_game(&GB, "Moss.gb", "Moss Two", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss Two.srm", "played as Moss") && reads(GBS "Moss.srm", "played as Moss"));
	CHECK(with(GBS ".stversions", "Moss Two~", "played as Two") == 1);
	/* the other device played on under the old name, this one did not: that
	 * save is the later, and it stays */
	put_ago(GBS "Moss.srm", "played there", 5);
	CHECK(rename_game(&GB, "Moss Two.gb", "Moss", &why, &done) && !done.failed);
	CHECK(reads(GBS "Moss.srm", "played there") && reads(GBS "Moss Two.srm", "played as Moss"));
	CHECK(!with(GBS, "sync-conflict", NULL));

	printf("another save under the new name: taken, and nothing is touched:\n");
	/* both played, here and there */
	game("Fern");
	CHECK(rename_game(&GB, "Fern.gb", "Fern Two", &why, &done) && !done.failed);
	put_ago(GBS "Fern Two.srm", "played here", 40);
	put_ago(GBS "Fern.srm", "played there", 30);
	CHECK(!rename_game(&GB, "Fern Two.gb", "Fern", &why, &done) && why == GR_TAKEN);
	CHECK(reads(GBS "Fern.srm", "played there") && reads(GBS "Fern Two.srm", "played here") &&
	      there("Roms/Game Boy/Fern Two.gb"));
	/* a clock that is wrong: played under both names, in the same second and
	 * with the same size as before */
	game("Rush");
	CHECK(rename_game(&GB, "Rush.gb", "Rush Two", &why, &done) && !done.failed);
	put_ago(GBS "Rush.srm", "Rush sav2", 7200);
	put_ago(GBS "Rush Two.srm", "Rush sav3", 7200);
	CHECK(!rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && why == GR_TAKEN);
	/* played here alone, and Syncthing could not tell the two apart */
	put_ago(GBS "Rush.srm", "Rush save", 7200);
	CHECK(!rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && why == GR_TAKEN);
	put_ago(GBS "Rush Two.srm", "Rush sav3", 100);
	CHECK(rename_game(&GB, "Rush Two.gb", "Rush", &why, &done) && reads(GBS "Rush.srm", "Rush sav3"));
	/* another game's, and with the same save another one's slot: straight back
	 * the first has all its own */
	game("Reed");
	put_ago(GBS "Reed Two.srm", "another game's", 600);
	CHECK(!rename_game(&GB, "Reed.gb", "Reed Two", &why, &done) && why == GR_TAKEN && whole("Reed", "Reed"));
	unlink_rel(GBS "Reed Two.srm");
	put_ago(GBT "Reed Two.gb.1.state", "another game's", 600);
	CHECK(!rename_game(&GB, "Reed.gb", "Reed Two", &why, &done) && why == GR_TAKEN && whole("Reed", "Reed"));
	CHECK(!there(GBS "Reed Two.srm") && reads(GBT "Reed Two.gb.1.state", "another game's"));
	/* a name left by another game: its mark is not for this one */
	game("Lily");
	game("Rose");
	CHECK(rename_game(&GB, "Lily.gb", "Lily Two", &why, &done) && !done.failed);
	CHECK(!rename_game(&GB, "Rose.gb", "Lily", &why, &done) && why == GR_TAKEN);
	CHECK(whole("Lily", "Lily") && whole("Rose", "Rose"));
	/* From before Sync: only a save at the top of Saves/, and the new name has
	 * one in the console's folder, which would be read first */
	put("Roms/Game Boy/Birch Two.gb", "rom");
	put_ago("Saves/Birch Two.srm", "top save", 90000);
	put_ago(GBS "Birch.srm", "Birch save", 7200);
	CHECK(!rename_game(&GB, "Birch Two.gb", "Birch", &why, &done) && why == GR_TAKEN);
	CHECK(reads("Saves/Birch Two.srm", "top save") && reads(GBS "Birch.srm", "Birch save"));
	/* the clock alone: the save there is the same one */
	game("Dew");
	CHECK(rename_game(&GB, "Dew.gb", "Dew Two", &why, &done) && !done.failed);
	put_ago(GBS "Dew.rtc", "clock there", 60);
	put_ago(GBS "Dew Two.rtc", "clock here", 50);
	CHECK(rename_game(&GB, "Dew Two.gb", "Dew", &why, &done) && !done.failed && reads(GBS "Dew.srm", "Dew save"));

	printf("a game with none, and a name whose saves stayed:\n");
	{
		static const char *const KEPT[] = { GBS "Fir.srm", GBT "Fir.gb.auto.state", GBT "Fir.gb.3.state" };

		for (int k = 0; k < 6; k++) {
			/* nothing of its own, and an Auto alone */
			put("Roms/Game Boy/Fir Two.gb", "rom");
			if (k >= 3) put_ago(GBT "Fir Two.gb.auto.state", "Two's auto", 60);
			put_ago(KEPT[k % 3], "a deleted game's", 7200);
			CHECK(!rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && why == GR_TAKEN);
			CHECK(there("Roms/Game Boy/Fir Two.gb") && reads(KEPT[k % 3], "a deleted game's"));
			sweep("Fir");
		}
		/* with a save, and a slot there that is not this game's */
		game("Fir Two");
		put_ago(KEPT[2], "a deleted game's", 7200);
		CHECK(!rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && why == GR_TAKEN && whole("Fir Two", "Fir Two"));
		/* the same save under both: the same game, renamed and played on
		 * another device, and its slot comes along */
		put_ago(GBS "Fir.srm", "Fir Two save", 7200);
		CHECK(rename_game(&GB, "Fir Two.gb", "Fir", &why, &done) && !done.failed && reads(KEPT[2], "a deleted game's"));
		sweep("Fir");
	}

	printf("no save, or half of one, pushes a good one away:\n");
	/* the power cut off its save: Diatom has it beside it, or not at all */
	for (int k = 0; k < 4; k++) {
		game("Elm");
		CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed);
		put_ago(GBT "Elm Two.gb.auto.state", "auto as Two", 40);
		if (k < 2) put_ago(GBS "Elm Two.srm", "", 41);
		else unlink_rel(GBS "Elm Two.srm");
		if (k % 2) put_ago(GBS "Elm Two.srm.tmp", "played as Two", 41);
		CHECK(!rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && why == GR_TAKEN);
		CHECK(whole("Elm", "Elm") && reads(GBT "Elm Two.gb.auto.state", "auto as Two") &&
		      !with(GBS ".stversions", "Elm~", NULL));
		sweep("Elm");
	}
	/* and nothing else of it: no save, no Auto, no slot */
	for (int k = 0; k < 4; k++) {
		game("Elm");
		CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed);
		if (k < 2) put_ago(GBS "Elm Two.srm", "", 41);
		else unlink_rel(GBS "Elm Two.srm");
		if (k % 2) put_ago(GBS "Elm Two.srm.tmp", "played as Two", 41);
		unlink_rel(GBT "Elm Two.gb.auto.state");
		unlink_rel(GBT "Elm Two.gb.1.state");
		if (k == 2) {
			/* no trace of a newer one: the game has what it left */
			CHECK(rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && !done.failed);
		} else CHECK(!rename_game(&GB, "Elm Two.gb", "Elm", &why, &done) && why == GR_TAKEN);
		CHECK(whole("Elm", "Elm") && (k % 2 == 0 || reads(GBS "Elm Two.srm.tmp", "played as Two")));
		sweep("Elm");
	}
	/* an empty one there is none: the good one goes there */
	game("Elm");
	put_ago(GBS "Elm Two.srm", "", 10);
	CHECK(rename_game(&GB, "Elm.gb", "Elm Two", &why, &done) && !done.failed && whole("Elm Two", "Elm"));
	sweep("Elm");
	/* a game on this card has it: the name is taken, as with Sync off */
	game("Sedge");
	put("Roms/Game Boy/Sedge Two/Sedge Three.gb", "rom");
	put(GBS "Sedge Three.srm", "its own");
	CHECK(!rename_game(&GB, "Sedge.gb", "Sedge Three", &why, &done) && why == GR_TAKEN);

	printf("the same rename on another device, and a part of the files there:\n");
	/* its copies came by Sync: nothing to do but the game */
	game("Iris");
	put_ago(GBS "Iris Two.srm", "Iris save", 7200);
	put_ago(GBS "Iris Two.rtc", "Iris clock", 7200);
	put_ago(GBT "Iris Two.gb.auto.state", "Iris auto", 7200);
	put_ago(GBT "Iris Two.gb.auto.bmp", "Iris picture", 7200);
	put_ago(GBT "Iris Two.gb.1.state", "Iris slot", 7200);
	CHECK(rename_game(&GB, "Iris.gb", "Iris Two", &why, &done) && !done.failed && !done.copied);
	CHECK(whole("Iris", "Iris") && whole("Iris Two", "Iris") && !with(GBS, "Iris Two.sync", NULL));
	/* the states under one name, the save under the other, as an older version
	 * left them: no telling whose that save is, and both stay */
	game("Yew");
	{
		char a[1200], b[1200];

		static const char *const T[] = { "auto.state", "auto.bmp", "1.state" };
		for (int i = 0; i < 3; i++) {
			snprintf(a, sizeof a, "%s/" GBT "Yew.gb.%s", root, T[i]);
			snprintf(b, sizeof b, "%s/" GBT "Yew Two.gb.%s", root, T[i]);
			rename(a, b);
		}
		snprintf(a, sizeof a, "%s/Roms/Game Boy/Yew.gb", root);
		snprintf(b, sizeof b, "%s/Roms/Game Boy/Yew Two.gb", root);
		rename(a, b);
	}
	CHECK(!rename_game(&GB, "Yew Two.gb", "Yew", &why, &done) && why == GR_TAKEN);
	CHECK(reads(GBS "Yew.srm", "Yew save") && reads(GBT "Yew Two.gb.auto.state", "Yew auto") &&
	      reads(GBT "Yew Two.gb.1.state", "Yew slot") && !there(GBS "Yew Two.srm"));
	sweep("Yew");

	printf("every case of a file under the old name and the new:\n");
	every_case();

	printf("a power cut in the middle, no room, and a game that will not move:\n");
	game("Oak");
	{
		static char big[200001];
		int st;

		memset(big, 'o', sizeof big - 1);
		put(GBT "Oak.gb.1.state", big);
		for (int cut = 1; cut >= 0; cut--) {
			/* No byte past 131072, the end of the copy's second piece: the
			 * process dies there as in a cut, or the write fails as on a full
			 * card. The save and the Auto are copied by then, slot 1 is half */
			st = apart(cut ? "size" : "full", 131072, "Oak.gb", "Oak Two");
			CHECK(cut ? WIFSIGNALED(st) : WIFEXITED(st) && !WEXITSTATUS(st));
			CHECK(there("Roms/Game Boy/Oak.gb") && !there("Roms/Game Boy/Oak Two.gb"));
			CHECK(reads(GBS "Oak.srm", "Oak save") && reads(GBT "Oak.gb.auto.state", "Oak auto") &&
			      there(GBT "Oak.gb.1.state"));
			CHECK(!there(GBS "Oak Two.srm") && !there(GBS "Oak Two.rtc") && !there(GBT "Oak Two.gb.auto.state") &&
			      !there(GBT "Oak Two.gb.1.state"));
			/* what the cut left has a name Sync ignores; no room leaves nothing */
			CHECK(!!with(GBT, "Oak Two", NULL) == !!cut && with(GBT, "Oak Two", NULL) == with(GBT, ".zyperos-new", NULL));
		}
	}
	sweep("Oak");
	game("Oak");
	if (geteuid()) {
		char dir[1200];

		/* the game will not move: also where the copies went over a save the
		 * first rename left, which is there again */
		snprintf(dir, sizeof dir, "%s/Game Boy", roms);
		chmod(dir, 0555);
		CHECK(!rename_game(&GB, "Oak.gb", "Oak Two", &why, &done));
		chmod(dir, 0755);
		CHECK(!with(GBS, "Oak Two", NULL) && !with(GBT, "Oak Two", NULL) && whole("Oak", "Oak"));
		CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
		put_ago(GBS "Oak Two.srm", "played as Two", 50);
		put_ago(GBT "Oak Two.gb.auto.state", "auto as Two", 49);
		chmod(dir, 0555);
		CHECK(!rename_game(&GB, "Oak Two.gb", "Oak", &why, &done));
		chmod(dir, 0755);
		CHECK(whole("Oak", "Oak") && age(GBS "Oak.srm") > 7000 && reads(GBS "Oak Two.srm", "played as Two"));
		CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));
		/* and once it does, the way back is as if nothing had been */
		CHECK(rename_game(&GB, "Oak Two.gb", "Oak", &why, &done) && reads(GBS "Oak.srm", "played as Two"));
		sweep("Oak");
	} else {
		printf("  skipped: a game that will not move, a file's mode does not stop root\n");
	}
	/* A rename back, cut off at each of its writes, and the card failing at
	 * each: under both names there is a whole save at any moment */
	for (int fail = 0; fail < 2; fail++) {
		bool ended = false;
		int n;

		for (n = 1; n < 200 && !ended; n++) {
			bool moved, all;
			int st;

			sweep("Oak");
			game("Oak");
			CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
			put_ago(GBS "Oak Two.srm", "played as Two", 50);
			put_ago(GBT "Oak Two.gb.auto.state", "auto as Two", 49);
			st = apart(fail ? "fail" : "cut", n, "Oak Two.gb", "Oak");
			ended = WIFEXITED(st) && WEXITSTATUS(st) == 3;
			moved = there("Roms/Game Boy/Oak.gb");
			all = reads(GBS "Oak Two.srm", "played as Two") && reads(GBT "Oak Two.gb.auto.state", "auto as Two") &&
			      (reads(GBS "Oak.srm", "played as Two") || (!moved && reads(GBS "Oak.srm", "Oak save"))) &&
			      (reads(GBT "Oak.gb.auto.state", "auto as Two") || (!moved && reads(GBT "Oak.gb.auto.state", "Oak auto"))) &&
			      reads(GBS "Oak.rtc", "Oak clock") && reads(GBT "Oak.gb.1.state", "Oak slot");
			/* the one that lost its place is in the older copies */
			all = all && (!reads(GBS "Oak.srm", "played as Two") || with(GBS ".stversions", "Oak~", "Oak save") >= 1);
			/* a card that failed, and the game where it was: nothing is changed */
			if (fail && !moved) all = all && whole("Oak", "Oak") && !with(GBS, "zyperos-new", NULL);
			if (!all) printf("  (%s at write %d%s)\n", fail ? "a card that failed" : "a power cut", n, moved ? ", the game moved" : "");
			CHECK(all);
			if (moved) continue;
			/* and the next try ends it */
			CHECK(rename_game(&GB, "Oak Two.gb", "Oak", &why, &done) && !done.failed &&
			      reads(GBS "Oak.srm", "played as Two") && reads(GBT "Oak.gb.auto.state", "auto as Two"));
			CHECK(!with(GBS, "zyperos-new", NULL) && !with(GBT, "zyperos-new", NULL));
		}
		CHECK(ended && n > 10);
		printf("  %s at each of %d writes\n", fail ? "a card that fails" : "a power cut", n - 2);
	}
	sweep("Oak");
	game("Oak");
	/* Cut off between two copies' names: the next one ends it, and asks nothing */
	put_ago(GBS "Oak Two.srm", "Oak save", 7200);
	put(GBT "Oak Two.gb.auto.state.zyperos-new", "Oak a");
	CHECK(rename_game(&GB, "Oak.gb", "Oak Two", &why, &done) && !done.failed);
	CHECK(reads(GBS "Oak Two.srm", "Oak save") && reads(GBT "Oak Two.gb.auto.state", "Oak auto") &&
	      there(GBT "Oak Two.gb.1.state") && !with(GBS, "Oak Two.sync", NULL) && !with(GBT, "zyperos-new", NULL));

	printf("a PSP game's saves of many files, and a folder that is the game:\n");
	put("Roms/PSP/Rush.iso", "iso");
	put("Saves/PSP/SAVEDATA/ULUS10041DATA00/PARAM.SFO", "sfo");
	put("Saves/PSP/SAVEDATA/ULUS10041DATA00/DATA.BIN", "data");
	put("shared/.zyperos/PSP/Rush.iso.auto.state", "psp auto");
	CHECK(rename_game(&PSP, "Rush.iso", "Rush Two", &why, &done) && !done.failed);
	CHECK(reads("Saves/PSP/SAVEDATA/ULUS10041DATA00/PARAM.SFO", "sfo") &&
	      reads("Saves/PSP/SAVEDATA/ULUS10041DATA00/DATA.BIN", "data"));
	CHECK(reads("shared/.zyperos/PSP/Rush.iso.auto.state", "psp auto") &&
	      reads("shared/.zyperos/PSP/Rush Two.iso.auto.state", "psp auto"));
	put("Roms/ScummVM/Tent/tent.scummvm", "tent");
	put("shared/.zyperos/ScummVM/Tent.auto.state", "tent auto");
	CHECK(rename_game(&SCUMM, "Tent/tent.scummvm", "Tent Two", &why, &done) && !done.failed);
	CHECK(there("shared/.zyperos/ScummVM/Tent.auto.state") && there("shared/.zyperos/ScummVM/Tent Two.auto.state"));

	printf("OpenBOR's own saves:\n");
	put("Roms/OpenBOR/Fists.pak", "pak");
	put("Saves/openbor/Saves/Fists.sav", "bor save");
	put("Saves/openbor/Saves/Fists.hi", "bor scores");
	CHECK(rename_game(&BOR, "Fists.pak", "Fists Two", &why, &done) && !done.failed);
	CHECK(reads("Saves/openbor/Saves/Fists.sav", "bor save") && reads("Saves/openbor/Saves/Fists Two.sav", "bor save") &&
	      reads("Saves/openbor/Saves/Fists.hi", "bor scores") && reads("Saves/openbor/Saves/Fists Two.hi", "bor scores"));
	put_ago("Saves/openbor/Saves/Fists Two.sav", "bor played", 9);
	CHECK(rename_game(&BOR, "Fists Two.pak", "Fists", &why, &done) && !done.failed);
	CHECK(reads("Saves/openbor/Saves/Fists.sav", "bor played") &&
	      with("Saves/openbor/.stversions/Saves", "Fists~", "bor save") == 1);
	/* nothing asks about these: a name that another's have is taken */
	put("Saves/openbor/Saves/Fists Four.sav", "another's");
	CHECK(!rename_game(&BOR, "Fists.pak", "Fists Four", &why, &done) && why == GR_TAKEN);
	CHECK(there("Roms/OpenBOR/Fists.pak"));

	printf("a part of it shared, a change of capitals, and Sync off again:\n");
	CHECK(gr_synced(true, ~0u) == (GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS) && !gr_synced(false, ~0u) &&
	      !gr_synced(true, 0));
	for (int k = 0; k < 2; k++) {
		g_sync = k ? GD_SYNC_STATES : GD_SYNC_SAVES;
		game("Ivy");
		CHECK(rename_game(&GB, "Ivy.gb", "Ivy Two", &why, &done) && !done.failed && whole("Ivy Two", "Ivy"));
		CHECK(there(GBS "Ivy.srm") == !k && there(GBS "Ivy.rtc") == !k && there(GBT "Ivy.gb.auto.state") == k &&
		      there(GBT "Ivy.gb.1.state") == k);
		sweep("Ivy");
	}
	g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
	CHECK(rename_game(&GB, "Reed.gb", "REED", &why, &done) && !done.failed);
	CHECK(there(GBS "REED.srm"));
	g_sync = 0;
	game("Ash");
	CHECK(rename_game(&GB, "Ash.gb", "Ash Two", &why, &done) && !done.failed && !done.copied);
	CHECK(whole("Ash Two", "Ash") && !with(GBS, "Ash.", NULL) && !with(GBT, "Ash.", NULL));
}

int main(int argc, char **argv)
{
	char dev[400], lib[400], t[256];
	gr_why why;
	gr_done done;
	game_meta m = { 0 };

	g_self = argv[0];
	if (argc == 6) snprintf(root, sizeof root, "%s", argv[1]);
	else if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(saves, sizeof saves, "%s/Saves", root);
	snprintf(states, sizeof states, "%s/shared/.zyperos", root);
	snprintf(cheats, sizeof cheats, "%s/Cheats", root);
	put("userdata/.keep", "");
	put("shared/.zyperos/.keep", "");
	snprintf(dev, sizeof dev, "%s/userdata/zyperos.db", root);
	snprintf(lib, sizeof lib, "%s/library.db", states);
	CHECK(db_init(dev, lib, NULL));
	fav_load();
	if (argc == 6) return apart_run(argv);

	/* A cartridge with everything, beside a .gbc of its stem on another
	 * shelf, which shares its save */
	put("Roms/Game Boy/Tetris (World).gb", "rom");
	put("Roms/Game Boy/Tetris (World) (Rev 1).gb", "rom");
	put("Roms/Game Boy/.media/Tetris (World).png", "png");
	put("Roms/Game Boy/.media/Tetris (World).mp4", "mp4");
	put("Roms/Game Boy/.media/.before/Tetris (World).png", "png");
	put("Roms/Game Boy/.cheevos/Tetris (World).set", "set");
	/* Its cheats (src/cheats.h), and the Rev 1's, which stay */
	put("Cheats/Game Boy/Tetris (World).cht", "cht");
	put("Cheats/Game Boy/Tetris (World).gb.cht", "cht");
	put("Cheats/Game Boy/.libretro/Tetris (World)/Tetris (World) (Game Genie).cht", "cht");
	put("Cheats/Game Boy/Tetris (World) (Rev 1).cht", "cht");
	put("Roms/Game Boy Color/Tetris (World).gbc", "rom");
	put("Saves/Tetris (World).srm", "save");
	put("Saves/Tetris (World) (Rev 1).srm", "rev1");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.auto.state", "st");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.auto.bmp", "bmp");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.3.state", "st");
	put("shared/.zyperos/Game Boy/Tetris (World).gb.undo.state", "st");   /* Undo Load's */
	put("shared/.zyperos/Game Boy/Tetris (World) (Rev 1).gb.auto.state", "st");
	snprintf(m.title, sizeof m.title, "Tetris");
	snprintf(m.year, sizeof m.year, "1989");
	CHECK(db_game_set(db_lib(), "Game Boy", "Tetris (World).gb", &m));
	fav_toggle("GB", "Tetris (World).gb");
	fav_save();
	session("GB", "Tetris (World).gb", 100);
	session("GB", "Tetris (World).gb", 200);
	session("GBC", "Tetris (World).gbc", 300);
	db_set_str(db_lib(), "pak.GB.Tetris (World).gb", "memory");
	db_set_str(db_lib(), "artsrc.Game Boy/Tetris (World)", "lr");
	db_set_str(db_lib(), "map.GB.Tetris (World).gb", "a:b,b:a");
	db_set_str(db_lib(), "stick.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "lstick.GB.Tetris (World).gb", "off");
	db_set_str(db_lib(), "cheats.GB.Tetris (World).gb", "0badf00d");
	db_set_str(db_lib(), "cheats-asked.GB.Tetris (World).gb", "1");
	db_set_str(db_lib(), "map.GB.Tetris (World) (Rev 1).gb", "x:y");

	printf("names:\n");
	{
		char o[256];

		CHECK(gr_name_ok("  Tetris DX  ", o, sizeof o) && !strcmp(o, "Tetris DX"));
		CHECK(gr_name_ok("Pok\xc3\xa9mon Red", o, sizeof o));
		CHECK(!gr_name_ok("", o, sizeof o) && !gr_name_ok("   ", o, sizeof o));
		CHECK(!gr_name_ok(".hidden", o, sizeof o) && !gr_name_ok("dots.", o, sizeof o));
		CHECK(!gr_name_ok("a/b", o, sizeof o) && !gr_name_ok("a\\b", o, sizeof o) &&
		      !gr_name_ok("a:b", o, sizeof o) && !gr_name_ok("a*b", o, sizeof o) &&
		      !gr_name_ok("a?b", o, sizeof o) && !gr_name_ok("a\"b", o, sizeof o) &&
		      !gr_name_ok("a<b", o, sizeof o) && !gr_name_ok("a|b", o, sizeof o) &&
		      !gr_name_ok("a\tb", o, sizeof o));
		CHECK(!gr_name_ok("bad \xc3", o, sizeof o));
		CHECK(gr_renames("mgba", "Tetris (World).gb", 0) && !gr_renames("fbneo", "mslug.zip", 0) &&
		      !gr_renames("mame2003_plus", "galaga.zip", 0) && !gr_renames("port", "Celeste.sh", 0) &&
		      !gr_renames("flycast2021", "ikaruga.zip", 0) && gr_renames("flycast2021", "Crazy Taxi.chd", 0) &&
		      !gr_renames("mgba", "neogeo.zip", 0));
		/* Past the folders of games it is kept in */
		CHECK(gr_renames("mgba", "Rom Hacks/Pokemon Brown.gb", 9) &&
		      !gr_renames("flycast2021", "NAOMI/ikaruga.zip", 5) &&
		      gr_renames("flycast2021", "Crazy Taxi/ct.zip", 0) &&
		      !gr_renames("mgba", "BIOS/neogeo.zip", 4) &&
		      !gr_renames("mgba", "../x.gb", 2) && !gr_renames("mgba", "a//x.gb", 2) &&
		      !gr_renames("mgba", "x.gb", 4) && !gr_renames("mgba", "Rom Hacks", 9));
		CHECK(!strcmp(gd_state_base("Tekken 6/EBOOT.PBP", "Tekken 6", false), "Tekken 6") &&
		      !strcmp(gd_state_base("Rom Hacks/x.gb", "x", false), "x.gb") &&
		      !strcmp(gd_state_base("x.gb", "x", true), "x.gb"));
	}

	printf("a cartridge:\n");
	CHECK(rename_game(&GB, "Tetris (World).gb", "Tetris DX Test", &why, &done) && why == GR_OK);
	CHECK(!done.failed && done.copied == 1);
	CHECK(!there("Roms/Game Boy/Tetris (World).gb") && there("Roms/Game Boy/Tetris DX Test.gb"));
	CHECK(there("Roms/Game Boy/Tetris (World) (Rev 1).gb"));                 /* the neighbour */
	CHECK(there("Saves/Tetris (World).srm") && there("Saves/Tetris DX Test.srm"));   /* copied */
	CHECK(there("Saves/Tetris (World) (Rev 1).srm"));
	CHECK(there("Roms/Game Boy/.media/Tetris DX Test.png") && !there("Roms/Game Boy/.media/Tetris (World).png"));
	CHECK(there("Roms/Game Boy/.media/Tetris DX Test.mp4"));
	CHECK(there("Roms/Game Boy/.media/.before/Tetris DX Test.png"));
	CHECK(there("Roms/Game Boy/.cheevos/Tetris DX Test.set"));
	/* its cheats follow it; the Rev 1's stay */
	CHECK(there("Cheats/Game Boy/Tetris DX Test.cht") && !there("Cheats/Game Boy/Tetris (World).cht"));
	CHECK(there("Cheats/Game Boy/Tetris DX Test.gb.cht") && !there("Cheats/Game Boy/Tetris (World).gb.cht"));
	CHECK(there("Cheats/Game Boy/.libretro/Tetris DX Test/Tetris (World) (Game Genie).cht") &&
	      !there("Cheats/Game Boy/.libretro/Tetris (World)"));
	CHECK(there("Cheats/Game Boy/Tetris (World) (Rev 1).cht"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris DX Test.gb.auto.state") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.auto.bmp") &&
	      there("shared/.zyperos/Game Boy/Tetris DX Test.gb.3.state") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.auto.state"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris DX Test.gb.undo.state") &&
	      !there("shared/.zyperos/Game Boy/Tetris (World).gb.undo.state"));
	CHECK(there("shared/.zyperos/Game Boy/Tetris (World) (Rev 1).gb.auto.state"));
	CHECK(!db_game_title(db_lib(), "Game Boy", "Tetris DX Test.gb", t, sizeof t));   /* emptied */
	CHECK(db_game_get(db_lib(), "Game Boy", "Tetris DX Test.gb", &m) && !strcmp(m.year, "1989"));
	CHECK(!db_game_get(db_lib(), "Game Boy", "Tetris (World).gb", &m));
	CHECK(fav_is("GB", "Tetris DX Test.gb") && !fav_is("GB", "Tetris (World).gb"));
	fav_load();
	CHECK(fav_is("GB", "Tetris DX Test.gb") && !fav_is("GB", "Tetris (World).gb"));
	CHECK(db_get_str(db_lib(), "pak.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "memory"));
	CHECK(!db_has(db_lib(), "pak.GB.Tetris (World).gb"));
	/* rename_moves_map_and_stick */
	CHECK(db_get_str(db_lib(), "map.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "a:b,b:a"));
	CHECK(db_get_str(db_lib(), "stick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "1"));
	CHECK(!db_has(db_lib(), "map.GB.Tetris (World).gb") && !db_has(db_lib(), "stick.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "map.GB.Tetris (World) (Rev 1).gb"));            /* the neighbour's */
	/* and its own Left Stick as D-pad (src/lstick.h) */
	CHECK(db_get_str(db_lib(), "lstick.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "off"));
	CHECK(!db_has(db_lib(), "lstick.GB.Tetris (World).gb"));
	/* Its cheats that are on, and its first cheat's question, follow it */
	CHECK(db_get_str(db_lib(), "cheats.GB.Tetris DX Test.gb", t, sizeof t, NULL) && !strcmp(t, "0badf00d"));
	CHECK(db_has(db_lib(), "cheats-asked.GB.Tetris DX Test.gb"));
	CHECK(!db_has(db_lib(), "cheats.GB.Tetris (World).gb"));
	CHECK(db_has(db_lib(), "artsrc.Game Boy/Tetris DX Test") && !db_has(db_lib(), "artsrc.Game Boy/Tetris (World)"));
	CHECK(db_has(db_lib(), "sess.100.100.GB\tTetris DX Test.gb") && db_has(db_lib(), "sess.200.200.GB\tTetris DX Test.gb"));
	CHECK(!db_has(db_lib(), "sess.100.100.GB\tTetris (World).gb"));
	CHECK(db_has(db_lib(), "sess.300.300.GBC\tTetris (World).gbc"));       /* the other's */

	printf("its saves in the console's folder, its clock and the installer's backups:\n");
	put("Roms/Game Boy/Pokemon Gold.gb", "rom");
	put("Saves/Game Boy/Pokemon Gold.srm", "save");
	put("Saves/Game Boy/Pokemon Gold.rtc", "clock");
	put("Saves/Game Boy/Pokemon Gold.srm.bak", "older");
	put("Saves/Game Boy/Pokemon Gold.srm.bak3", "oldest");                    /* .bak2 restored */
	put("Saves/Pokemon Gold.rtc", "flat clock");
	put("Saves/Pokemon Gold.srm.bak", "flat older");
	put("shared/.zyperos/Game Boy/Pokemon Gold.gb.1.state.bak", "state older");
	put("shared/.zyperos/Game Boy/Pokemon Gold.gb.1.bmp.bak", "picture older");
	/* not its backups: another game's, and names that only start like one */
	put("Saves/Game Boy/Pokemon Gold (Rev 1).srm.bak", "the other's");
	put("Saves/Game Boy/Pokemon Gold.srm.bak1", "not a backup");
	put("Saves/Game Boy/Pokemon Gold.srm.bakup", "not a backup");
	put("Saves/Game Boy/Pokemon Gold.srm.bak02", "not a backup");
	CHECK(rename_game(&GB, "Pokemon Gold.gb", "Pokemon Gold Test", &why, &done) && why == GR_OK);
	CHECK(!done.failed && !done.copied);
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm") && !there("Saves/Game Boy/Pokemon Gold.srm"));
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.rtc") && !there("Saves/Game Boy/Pokemon Gold.rtc"));
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm.bak") && there("Saves/Game Boy/Pokemon Gold Test.srm.bak3"));
	CHECK(!there("Saves/Game Boy/Pokemon Gold.srm.bak") && !there("Saves/Game Boy/Pokemon Gold.srm.bak3"));
	CHECK(there("Saves/Pokemon Gold Test.rtc") && !there("Saves/Pokemon Gold.rtc"));
	CHECK(there("Saves/Pokemon Gold Test.srm.bak") && !there("Saves/Pokemon Gold.srm.bak"));
	CHECK(there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.state.bak") &&
	      there("shared/.zyperos/Game Boy/Pokemon Gold Test.gb.1.bmp.bak"));
	CHECK(there("Saves/Game Boy/Pokemon Gold (Rev 1).srm.bak") && there("Saves/Game Boy/Pokemon Gold.srm.bak1") &&
	      there("Saves/Game Boy/Pokemon Gold.srm.bakup") && there("Saves/Game Boy/Pokemon Gold.srm.bak02"));
	/* a backup under the new name already there: refused, nothing moved */
	put("Saves/Game Boy/Lone Test.srm.bak", "someone else's");
	CHECK(!rename_game(&GB, "Pokemon Gold Test.gb", "Lone Test", &why, &done) && why == GR_TAKEN);
	CHECK(there("Saves/Game Boy/Pokemon Gold Test.srm.bak") && there("Roms/Game Boy/Pokemon Gold Test.gb"));

	/* A game played before Sync was on has two saves: the old one at the top of
	 * Saves/, and the one played since in the console's folder, which is read
	 * first. Both take the new name, or the game starts from the old one */
	printf("a save from before Sync, and the one played since:\n");
	put("Roms/Game Boy/Kirby (USA).gb", "rom");
	put("Saves/Kirby (USA).srm", "before Sync");
	put("Saves/Game Boy/Kirby (USA).srm", "played since");
	put("Saves/Game Boy/Kirby (USA).srm.unread", "old");
	put("Saves/Game Boy/Kirby (USA).srm.tmp", "no name yet");
	put("Saves/Game Boy/.Kirby (USA).srm.unread-newer", "newer");
	put("Saves/Game Boy/.Kirby (USA).srm.zyperos-kept", "half");
	CHECK(rename_game(&GB, "Kirby (USA).gb", "Kirby", &why, &done) && !done.failed && !done.copied);
	CHECK(reads("Saves/Game Boy/Kirby.srm", "played since") && reads("Saves/Kirby.srm", "before Sync"));
	CHECK(!there("Saves/Game Boy/Kirby (USA).srm") && !there("Saves/Kirby (USA).srm"));
	CHECK(there("Saves/Game Boy/Kirby.srm.unread") && there("Saves/Game Boy/Kirby.srm.tmp") &&
	      there("Saves/Game Boy/.Kirby.srm.unread-newer") && there("Saves/Game Boy/.Kirby.srm.zyperos-kept"));
	CHECK(!there("Saves/Game Boy/Kirby (USA).srm.unread") && !there("Saves/Game Boy/Kirby (USA).srm.tmp") &&
	      !there("Saves/Game Boy/.Kirby (USA).srm.unread-newer") &&
	      !there("Saves/Game Boy/.Kirby (USA).srm.zyperos-kept"));
	/* Stopped before either save: the new name has none, and never the old one
	 * alone. Between the two: it has the one played since */
	g_stop = "Saves/Game Boy/Kirby.srm";
	CHECK(rename_game(&GB, "Kirby.gb", "Kirby A", &why, &done));
	CHECK(!there("Saves/Kirby A.srm") && !there("Saves/Game Boy/Kirby A.srm"));
	CHECK(reads("Saves/Game Boy/Kirby.srm", "played since") && reads("Saves/Kirby.srm", "before Sync"));
	put("Roms/Game Boy/Kirby.gb", "rom");
	g_stop = "Saves/Kirby.srm";
	CHECK(rename_game(&GB, "Kirby.gb", "Kirby B", &why, &done));
	CHECK(reads("Saves/Game Boy/Kirby B.srm", "played since") && !there("Saves/Kirby B.srm"));
	CHECK(reads("Saves/Kirby.srm", "before Sync"));
	g_stop = NULL;
	/* The card refuses the console's folder: the one at the top stays too, or
	 * the new name would start from it. The same when the console's is one with
	 * no name yet. Said as files that stayed */
	if (geteuid()) {
		static const char *const HAS[] = { "Saves/Game Boy/Metroid.srm", "Saves/Game Boy/Metroid.srm.tmp" };
		char dir[1200], at[1200];

		snprintf(dir, sizeof dir, "%s/Game Boy", saves);
		for (int k = 0; k < 2; k++) {
			put("Roms/Game Boy/Metroid.gb", "rom");
			put(HAS[k], "played since");
			put("Saves/Metroid.srm", "before Sync");
			put("Saves/Metroid.rtc", "its clock");
			put("Saves/Metroid.srm.unread", "old");
			chmod(dir, 0555);
			CHECK(rename_game(&GB, "Metroid.gb", k ? "Metroid B" : "Metroid A", &why, &done) && done.failed == 4);
			chmod(dir, 0755);
			CHECK(reads(HAS[k], "played since") && reads("Saves/Metroid.srm", "before Sync"));
			CHECK(there("Saves/Metroid.rtc") && there("Saves/Metroid.srm.unread"));
			CHECK(!there("Saves/Metroid A.srm") && !there("Saves/Metroid B.srm") &&
			      !there("Saves/Metroid A.rtc") && !there("Saves/Metroid B.rtc"));
			snprintf(at, sizeof at, "%s/%s", root, HAS[k]);
			unlink(at);
		}
	} else {
		printf("  skipped: a card that refuses the console's folder, a file's mode does not stop root\n");
	}
	/* A save in the console's folder under the new name is another game's, or
	 * one a deleted game left there: refused, both as they were */
	put("Saves/Game Boy/Kirby C.srm", "another's");
	CHECK(!rename_game(&GB, "Kirby B.gb", "Kirby C", &why, &done) && why == GR_TAKEN);
	CHECK(reads("Saves/Game Boy/Kirby C.srm", "another's") && reads("Saves/Game Boy/Kirby B.srm", "played since"));
	/* A game of the same stem on another shelf has its own in its folder: this
	 * one's moves, the one at the top is both's and is copied */
	put("Roms/Game Boy/Zelda.gb", "rom");
	put("Roms/Game Boy Color/Zelda.gbc", "rom");
	put("Saves/Zelda.srm", "both's");
	put("Saves/Game Boy/Zelda.srm", "this one's");
	put("Saves/Game Boy Color/Zelda.srm", "the other's");
	CHECK(rename_game(&GB, "Zelda.gb", "Link", &why, &done) && !done.failed && done.copied == 1);
	CHECK(reads("Saves/Game Boy/Link.srm", "this one's") && !there("Saves/Game Boy/Zelda.srm"));
	CHECK(reads("Saves/Link.srm", "both's") && reads("Saves/Zelda.srm", "both's"));
	CHECK(reads("Saves/Game Boy Color/Zelda.srm", "the other's") && !there("Saves/Game Boy Color/Link.srm"));

	printf("refused, nothing moved:\n");
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "a/b", &why, &done) && why == GR_BAD_NAME);
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "Tetris DX Test", &why, &done) && why == GR_SAME);
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "tetris (world) (rev 1)", &why, &done) && why == GR_TAKEN);
	put("Saves/Lone.srm", "someone else's");
	CHECK(!rename_game(&GB, "Tetris DX Test.gb", "Lone", &why, &done) && why == GR_TAKEN);
	CHECK(there("Roms/Game Boy/Tetris DX Test.gb") && !there("Roms/Game Boy/Lone.gb"));
	put("Roms/Arcade/mslug.zip", "set");
	put("Roms/Arcade/neogeo.zip", "bios");
	CHECK(!rename_game(&ARC, "mslug.zip", "Metal Slug", &why, &done) && why == GR_KEEPS_NAME);
	put("Roms/Ports/Celeste.sh", "#!/bin/sh");
	CHECK(!rename_game(&PRT, "Celeste.sh", "Celeste 2", &why, &done) && why == GR_KEEPS_NAME);
	CHECK(there("Roms/Arcade/mslug.zip") && there("Roms/Ports/Celeste.sh"));

	printf("the name shown, for a game whose file keeps its name:\n");
	{
		char o[256], shown[LIB_NAME];
		game_meta dl = { 0 }, got;
		game_list l = { 0 };
		int k;

		/* The rule: which games rename their file, which only the name */
		CHECK(gr_shown_only("fbneo", "mslug.zip", 0) && gr_shown_only("mame2003_plus", "galaga.zip", 0) &&
		      gr_shown_only("port", "Celeste.sh", 0) && gr_shown_only("flycast2021", "ikaruga.zip", 0) &&
		      gr_shown_only("flycast2021", "NAOMI/ikaruga.zip", 5) && gr_shown_only("mgba", "neogeo.zip", 0));
		CHECK(!gr_shown_only("mgba", "Tetris (World).gb", 0) && !gr_shown_only("flycast2021", "Crazy Taxi.chd", 0) &&
		      !gr_shown_only("flycast2021", "Crazy Taxi/ct.zip", 0) && !gr_shown_only("pcsx_rearmed", "Crash (USA).cue", 0));
		for (k = 0; k < 2; k++) {        /* every game is one or the other */
			const char *f = k ? "galaga.zip" : "Tetris (World).gb", *c = k ? "mame" : "mgba";

			CHECK(gr_renames(c, f, 0) != gr_shown_only(c, f, 0));
		}
		CHECK(!gr_shown_only("fbneo", "../x.zip", 2) && !gr_shown_only("fbneo", "", 0) &&
		      !gr_shown_only(NULL, "mslug.zip", 0));
		/* A shown name is a title: what a file's name cannot hold is fine */
		CHECK(gr_shown_ok("  Metal Slug:  Super Vehicle-001/2 ", o, sizeof o) &&
		      !strcmp(o, "Metal Slug: Super Vehicle-001/2"));
		CHECK(gr_shown_ok("", o, sizeof o) && !o[0] && gr_shown_ok("   ", o, sizeof o) && !o[0]);
		CHECK(!gr_shown_ok("bad \xc3", o, sizeof o));

		/* Named: the file and everything by its name stay; no games row */
		put("Saves/mslug.srm", "save");
		put("Roms/Arcade/.media/mslug.png", "png");
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "Metal Slug") == GR_OK);
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug"));
		CHECK(there("Roms/Arcade/mslug.zip") && !there("Roms/Arcade/Metal Slug.zip") &&
		      there("Saves/mslug.srm") && there("Roms/Arcade/.media/mslug.png"));
		CHECK(!db_game_get(db_lib(), "Arcade", "mslug.zip", &got) &&
		      !db_game_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", " Metal  Slug ") == GR_SAME);
		/* The shelf, read again: the scan's names are the player's first */
		lib_scan(roms, "Arcade", ARC.exts, &l);
		for (k = 0; k < l.count; k++)
			if (!strcmp(l.items[k].file, "mslug.zip")) CHECK(!strcmp(l.items[k].title, "Metal Slug"));
			else if (!strcmp(l.items[k].file, "neogeo.zip")) CHECK(!strcmp(l.items[k].title, "neogeo"));
		CHECK(l.count == 2);
		lib_free(&l);

		/* A download of names (db_game_set) writes the title, not the
		 * player's name: the player's is still the one shown */
		snprintf(dl.title, sizeof dl.title, "Metal Slug - Super Vehicle-001");
		snprintf(dl.year, sizeof dl.year, "1996");
		CHECK(db_game_set(db_lib(), "Arcade", "mslug.zip", &dl));
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug"));
		CHECK(db_game_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o) &&
		      !strcmp(o, "Metal Slug - Super Vehicle-001"));
		lib_scan(roms, "Arcade", ARC.exts, &l);
		for (k = 0; k < l.count; k++)
			if (!strcmp(l.items[k].file, "mslug.zip")) CHECK(!strcmp(l.items[k].title, "Metal Slug"));
		lib_free(&l);

		/* Back: an empty name, the downloaded title shown again */
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "") == GR_OK);
		CHECK(!db_user_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));
		lib_display_title(db_lib(), "Arcade", "mslug.zip", "mslug", shown, sizeof shown);
		CHECK(!strcmp(shown, "Metal Slug - Super Vehicle-001"));
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "") == GR_SAME);
		/* ...or that name typed: nothing of the player's kept */
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "MS") == GR_OK);
		CHECK(gr_shown_set("Arcade", "mslug.zip", "mslug", "Metal Slug - Super Vehicle-001") == GR_OK);
		CHECK(!db_user_title(db_lib(), "Arcade", "mslug.zip", o, sizeof o));

		/* A port: its script keeps its name; back is the file's name */
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste Classic") == GR_OK);
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste Classic") && there("Roms/Ports/Celeste.sh"));
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste") == GR_OK);
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste") && !db_user_title(db_lib(), "Ports", "Celeste.sh", o, sizeof o));

		/* Deleted (Delete Game's library rows, gd_forget): the name goes */
		CHECK(gr_shown_set("Ports", "Celeste.sh", "Celeste", "Celeste Classic") == GR_OK);
		gd_forget("Ports", "PRT", "Celeste.sh");
		CHECK(!db_user_title(db_lib(), "Ports", "Celeste.sh", o, sizeof o));
		lib_display_title(db_lib(), "Ports", "Celeste.sh", "Celeste", shown, sizeof shown);
		CHECK(!strcmp(shown, "Celeste"));
		/* A file renamed shows its new name, whatever name was kept */
		CHECK(db_user_title_set(db_lib(), "Game Boy", "Tetris DX Test.gb", "Kept"));
		CHECK(db_user_title_set(db_lib(), "Game Boy", "Tetris DX Redux.gb", "Stale"));
		CHECK(rename_game(&GB, "Tetris DX Test.gb", "Tetris DX Redux", &why, &done) && why == GR_OK);
		CHECK(!db_user_title(db_lib(), "Game Boy", "Tetris DX Test.gb", o, sizeof o) &&
		      !db_user_title(db_lib(), "Game Boy", "Tetris DX Redux.gb", o, sizeof o));
		lib_display_title(db_lib(), "Game Boy", "Tetris DX Redux.gb", "Tetris DX Redux", shown, sizeof shown);
		CHECK(!strcmp(shown, "Tetris DX Redux"));
		CHECK(rename_game(&GB, "Tetris DX Redux.gb", "Tetris DX Test", &why, &done) && why == GR_OK);
	}

	printf("a change of case:\n");
	CHECK(rename_game(&GB, "Tetris DX Test.gb", "TETRIS DX TEST", &why, &done) && why == GR_OK && !done.failed);
	CHECK(listed("Roms/Game Boy", "TETRIS DX TEST.gb") && !listed("Roms/Game Boy", "Tetris DX Test.gb"));
	CHECK(listed("Saves", "TETRIS DX TEST.srm"));

	printf("a disc sheet and a disc folder:\n");
	put("Roms/PlayStation/Crash (USA).cue", "FILE \"Crash (USA).bin\" BINARY");
	put("Roms/PlayStation/Crash (USA).bin", "bin");
	put("Roms/PlayStation/Crash (USA).sbi", "sbi");
	put("Saves/Crash (USA).srm", "card");
	/* files Diatom moved aside */
	put("Saves/Crash (USA).srm.unread", "old");
	put("Saves/Crash (USA).srm.unread2", "older");
	put("Saves/Crash (USA).srm.tmp", "no name yet");
	put("Saves/.Crash (USA).srm.unread-newer", "newer");
	/* and kept as maybe its own data: named by it, so they go along, past one
	 * that a game of the new name left */
	put("Saves/.Crash (USA).srm.zyperos-kept", "half");
	put("Saves/.Crash (USA).srm.zyperos-kept2", "half 2");
	put("Saves/.Crash Bandicoot.srm.zyperos-kept", "another game's");
	put("Roms/PlayStation/Final Fantasy VII/Final Fantasy VII.m3u", "FF7 (Disc 1).chd");
	put("Roms/PlayStation/Final Fantasy VII/FF7 (Disc 1).chd", "chd");
	put("shared/.zyperos/PlayStation/Final Fantasy VII.m3u.auto.state", "st");
	put("Roms/PlayStation/.media/Final Fantasy VII.png", "png");
	CHECK(rename_game(&PS1, "Crash (USA).cue", "Crash Bandicoot", &why, &done) && !done.failed);
	CHECK(there("Roms/PlayStation/Crash Bandicoot.cue") && there("Roms/PlayStation/Crash Bandicoot.sbi"));
	CHECK(there("Roms/PlayStation/Crash (USA).bin") && !there("Roms/PlayStation/Crash Bandicoot.bin"));
	CHECK(there("Saves/Crash Bandicoot.srm") && !there("Saves/Crash (USA).srm"));
	CHECK(there("Saves/Crash Bandicoot.srm.unread") && there("Saves/Crash Bandicoot.srm.unread2") &&
	      there("Saves/.Crash Bandicoot.srm.unread-newer") && !there("Saves/.Crash (USA).srm.unread-newer") &&
	      there("Saves/Crash Bandicoot.srm.tmp") && !there("Saves/Crash (USA).srm.tmp") &&
	      !there("Saves/Crash (USA).srm.unread") && !there("Saves/Crash (USA).srm.unread2"));
	CHECK(there("Saves/.Crash Bandicoot.srm.zyperos-kept") && there("Saves/.Crash Bandicoot.srm.zyperos-kept2") &&
	      there("Saves/.Crash Bandicoot.srm.zyperos-kept3") && !there("Saves/.Crash (USA).srm.zyperos-kept") &&
	      !there("Saves/.Crash (USA).srm.zyperos-kept2"));
	CHECK(rename_game(&PS1, "Final Fantasy VII/Final Fantasy VII.m3u", "FF VII", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "FF VII/Final Fantasy VII.m3u"));
	CHECK(there("Roms/PlayStation/FF VII/FF7 (Disc 1).chd") && !there("Roms/PlayStation/Final Fantasy VII"));
	CHECK(there("shared/.zyperos/PlayStation/Final Fantasy VII.m3u.auto.state"));   /* the disc's */
	CHECK(there("Roms/PlayStation/.media/FF VII.png"));

	printf("a hooked folder:\n");
	put("Roms/ScummVM/Sky/sky.scummvm", "sky");
	put("shared/.zyperos/ScummVM/Sky.auto.state", "st");
	CHECK(rename_game(&SCUMM, "Sky/sky.scummvm", "Beneath a Steel Sky", &why, &done) && !done.failed);
	CHECK(there("Roms/ScummVM/Beneath a Steel Sky/sky.scummvm"));
	CHECK(there("shared/.zyperos/ScummVM/Beneath a Steel Sky.auto.state"));

	printf("in a folder of games:\n");
	put("Roms/Game Boy/Rom Hacks/Pokemon Brown.gb", "rom");
	put("Roms/Game Boy/Rom Hacks/Pokemon Crystal Clear.gb", "rom");
	put("Roms/Game Boy/Rom Hacks/Gen 2/Pokemon Prism.gb", "rom");
	put("Roms/Game Boy/.media/Pokemon Brown.png", "png");
	put("Saves/Pokemon Brown.srm", "save");
	put("shared/.zyperos/Game Boy/Pokemon Brown.gb.auto.state", "st");
	put("shared/.zyperos/Game Boy/Pokemon Prism.gb.auto.state", "st");
	fav_toggle("GB", "Rom Hacks/Pokemon Brown.gb");
	fav_save();
	session("GB", "Rom Hacks/Pokemon Brown.gb", 400);
	CHECK(rename_game(&GB, "Rom Hacks/Pokemon Brown.gb", "Brown Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Rom Hacks/Brown Remix.gb"));
	CHECK(there("Roms/Game Boy/Rom Hacks/Brown Remix.gb") && !there("Roms/Game Boy/Rom Hacks/Pokemon Brown.gb"));
	CHECK(there("Roms/Game Boy/Rom Hacks/Pokemon Crystal Clear.gb") &&      /* the folder stays */
	      there("Roms/Game Boy/Rom Hacks/Gen 2/Pokemon Prism.gb"));
	CHECK(!there("Roms/Game Boy/Brown Remix") && !there("Roms/Game Boy/Brown Remix.gb"));
	CHECK(there("Saves/Brown Remix.srm") && !there("Saves/Pokemon Brown.srm"));
	CHECK(there("shared/.zyperos/Game Boy/Brown Remix.gb.auto.state") &&
	      !there("shared/.zyperos/Game Boy/Pokemon Brown.gb.auto.state"));
	CHECK(there("Roms/Game Boy/.media/Brown Remix.png") && !there("Roms/Game Boy/.media/Pokemon Brown.png"));
	CHECK(fav_is("GB", "Rom Hacks/Brown Remix.gb") && !fav_is("GB", "Rom Hacks/Pokemon Brown.gb"));
	CHECK(db_has(db_lib(), "sess.400.400.GB\tRom Hacks/Brown Remix.gb") &&
	      !db_has(db_lib(), "sess.400.400.GB\tRom Hacks/Pokemon Brown.gb"));
	/* Two folders deep */
	CHECK(rename_game(&GB, "Rom Hacks/Gen 2/Pokemon Prism.gb", "Prism", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Rom Hacks/Gen 2/Prism.gb") && there("Roms/Game Boy/Rom Hacks/Gen 2/Prism.gb"));
	CHECK(there("shared/.zyperos/Game Boy/Prism.gb.auto.state") && !there("Roms/Game Boy/Prism.gb"));
	/* A name another game has in any folder of the shelf: one .media for all */
	CHECK(!rename_game(&GB, "TETRIS DX TEST.gb", "pokemon crystal clear", &why, &done) && why == GR_TAKEN);
	CHECK(!rename_game(&GB, "Rom Hacks/Brown Remix.gb", "Tetris (World) (Rev 1)", &why, &done) &&
	      why == GR_TAKEN);
	CHECK(there("Roms/Game Boy/TETRIS DX TEST.gb") && there("Roms/Game Boy/Rom Hacks/Brown Remix.gb"));

	printf("a disc sheet and a disc folder in a folder of games:\n");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.cue", "FILE \"Spyro Hack.bin\" BINARY");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.bin", "bin");
	put("Roms/PlayStation/PS1 Hacks/Spyro Hack.sbi", "sbi");
	put("Roms/PlayStation/PS1 Hacks/Crash Hack.chd", "chd");    /* two games: a folder of them */
	put("Roms/PlayStation/Spyro Hack.sbi", "another's");
	put("Roms/PlayStation/PS1 Hacks/FF7 Hack/FF7 Hack.m3u", "FF7 Hack (Disc 1).chd");
	put("Roms/PlayStation/PS1 Hacks/FF7 Hack/FF7 Hack (Disc 1).chd", "chd");
	put("Roms/PlayStation/.media/FF7 Hack.png", "png");
	CHECK(rename_game(&PS1, "PS1 Hacks/Spyro Hack.cue", "Spyro Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "PS1 Hacks/Spyro Remix.cue"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Remix.cue") && there("Roms/PlayStation/PS1 Hacks/Spyro Remix.sbi"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Hack.bin"));             /* named in the sheet */
	CHECK(there("Roms/PlayStation/Spyro Hack.sbi") && !there("Roms/PlayStation/Spyro Remix.sbi"));
	CHECK(rename_game(&PS1, "PS1 Hacks/FF7 Hack/FF7 Hack.m3u", "FF7 Remix", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "PS1 Hacks/FF7 Remix/FF7 Hack.m3u"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/FF7 Remix/FF7 Hack (Disc 1).chd") &&
	      !there("Roms/PlayStation/PS1 Hacks/FF7 Hack"));
	CHECK(there("Roms/PlayStation/PS1 Hacks/Spyro Remix.cue") && there("Roms/PlayStation/PS1 Hacks/Crash Hack.chd") &&
	      !there("Roms/PlayStation/FF7 Remix"));
	CHECK(there("Roms/PlayStation/.media/FF7 Remix.png"));

	printf("a PSP game's EBOOT.PBP:\n");
	put("Roms/PSP/Tekken 6/EBOOT.PBP", "pbp");
	put("shared/.zyperos/PSP/Tekken 6.auto.state", "st");
	CHECK(rename_game(&PSP, "Tekken 6/EBOOT.PBP", "Tekken Six", &why, &done) && !done.failed);
	CHECK(!strcmp(P.new_file, "Tekken Six/EBOOT.PBP") && there("Roms/PSP/Tekken Six/EBOOT.PBP"));
	CHECK(there("shared/.zyperos/PSP/Tekken Six.auto.state") && !there("shared/.zyperos/PSP/Tekken 6.auto.state"));

	printf("EmulationStation's:\n");
	put("Roms/nds/Mario Kart DS (USA).nds", "rom");
	put("Roms/nds/images/Mario Kart DS (USA)-image.png", "png");
	put("Roms/nds/videos/Mario Kart DS (USA)-video.mp4", "mp4");
	put("Roms/nds/gamelist.xml",
	    "<gameList>\n<game>\n<path>./Mario Kart DS (USA).nds</path>\n<name>Mario Kart DS</name>\n"
	    "<image>./images/Mario Kart DS (USA)-image.png</image>\n</game>\n</gameList>\n");
	CHECK(rename_game(&NDS, "Mario Kart DS (USA).nds", "MKDS", &why, &done) && !done.failed && done.es_list);
	CHECK(there("Roms/nds/MKDS.nds") && there("Roms/nds/images/MKDS-image.png") &&
	      there("Roms/nds/videos/MKDS-video.mp4") && !there("Roms/nds/images/Mario Kart DS (USA)-image.png"));
	{
		char p[1200], buf[400] = "";
		FILE *f;

		snprintf(p, sizeof p, "%s/nds/gamelist.xml", roms);
		if ((f = fopen(p, "r"))) { size_t r = fread(buf, 1, sizeof buf - 1, f); buf[r] = '\0'; fclose(f); }
		CHECK(strstr(buf, "<path>./MKDS.nds</path>") && strstr(buf, "<image>./images/MKDS-image.png</image>"));
	}
	/* Its entry for a game in a folder of games: "./Hacks/..." */
	put("Roms/nds/Hacks/Mario Kart Plus.nds", "rom");
	put("Roms/nds/images/Mario Kart Plus-image.png", "png");
	put("Roms/nds/gamelist.xml",
	    "<gameList>\n<game>\n<path>./MKDS.nds</path>\n<name>Mario Kart DS</name>\n"
	    "<image>./images/MKDS-image.png</image>\n</game>\n"
	    "<game>\n<path>./Hacks/Mario Kart Plus.nds</path>\n<name>Mario Kart Plus</name>\n"
	    "<image>./images/Mario Kart Plus-image.png</image>\n</game>\n</gameList>\n");
	es_forget();
	CHECK(rename_game(&NDS, "Hacks/Mario Kart Plus.nds", "MK Plus", &why, &done) && !done.failed && done.es_list);
	CHECK(!strcmp(P.new_file, "Hacks/MK Plus.nds") && there("Roms/nds/Hacks/MK Plus.nds") &&
	      there("Roms/nds/images/MK Plus-image.png") && !there("Roms/nds/images/Mario Kart Plus-image.png"));
	{
		char p[1200], buf[1200] = "";
		FILE *f;

		snprintf(p, sizeof p, "%s/nds/gamelist.xml", roms);
		if ((f = fopen(p, "r"))) { size_t r = fread(buf, 1, sizeof buf - 1, f); buf[r] = '\0'; fclose(f); }
		CHECK(strstr(buf, "<path>./Hacks/MK Plus.nds</path>") &&
		      strstr(buf, "<image>./images/MK Plus-image.png</image>") &&
		      strstr(buf, "<path>./MKDS.nds</path>"));
	}

	with_sync_on();
	printf("on a second card, files kept beside a save:\n");
	{
		char mount[300];

		snprintf(mount, sizeof mount, "%s/card2", root);
		snprintf(roms, sizeof roms, "%s/Roms", mount);
		snprintf(saves, sizeof saves, "%s/Saves", mount);
		snprintf(states, sizeof states, "%s/shared/.zyperos", mount);
		snprintf(cheats, sizeof cheats, "%s/Cheats", mount);
		put("card2/Roms/Game Boy/Wario (USA).gb", "rom");
		put("card2/Saves/.Wario (USA).srm.zyperos-kept", "an older and longer save");
		/* Two the rename of the save takes along by itself (src/card2io.h):
		 * a kept one and the .tmp on the save's own data */
		twin("card2/Saves/Wario (USA).srm", "card2/Saves/.Wario (USA).srm.zyperos-kept2", "card");
		twin("card2/Saves/Wario (USA).srm", "card2/Saves/Wario (USA).srm.tmp", "card");
		card2io_mount(mount);
		char list[300];

		snprintf(list, sizeof list, "%s/list", root);
		card2io_recase_list(list);
		CHECK(rename_game(&GB, "Wario (USA).gb", "Wario", &why, &done) && !done.failed);
		/* and no line of the list is left behind */
		CHECK(!there("list"));
		card2io_recase_list(NULL);
		CHECK(reads("card2/Saves/Wario.srm", "card"));
		CHECK(!there("card2/Saves/.Wario (USA).srm.zyperos-kept") && !there("card2/Saves/.Wario (USA).srm.zyperos-kept2") &&
		      !there("card2/Saves/Wario (USA).srm.tmp"));
		CHECK(there("card2/Saves/.Wario.srm.zyperos-kept") && there("card2/Saves/.Wario.srm.zyperos-kept2") &&
		      there("card2/Saves/.Wario.srm.zyperos-kept3"));

		/* A file that is under neither name is still said, also where another
		 * of its size sits under the new one */
		put("card2/Roms/Game Boy/Yoshi (USA).gb", "rom");
		put("card2/Saves/Yoshi (USA).srm", "card");
		put("card2/Saves/.Yoshi (USA).srm.zyperos-kept", "half");
		put("card2/Saves/.Yoshi.srm.zyperos-kept", "more");
		g_lose = "card2/Saves/.Yoshi (USA).srm.zyperos-kept";
		CHECK(rename_game(&GB, "Yoshi (USA).gb", "Yoshi", &why, &done) && done.failed == 1);
		put("card2/Roms/Game Boy/Toad (USA).gb", "rom");
		put("card2/Saves/Toad (USA).srm", "card");
		put("card2/Saves/Toad (USA).srm.tmp", "no name yet");
		g_lose = "card2/Saves/Toad (USA).srm.tmp";
		CHECK(rename_game(&GB, "Toad (USA).gb", "Toad", &why, &done) && done.failed == 1);
		g_lose = NULL;

		/* A full system card: refused and told why, the files as they were.
		 * Delete works, and then the rename does */
		put("card2/Roms/Game Boy/Daisy (USA).gb", "rom");
		put("card2/Saves/Daisy (USA).srm", "card");
		put("card2/Saves/goes", "goes");
		card2io_recase_list(list);
		g_full = list;
		CHECK(!rename_game(&GB, "Daisy (USA).gb", "Daisy", &why, &done) && why == GR_OK && done.full &&
		      !done.game_moved);
		CHECK(there("card2/Roms/Game Boy/Daisy (USA).gb") && reads("card2/Saves/Daisy (USA).srm", "card") &&
		      !there("card2/Roms/Game Boy/Daisy.gb"));
		{
			char goes[400];

			snprintf(goes, sizeof goes, "%s/card2/Saves/goes", root);
			CHECK(!card2io_unlink(goes) && !there("card2/Saves/goes"));
		}
		g_full = NULL;
		CHECK(rename_game(&GB, "Daisy (USA).gb", "Daisy", &why, &done) && done.game_moved && !done.full &&
		      reads("card2/Saves/Daisy.srm", "card"));

		/* With Sync on, the save Sync shares, in the console's folder: the new
		 * name gets its copy, the old one stays */
		put("card2/Roms/Game Boy/Peach (USA).gb", "rom");
		put("card2/Saves/Game Boy/Peach (USA).srm", "card");
		g_sync = GD_SYNC_SAVES | GD_SYNC_STATES | GD_SYNC_CHEATS;
		CHECK(rename_game(&GB, "Peach (USA).gb", "Peach", &why, &done) && !done.failed);
		g_sync = 0;
		CHECK(reads("card2/Saves/Game Boy/Peach.srm", "card") && reads("card2/Saves/Game Boy/Peach (USA).srm", "card"));
		CHECK(done.copied == 1);
		CHECK(there("card2/Roms/Game Boy/Peach.gb") && !there("card2/Roms/Game Boy/Peach (USA).gb"));
		CHECK(!there("list"));
		card2io_recase_list(NULL);
		card2io_mount(NULL);
	}

	{
		char cmd[400];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("gamern: %d FAILED\n", failures); return 1; }
	printf("gamern: ok\n");
	return 0;
}
