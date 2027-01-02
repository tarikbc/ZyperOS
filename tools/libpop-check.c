/* The toast while a start reads the card again (src/libpop.h, DESIGN.md
 * 11.79), held on a build machine: its life on the design's clocks (nothing
 * for a start's read, whatever its length; in over **quick**, the end's words in place, held
 * **hold-short**, out over **fade-out**), what a read that is over sooner
 * says, its words in English; and the count it says, lib_scan_listing_seen
 * (src/library.h): a folder's games said one by one while its directory is
 * read, before the walk has listed any, then the games in its folders, and
 * the listing the same as lib_scan_listing's.
 *
 * Links src/libpop.c, src/library.c and the string tables, NOT SDL.
 * Run from the repository's root.
 */
#include "../src/design.h"
#include "../src/i18n.h"
#include "../src/libpop.h"
#include "../src/library.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

static void says(const libpop *p, libpop_show what, const char *head, const char *body, const char *why)
{
	char h[160], b[160];

	libpop_words(p, what, h, sizeof h, b, sizeof b);
	ck(!strcmp(h, head) && !strcmp(b, body), why);
	if (strcmp(h, head) || strcmp(b, body)) printf("      got \"%s\" / \"%s\"\n", h, b);
}

/* A pop-up with nothing before it, and a read begun */
static void fresh(libpop *p, unsigned now, bool asked)
{
	memset(p, 0, sizeof *p);
	libpop_begin(p, now, asked);
}

static int near(float a, float b)
{
	return a > b - 0.02f && a < b + 0.02f;
}

/* A start's read that goes on and on, then says what changed: nothing while
 * it reads, at whatever length */
static void long_read(void)
{
	const unsigned T = 10000, E = T + 20000;
	libpop p;
	float a = -1, r = -1;
	unsigned s;

	printf("a start's read that goes on:\n");
	fresh(&p, T, false);
	ck(libpop_at(&p, T, &a, &r) == LIBPOP_NONE, "nothing as it begins");
	ck(libpop_due(&p) == UINT_MAX, "no frame due for it");
	ck(libpop_at(&p, T + DS_MS_HOLD_SCAN + 1, &a, &r) == LIBPOP_NONE, "nothing past hold-scan either");
	libpop_found(&p, 120);
	ck(libpop_at(&p, T + 10000, &a, &r) == LIBPOP_NONE && !p.seen, "nor with games found: nothing while it reads");
	ck(libpop_due(&p) == UINT_MAX, "still no frame due");
	s = p.serial;
	libpop_found(&p, 4454);
	libpop_end(&p, true, 4307, 0, 4, E);
	ck(libpop_at(&p, E, &a, &r) == LIBPOP_RESULT && a == 0.0f && r == LIBPOP_RISE,
	   "its end, games came: comes in from nothing, above its place");
	ck(p.serial != s, "...a new serial: Zyper hops as it comes");
	ck(libpop_at(&p, E + DS_MS_QUICK / 2, &a, &r) == LIBPOP_RESULT && a > 0.5f && r < LIBPOP_RISE / 2.0f,
	   "on the out curve");
	ck(libpop_at(&p, E + DS_MS_QUICK, &a, &r) == LIBPOP_RESULT && a == 1.0f && r == 0.0f,
	   "and in, in quick");
	says(&p, LIBPOP_RESULT, "4 new systems", "4307 new games", "the new games under the systems that came");
	ck(libpop_at(&p, E + DS_MS_HOLD_SHORT, &a, &r) == LIBPOP_RESULT && a == 1.0f, "held hold-short");
	ck(libpop_at(&p, E + DS_MS_HOLD_SHORT + DS_MS_FADE_OUT / 2, &a, &r) == LIBPOP_RESULT && near(a, 0.5f),
	   "fading out, linearly");
	ck(libpop_at(&p, E + DS_MS_HOLD_SHORT + DS_MS_FADE_OUT, &a, &r) == LIBPOP_NONE && !p.on,
	   "gone after its hold and fade-out");
	libpop_found(&p, 9999);
	ck(p.found == 4454, "no count after its end");
	fresh(&p, T, false);
	libpop_found(&p, 5000);
	libpop_end(&p, true, 0, 0, 0, E);
	ck(libpop_at(&p, E, &a, &r) == LIBPOP_NONE && !p.on,
	   "a long read, nothing changed: nothing at all, never \"No new games\"");
	fresh(&p, T, false);
	libpop_end(&p, true, 0, 12, 0, E);
	ck(libpop_at(&p, E, &a, &r) == LIBPOP_RESULT, "a long read, games gone: said");
	says(&p, LIBPOP_RESULT, "Your shelves are up to date.", "12 games gone", "games gone alone");
}

/* Reads that end before the hold */
static void short_reads(void)
{
	const unsigned T = 20000;
	libpop p;
	float a, r;

	printf("a read over sooner:\n");
	fresh(&p, T, false);
	libpop_end(&p, true, 0, 0, 0, T + 700);
	ck(!p.on && libpop_at(&p, T + 700, &a, &r) == LIBPOP_NONE &&
	   libpop_at(&p, T + DS_MS_HOLD_SCAN + 10, &a, &r) == LIBPOP_NONE,
	   "nothing changed: says nothing, then or after");
	ck(libpop_due(&p) == UINT_MAX, "and asks for no frame");
	fresh(&p, T, false);
	libpop_end(&p, true, 3, 0, 0, T + 700);
	ck(libpop_at(&p, T + 700, &a, &r) == LIBPOP_RESULT && a == 0.0f && r == LIBPOP_RISE,
	   "games came: what changed comes in, from nothing");
	says(&p, LIBPOP_RESULT, "Your shelves are up to date.", "3 new games", "the new games, on the shelves");
	fresh(&p, T, false);
	libpop_end(&p, false, 3, 0, 0, T + 700);
	ck(!p.on, "a read whose answer is nobody's: nothing");
}

/* The ends of a read the player asked for, which was up */
static void ends(void)
{
	const unsigned T = 30000, UP = T + 10, E = UP + 400;
	libpop p;
	float a, r;

	printf("what its end says:\n");
	fresh(&p, T, true);
	libpop_at(&p, UP, &a, &r);
	libpop_end(&p, true, 0, 0, 0, E);
	ck(libpop_at(&p, E, &a, &r) == LIBPOP_RESULT, "up, nothing changed: it says so");
	says(&p, LIBPOP_RESULT, "Your shelves are up to date.", "No new games", "...in these words");
	fresh(&p, T, true);
	libpop_at(&p, UP, &a, &r);
	libpop_end(&p, false, 9, 0, 0, E);
	ck(libpop_at(&p, E, &a, &r) == LIBPOP_READING && a == 1.0f, "up, its answer nobody's: its words stay...");
	ck(libpop_at(&p, E + DS_MS_FADE_OUT / 2, &a, &r) == LIBPOP_READING && near(a, 0.5f), "...fading out");
	ck(libpop_at(&p, E + DS_MS_FADE_OUT, &a, &r) == LIBPOP_NONE && !p.on, "...gone after fade-out");
	fresh(&p, T, true);
	libpop_at(&p, UP, &a, &r);
	libpop_end(&p, true, 0, 12, 0, E);
	says(&p, LIBPOP_RESULT, "Your shelves are up to date.", "12 games gone", "games gone alone");
	fresh(&p, T, true);
	libpop_at(&p, UP, &a, &r);
	libpop_end(&p, true, 5, 2, 0, E);
	says(&p, LIBPOP_RESULT, "2 games gone", "5 new games", "games gone beside new ones");
	fresh(&p, T, true);
	libpop_at(&p, UP, &a, &r);
	libpop_end(&p, true, 1, 2, 1, E);
	says(&p, LIBPOP_RESULT, "1 new system", "1 new game", "one of each: the singular forms");
	fresh(&p, T, true);
	libpop_found(&p, 1);
	says(&p, LIBPOP_READING, "1 game found", "Updating the library", "one found");
}

/* A read the player asked for (Rescan Folder, closing File Transfer), and
 * one begun while the last one's words are up */
static void asked(void)
{
	const unsigned T = 50000, UP = T + 10, E = UP + 400;
	unsigned B;
	libpop p;
	float a, r;

	printf("a read asked for:\n");
	fresh(&p, T, true);
	ck(libpop_due(&p) == T, "due at once, for the redraw clock");
	ck(libpop_at(&p, T, &a, &r) == LIBPOP_READING && a == 0.0f && r == LIBPOP_RISE,
	   "comes in at once, no hold-scan");
	libpop_end(&p, true, 0, 0, 0, T + 300);
	ck(libpop_at(&p, T + 300, &a, &r) == LIBPOP_RESULT, "its end said, nothing changed or not");
	says(&p, LIBPOP_RESULT, "Your shelves are up to date.", "No new games", "...in these words");
	fresh(&p, T, true);
	libpop_end(&p, true, 0, 0, 0, T + 50);
	ck(libpop_at(&p, T + 50, &a, &r) == LIBPOP_RESULT && a == 0.0f,
	   "over before a frame drew it: its end still comes in");
	fresh(&p, T, true);
	libpop_found(&p, 2500);
	libpop_at(&p, T, &a, &r);
	ck(libpop_at(&p, T + 10000, &a, &r) == LIBPOP_READING && a == 1.0f, "up for as long as the read goes");
	says(&p, LIBPOP_READING, "2500 games found", "Updating the library", "the games found so far");
	libpop_end(&p, true, 0, 0, 0, T + 10020);
	ck(libpop_at(&p, T + 10020, &a, &r) == LIBPOP_RESULT, "...its end said in place, \"No new games\" too");
	fresh(&p, T, false);
	libpop_ask(&p);
	ck(libpop_at(&p, T + 10, &a, &r) == LIBPOP_READING, "a start's read asked for too: up at once");
	libpop_end(&p, true, 0, 0, 0, T + 20);
	ck(libpop_at(&p, T + 20, &a, &r) == LIBPOP_RESULT, "...and its end said");
	fresh(&p, T, false);
	libpop_end(&p, true, 3, 0, 0, E);
	libpop_at(&p, E, &a, &r);
	B = E + DS_MS_QUICK + 100;
	libpop_begin(&p, B, false);
	ck(libpop_at(&p, B, &a, &r) == LIBPOP_READING && a == 1.0f && r == 0.0f,
	   "a read begun while the last one's words are up takes the slab where it is");
	says(&p, LIBPOP_READING, "0 games found", "Updating the library", "...counting again");
	libpop_end(&p, true, 0, 0, 0, B + 300);
	ck(libpop_at(&p, B + 300, &a, &r) == LIBPOP_READING && a == 1.0f,
	   "...nothing changed, nobody asked: no \"No new games\"...");
	ck(libpop_at(&p, B + 300 + DS_MS_FADE_OUT, &a, &r) == LIBPOP_NONE && !p.on, "...it fades out");
}

/* Back after being away: in again */
static void again(void)
{
	const unsigned T = 40000, UP = T + 10;
	libpop p;
	float a, r;

	printf("away and back:\n");
	fresh(&p, T, true);
	libpop_again(&p, T + 500);
	ck(libpop_at(&p, UP, &a, &r) == LIBPOP_READING && a == 0.0f, "nothing to come in again before it was up");
	libpop_again(&p, UP + 2000);
	ck(libpop_at(&p, UP + 2000, &a, &r) == LIBPOP_READING && a == 0.0f && r == LIBPOP_RISE,
	   "comes in again from where it was put");
	ck(libpop_at(&p, UP + 2000 + DS_MS_QUICK, &a, &r) == LIBPOP_READING && a == 1.0f, "in quick");
}

/* ---- the count a read says ------------------------------------------- */

typedef struct {
	int n, said[8192], listed[8192];
	const game_list *l;
} heard;

static void hear(int games, void *ctx)
{
	heard *h = ctx;

	if (h->n < 8192) {
		h->said[h->n] = games;
		h->listed[h->n] = h->l->count;
	}
	h->n++;
}

static void touch(const char *path)
{
	FILE *f = fopen(path, "w");

	if (f) fclose(f);
}

static void counting(void)
{
	char root[] = "/tmp/libpop-check-XXXXXX", p[512];
	game_list l = { 0 }, plain = { 0 };
	heard h = { 0 };
	int top = 1500, inside = 7, up = 1, before = 1, i;

	printf("the count a read says:\n");
	if (!mkdtemp(root)) { ck(0, "a scratch folder"); return; }
	snprintf(p, sizeof p, "%s/NES", root);
	mkdir(p, 0755);
	for (i = 0; i < top; i++) {
		snprintf(p, sizeof p, "%s/NES/Game %04d.nes", root, i);
		touch(p);
	}
	snprintf(p, sizeof p, "%s/NES/notes.txt", root);
	touch(p);
	snprintf(p, sizeof p, "%s/NES/Hacks", root);
	mkdir(p, 0755);
	for (i = 0; i < inside; i++) {
		snprintf(p, sizeof p, "%s/NES/Hacks/Hack %d.nes", root, i);
		touch(p);
	}
	h.l = &l;
	ck(lib_scan_listing_seen(root, "NES", "nes", &l, hear, &h), "a folder with games");
	ck(l.count == top + inside, "the listing has them all");
	for (i = 1; i < h.n && i < 8192; i++) up &= h.said[i] == h.said[i - 1] + 1;
	ck(h.n == top + inside && h.said[0] == 1 && up, "each game said, one more each time, never back");
	ck(h.n > 0 && h.said[h.n - 1] == l.count, "the last said is the listing's count");
	for (i = 0; i < top && i < h.n; i++) before &= h.listed[i] == 0;
	ck(before, "the top's games said while its directory is read, before any is listed");
	ck(h.n > top && h.listed[top] > 0, "the folder's in it said as they are listed");
	ck(lib_scan_listing(root, "NES", "nes", &plain) && lib_listing_digest(&plain) == lib_listing_digest(&l),
	   "the same listing as lib_scan_listing's");
	lib_free(&l);
	lib_free(&plain);
	snprintf(p, sizeof p, "rm -rf '%s'", root);
	if (system(p) != 0) printf("  (could not remove %s)\n", root);
}

int main(void)
{
	i18n_set(LANG_EN);
	long_read();
	short_reads();
	ends();
	asked();
	again();
	counting();
	if (fails) {
		printf("%d FAILED\n", fails);
		return 1;
	}
	printf("ok: the library's pop-up lives on the design's clocks and says what the read found\n");
	return 0;
}
