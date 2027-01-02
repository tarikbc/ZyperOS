/* A clip's controls with VHS Effect off (src/clipfoot.h), put together from
 * the launcher's parts.
 *
 *   clipfoot-test                      a file of plain parts: what is handed
 *       to the port and when, and a file cut short or spoilt, which is
 *       refused (built with the address sanitizer)
 *   clipfoot-test --sample FILE W H    writes that file, for test/clips.py;
 *       --sample-key the one of a game, which has a rewind's key alone
 *   clipfoot-test --film FILE SHOT.png STATE WHERE RRGGBB MOST
 *       the launcher's file beside its own picture of a film's controls in
 *       the same state, the film black on a page of that color: no dot is
 *       further off than MOST, which the blend alone can do
 *       (diatom/test/clipblend.c), or the two programs draw them otherwise
 *       (tools/clipcontrols-check.py)
 *   clipfoot-test --fit FILE           no word past its place, with the effect
 *       off and with it on
 *   clipfoot-test --key FILE CLIP      a game's file beside a clip's of the same
 *       screen: its rewind's X is where the clip's is */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "clipfoot.h"
#include "diatom_port.h"
#include "tapelook.h"

static int g_fail, g_pass;
static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

/* The port: what it was handed last, which it goes on reading */
static const uint8_t *g_up;
static uint8_t *g_copy;
static size_t   g_n;
static int      g_calls, g_offs, g_torn;
static bool still_so(void) { return !g_up || !memcmp(g_up, g_copy, g_n); }
void diatom_port_controls(const uint8_t *bgra, int x, int y, int w, int h)
{
	/* Written over while it was up: a picture half of one moment */
	if (!still_so()) g_torn++;
	g_up = bgra;
	if (!bgra) { g_offs++; return; }
	g_calls++;
	ck(x == 0 && y == 0, "it is the whole panel's");
	g_n = (size_t)w * (size_t)h * 4;
	g_copy = realloc(g_copy, g_n);
	memcpy(g_copy, bgra, g_n);
}

/* ---- a file of plain parts ---- */

static void sample(const char *path, int w, int h, bool key)
{
	foot_head f = { .size = sizeof f, .w = w, .h = h, .bar_h = 8, .gap = 16,
	                .ground = { 20, 10, 10, 234 }, .track = { 80, 80, 80, 255 }, .fill = { 0, 200, 120, 255 }, .stands = { 0, 200, 120, 114 }, .en = 1 };
	FILE *o = fopen(path, "wb");
	int i, n;

	if (!o) exit(2);
	memcpy(f.magic, FOOT_MAGIC, 4);
	for (i = FOOT_PLAYS; i <= FOOT_SET_END && !key; i++) {
		f.band[i] = (foot_rect){ 0, h - 136 - i * 4, w, 136 + i * 4 };
		f.row[i] = (foot_rect){ 64, h - 112 - i * 4, w - 128, 32 };
		f.part[i] = (foot_rect){ 64, h - 52, w - 128 - i * 8, 32 };
	}
	if (key) {
		f.band[FOOT_KEEP] = (foot_rect){ 0, h - 88, w, 88 };
		f.row[FOOT_KEEP] = (foot_rect){ 64, h - 64, w - 128, 0 };
		f.part[FOOT_KEEP] = (foot_rect){ w - 264, h - 52, 200, 32 };
	} else {
		f.part[FOOT_TOP] = (foot_rect){ 0, 0, w, 96 };
		f.part[FOOT_DISC] = (foot_rect){ (w - 120) / 2, (h - 120) / 2, 120, 120 };
		f.part[FOOT_REW] = f.part[FOOT_FF] = (foot_rect){ w - 180, 112, 148, 48 };
	}
	for (i = 0; i < FOOT_GLYPHS && !key; i++) {
		f.part[FOOT_DIGIT + i] = (foot_rect){ 2, h - 106, 12, 20 };
		f.advance[i] = 16;
	}
	for (i = 0; i < FOOT_WORDS; i++) snprintf(f.word[i].s, sizeof f.word[i].s, "Word %d", i);
	fwrite(&f, sizeof f, 1, o);
	for (i = 0; i < FOOT_PARTS; i++)
		for (n = f.part[i].w * f.part[i].h; n > 0; n--) fwrite(&(uint32_t){ 0xff000000u | (uint32_t)(i + 1) * 0x0a0b0cu }, 4, 1, o);
	fclose(o);
}

static uint32_t dot(const uint8_t *p, int w, int x, int y) { return ((const uint32_t *)(const void *)p)[(size_t)y * (size_t)w + (size_t)x]; }

static int plain(const char *at)
{
	static const int size[][4] = { { 1024, 768, 640, 480 }, { 1024, 768, 1024, 768 }, { 1624, 912, 1280, 720 }, { 1024, 768, 480, 360 } };
	unsigned i, k;
	uint64_t now = 1000;
	char path[1024];
	uint8_t *all;
	long n;
	FILE *f;

	snprintf(path, sizeof path, "%s.dtcf", at);
	ck(!clipfoot_open("/nonexistent", 640, 480) && !clipfoot_open("", 640, 480) && !clipfoot_open(NULL, 640, 480), "no file, no controls");
	for (i = 0; i < sizeof size / sizeof size[0]; i++) {
		const int w = size[i][2], h = size[i][3];
		clipfoot_look l = { .keys = FOOT_PLAYS, .plays = true, .at = 1, .len = 30, .rate = 1, .ctl = 1 };
		double ctl = 1;
		int was;

		sample(path, size[i][0], size[i][1], false);
		ck(clipfoot_open(path, w, h), "the file opens");
		g_calls = g_offs = g_torn = 0;
		clipfoot_show(&l, now);
		ck(g_calls == 1, "they come up");
		ck(dot(g_copy, w, w / 2, 2) >> 24 == 255 && dot(g_copy, w, 2, h - 2) >> 24 == 234 && dot(g_copy, w, 2, h / 2) == 0, "the line, the band, and nothing between");
		clipfoot_show(&l, now += 100);
		ck(g_calls == 1, "the same one is not drawn again");
		for (k = 0, was = g_calls; k < 120; k++) {
			l.at += 1 / 60.0;
			clipfoot_show(&l, now += 16);
		}
		ck(g_calls - was > 5 && g_calls - was <= 62, "as it plays they move, at most 30 times a second");
		l.plays = false;
		l.disc = true;
		l.keys = FOOT_STANDS;
		clipfoot_show(&l, now += 16);
		ck(dot(g_copy, w, w / 2, h / 2) >> 24 == 255, "a disc on one that stands");
		for (was = g_calls; ctl > 0;) {
			l.ctl = ctl = deck_ctl(ctl, false, 16);
			clipfoot_show(&l, now += 16);
		}
		ck(g_calls - was >= DECK_OUT_MS / 16 && dot(g_copy, w, 2, h - 2) == 0 && dot(g_copy, w, w / 2, 2) == 0 && g_up, "they go, and the disc stays");
		l.disc = false;
		clipfoot_show(&l, now += 16);
		clipfoot_show(&l, now += 16);
		ck(g_offs == 1 && !g_up, "nothing of them, taken off once");
		l.ctl = 1;
		l.winds = -1;
		clipfoot_show(&l, now += 16);
		ck(dot(g_copy, w, (size[i][0] - 100) * w / size[i][0], 136 * h / size[i][1]) >> 24 == 255, "how fast it winds");
		/* A notice has their place, and they are back after it */
		clipfoot_covered(now + 500);
		g_up = NULL;
		clipfoot_show(&l, now += 400);
		ck(!g_up, "under a notice they wait");
		clipfoot_show(&l, now += 100);
		ck(g_up != NULL, "and are back after it");
		clipfoot_show(NULL, now);
		ck(!g_up && !g_torn, "never written over while they are up");
		/* A game's file: a rewind's key alone, the same for as long as it is
		 * held. A notice that is up as the file is opened keeps its place */
		sample(path, size[i][0], size[i][1], true);
		clipfoot_covered(now + 500);
		ck(clipfoot_open(path, w, h), "a game's file opens, under a notice");
		l = (clipfoot_look){ .keys = FOOT_KEEP, .ctl = 1 };
		clipfoot_show(&l, now += 400);
		ck(!g_up, "the key waits for it");
		clipfoot_show(&l, now += 100);
		ck(g_up != NULL, "and comes after it");
		ck(dot(g_copy, w, w - 100 * w / size[i][0], h - 36 * h / size[i][1]) == (0xff000000u | (FOOT_KEEP + 1) * 0x0a0b0cu), "a rewind's key is at the foot");
		ck(dot(g_copy, w, 2, h - 2) >> 24 == 234 && dot(g_copy, w, 2, h - 96 * h / size[i][1]) == 0, "on a band no taller than it needs");
		ck(dot(g_copy, w, w / 2, 2) == 0 && dot(g_copy, w, w / 2, h / 2) == 0 && dot(g_copy, w, w / 2, h - 36 * h / size[i][1]) >> 24 == 234, "with no line, no disc, no time and no bar");
		for (k = 0, was = g_calls; k < 60; k++) clipfoot_show(&l, now += 16);
		ck(g_calls == was, "and is drawn once");
		clipfoot_close();
		ck(!g_up, "closed, nothing of it is up");
	}

	sample(path, 1024, 768, false);
	f = fopen(path, "rb");
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	all = malloc((size_t)n);
	ck(fread(all, 1, (size_t)n, f) == (size_t)n, "the file, read");
	fclose(f);
	for (i = 0, k = 0; i < 400; i++) {
		const size_t cut = i < 40 ? i * 16 : i < 80 ? sizeof(foot_head) - 20 + i : (size_t)rand() % (size_t)n;

		f = fopen(path, "wb");
		fwrite(all, 1, cut, f);
		fclose(f);
		k += clipfoot_open(path, 640, 480);
	}
	ck(k == 0, "cut short, it is refused");
	for (i = 0; i < 2000; i++) {
		const size_t to = (size_t)rand() % sizeof(foot_head);
		const uint8_t was = all[to];
		clipfoot_look l = { .keys = FOOT_STANDS, .at = 12, .len = 30, .rate = .5, .ctl = .5, .disc = true, .winds = 1 };

		all[to] ^= (uint8_t)(1 + rand() % 255);
		f = fopen(path, "wb");
		fwrite(all, 1, (size_t)n, f);
		fclose(f);
		if (clipfoot_open(path, 64, 48)) clipfoot_show(&l, 1000);
		clipfoot_close();
		all[to] = was;
	}
	ck(true, "spoilt, it reads and writes nothing past its own");
	free(all);
	free(g_copy);
	g_copy = NULL;
	remove(path);
	return g_fail;
}

/* ---- beside a film's ---- */

typedef struct { int w, h, step; uint8_t *px; } pic;

static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* A PNG as the launcher writes its shots: eight bits, RGB or RGBA */
static bool png_read(const char *path, pic *b)
{
	static const uint8_t SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	FILE *f = fopen(path, "rb");
	uint8_t *all, *idat, *raw, *o;
	size_t n, at, in = 0;
	uLongf len;
	int x, y, k;

	if (!f) return false;
	fseek(f, 0, SEEK_END);
	n = (size_t)ftell(f);
	rewind(f);
	all = malloc(n);
	idat = malloc(n);
	if (fread(all, 1, n, f) != n || n < 33 || memcmp(all, SIG, 8)) return false;
	fclose(f);
	b->w = (int)be(all + 16);
	b->h = (int)be(all + 20);
	b->step = all[25] == 6 ? 4 : 3;
	if (all[24] != 8 || (all[25] != 2 && all[25] != 6) || all[28]) return false;
	for (at = 8; at + 12 <= n && at + 12 + be(all + at) <= n; at += 12 + be(all + at))
		if (!memcmp(all + at + 4, "IDAT", 4)) {
			memcpy(idat + in, all + at + 8, be(all + at));
			in += be(all + at);
		}
	k = b->step;
	len = (uLongf)(b->w * k + 1) * (uLongf)b->h;
	raw = malloc(len);
	if (uncompress(raw, &len, idat, (uLong)in) != Z_OK) return false;
	o = b->px = malloc((size_t)b->w * (size_t)b->h * (size_t)k);
	for (y = 0; y < b->h; y++) {
		const int row = b->w * k;
		const uint8_t *s = raw + (size_t)y * (size_t)(row + 1);

		for (x = 0; x < row; x++) {
			const int l = x < k ? 0 : o[x - k], u = y ? o[x - row] : 0, ul = y && x >= k ? o[x - row - k] : 0;
			const int p = l + u - ul, pl = abs(p - l), pu = abs(p - u), pc = abs(p - ul);

			o[x] = (uint8_t)(s[x + 1] + (*s == 1 ? l : *s == 2 ? u : *s == 3 ? (l + u) / 2 : *s == 4 ? pl <= pu && pl <= pc ? l : pu <= pc ? u : ul : 0));
		}
		o += row;
	}
	free(all);
	free(idat);
	free(raw);
	return true;
}
/* Red, green or blue (2, 1, 0: as the parts have them) of a dot */
static int of(const pic *b, int x, int y, int c) { return b->px[((size_t)y * (size_t)b->w + (size_t)x) * (size_t)b->step + (size_t)(2 - c)]; }

/* How many dots of `r` are off the film's by more than `most`, over black,
 * which the film's picture is here, or over the page beside it; and the one
 * that is off by the most */
static int beside(const pic *b, const uint32_t *px, const foot_rect *r, unsigned page, int most, int *worst, int at[2])
{
	int x, y, c, g, off = 0;

	*worst = 0;
	for (y = r->y; y < r->y + r->h; y++)
		for (x = r->x; x < r->x + r->w; x++) {
			const uint32_t s = px[(size_t)y * (size_t)b->w + (size_t)x];
			int least = 255;

			for (g = 0; g < 2; g++) {
				int here = 0;

				for (c = 0; c < 3; c++) {
					const int e = abs((int)(s >> c * 8 & 255) + ((g ? (int)(page >> c * 8 & 255) : 0) * (255 - (int)(s >> 24)) + 127) / 255 - of(b, x, y, c));

					if (e > here) here = e;
				}
				if (here < least) least = here;
			}
			off += least > most;
			if (least > *worst) { *worst = least; at[0] = x; at[1] = y; }
		}
	return off;
}

static int film(const char *file, const char *shot, const char *state, const char *where, unsigned page, int most)
{
	static const char *const KEYS[] = { "plays", "stands", "plays-slow", "stands-slow", "start", "end" };
	clipfoot_look l = { .ctl = 1 };
	char keys[32];
	int w, h, i, worst, disc, off, at[2] = { 0, 0 };
	const uint32_t *px;
	foot_rect r;
	foot_head f;
	FILE *o = fopen(file, "rb");
	pic b;

	if (!o || fread(&f, sizeof f, 1, o) != 1 || !clipfoot_open(file, 640, 480)) { printf("  FAIL %s is none\n", file); return 1; }
	fclose(o);
	if (sscanf(state, "%31s %d %d %lf %lf %lf", keys, &disc, &l.winds, &l.at, &l.len, &l.rate) != 6) return 2;
	l.disc = disc;
	l.plays = !strncmp(keys, "plays", 5);
	for (i = 0; i < 6; i++) if (!strcmp(KEYS[i], keys)) l.keys = (foot_part)i;
	px = clipfoot_canvas(&l, &w, &h);
	if (!png_read(shot, &b) || b.w != w || b.h != h) { printf("  FAIL %s is %dx%d, and the controls are %dx%d\n", shot, b.w, b.h, w, h); return 1; }
	r = !strcmp(where, "top") ? f.part[FOOT_TOP] : !strcmp(where, "disc") ? f.part[FOOT_DISC] : !strcmp(where, "wind") ? f.part[l.winds < 0 ? FOOT_REW : FOOT_FF] : f.band[l.keys];
	off = r.w ? beside(&b, px, &r, page, most, &worst, at) : -1;
	if (off) printf("  FAIL %s, %s: %d dots of %dx%d are not the film's, by %d at most, at %d,%d, and the blend is off by %d\n", state, where, off, r.w, r.h, worst, at[0], at[1], most);
	free(b.px);
	clipfoot_close();
	return off != 0;
}

static int fit(const char *file)
{
	static const foot_word_id SAY[][DECK_KEYS] = {
		{ FOOT_W_BACK, FOOT_W_PAUSE, FOOT_W_SLOW, FOOT_W_DETAILS, FOOT_W_SEEK, FOOT_W_CLIP, FOOT_W_REWIND },
		{ FOOT_W_BACK, FOOT_W_PLAY, FOOT_W_NORMAL, FOOT_W_DETAILS, FOOT_W_SEEK, FOOT_W_CLIP, FOOT_W_REWIND },
		{ FOOT_W_BACK, FOOT_W_START, FOOT_WORDS, FOOT_WORDS, FOOT_W_SEEK, FOOT_WORDS, FOOT_W_REWIND },
		{ FOOT_W_BACK, FOOT_W_END, FOOT_WORDS, FOOT_WORDS, FOOT_W_SEEK, FOOT_WORDS, FOOT_W_REWIND } };
	foot_head f;
	FILE *o = fopen(file, "rb");
	int i, j, bad = 0;

	if (!o || fread(&f, sizeof f, 1, o) != 1 || !clipfoot_open(file, 640, 480)) { printf("  FAIL %s is none\n", file); return 1; }
	fclose(o);
	for (i = FOOT_PLAYS; i <= FOOT_SET_END; i++) {
		const foot_rect *r = &f.part[i], *row = &f.row[i], *band = &f.band[i];

		/* Under the bar, between the two times' edges and in their band */
		if (r->w < 1 || r->x < row->x - 2 || r->x + r->w > row->x + row->w + 2 || r->y < row->y + row->h || r->y + r->h > band->y + band->h) {
			printf("  FAIL keys %d are %dx%d at %d,%d\n", i, r->w, r->h, r->x, r->y);
			bad++;
		}
	}
	for (i = 0; i < 4; i++) {
		deck_view v = { .kind = i == 1 ? DECK_STILL : i == 2 ? DECK_SET_START : i == 3 ? DECK_SET_END : DECK_PLAY, .ctl = 1, .at = 9, .len = 30, .rate = 1,
		                .time = "0:09", .title = clipfoot_word(FOOT_W_TITLE), .en = clipfoot_english(), .word = clipfoot_drawn };

		for (j = 0; j < DECK_KEYS - 1; j++) if (SAY[i][j] != FOOT_WORDS) v.say[j] = clipfoot_word(SAY[i][j]);
		if (i > 1) v.top = clipfoot_word(i == 2 ? FOOT_W_TAPE_START : FOOT_W_TAPE_END);
		deck_reset(true, 1000);
		memset(deck_page(), 0, DECK_W * DECK_H * 4);
		if (!deck_draw(&v, 1000) || deck_cut()) { printf("  FAIL with the effect on: %s has no room\n", deck_cut() ? deck_cut() : "a page"); bad++; }
	}
	clipfoot_close();
	return bad;
}

static bool head(const char *file, foot_head *f)
{
	FILE *o = fopen(file, "rb");
	const bool ok = o && fread(f, sizeof *f, 1, o) == 1 && clipfoot_open(file, 640, 480);

	if (o) fclose(o);
	clipfoot_close();
	if (!ok) printf("  FAIL %s is none\n", file);
	return ok;
}

/* The band of a clip's keys without the times' row, and X at the end of it,
 * the last of the clip's own; and nothing else is in the file */
static int key(const char *file, const char *clip)
{
	foot_head f, c;
	int i, bad = 0;

	if (!head(file, &f) || !head(clip, &c)) return 1;
	{
		const foot_rect *r = &f.part[FOOT_KEEP], *b = &f.band[FOOT_KEEP], *k = &c.part[FOOT_PLAYS], *kb = &c.band[FOOT_PLAYS];

		/* A word's last letter has its own room beside it */
		if (r->w < 32 || abs(r->x + r->w - k->x - k->w) > 3 || r->y < f.row[FOOT_KEEP].y || r->y + r->h > k->y + k->h + 2) {
			printf("  FAIL a rewind's key is %dx%d at %d,%d, and a clip's keys %dx%d at %d,%d\n", r->w, r->h, r->x, r->y, k->w, k->h, k->x, k->y);
			bad++;
		}
		/* Over the key what the clip's has over its times, which are not there */
		if (b->x != kb->x || b->w != kb->w || b->y + b->h != kb->y + kb->h || f.row[FOOT_KEEP].h ||
		    f.row[FOOT_KEEP].y + c.gap - b->y != c.row[FOOT_PLAYS].y - kb->y) {
			printf("  FAIL its band is %dx%d at %d,%d\n", b->w, b->h, b->x, b->y);
			bad++;
		}
	}
	for (i = 0; i < FOOT_PARTS; i++) if (i != FOOT_KEEP && f.part[i].w) { printf("  FAIL a game's file has part %d\n", i); bad++; }
	if (c.part[FOOT_KEEP].w) { printf("  FAIL a clip's file has a rewind's key\n"); bad++; }
	return bad;
}

int main(int n, char **a)
{
	int bad;

	if (n == 5 && !strncmp(a[1], "--sample", 8)) { sample(a[2], atoi(a[3]), atoi(a[4]), !strcmp(a[1], "--sample-key")); return 0; }
	if (n == 8 && !strcmp(a[1], "--film")) return film(a[2], a[3], a[4], a[5], (unsigned)strtoul(a[6], NULL, 16), atoi(a[7]));
	if (n == 3 && !strcmp(a[1], "--fit")) return fit(a[2]) != 0;
	if (n == 4 && !strcmp(a[1], "--key")) return key(a[2], a[3]) != 0;
	bad = plain(a[0]);
	printf("clipfoot-test: %d ok, %d failed\n", g_pass, g_fail);
	return bad != 0;
}
