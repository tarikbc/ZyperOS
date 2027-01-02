/* A tape's words in the player's language (src/tapewords.h): each file named
 * is read, every line Diatom writes is in it and wide enough to read on the
 * narrowest pictures, and one cut short or spoilt is refused, not read past
 * (built with the address sanitizer). With --keep DIR, pictures to look at. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tapelook.h"
#include "tapewords.h"

static const char *const LINES[][3] = {
	{ "LOADED", "", "HOLD L2 TO GO BACK" },
	{ "RESET", "", "SELECT+L2 TO GO BACK" }, { "INDEX", "-0:12", "BEFORE THE LOAD" }, { "INDEX", "-0:12", "BEFORE THE RESET" },
	{ "INDEX", "-0:12", "YOUR SAVE" }, { "STILL", "-0:12", "YOUR MARK" }, { "STILL", "-0:12", "X SAVE A CLIP" },
	{ "PRESS ANY", "BUTTON >", "WARIO LAND 4" },
	{ "LAST TIME", "ON...", "ANY BUTTON SKIPS" }, { "NO MARK", "ON THE TAPE", "" }, { "NO MARK", "IN THIS GAME", "" },
	{ "MARK", "SET", "" },
	{ "NOT WITH A", "LINK CABLE", "" }, { "SAVED SINCE", "THE MARK", "" }, { "RETRY", "FAILED", "" }, { "NO MORE", "MARKS", "" },
	{ "START", "-0:30", "WARIO LAND 4" }, { "LET GO", "TO UNDO", "" }, { "REWIND", "UNDONE", "" }, { "LOAD", "UNDONE", "" },
	{ "RESET", "UNDONE", "" }, { "TRY 3", "", "LAST TRY 0:12.3" },
	{ "SAVING", "0:30", "" }, { "CLIP", "SAVED", "" }, { "CLIP", "FAILED", "" }, { "NO CLIP", "HERE", "" }, { "NO CLIP", "WITH CHEATS", "" }, { "NO CLIP", "IN THIS GAME", "" },
	{ "ONE AT", "A TIME", "" }, { "NO MORE", "CLIPS", "" }, { "SET START", "0:12", "" }, { "SET END", "0:15", "" },
	{ "TOO SHORT", "", "" }, { "SAVING", "VIDEO", "B CANCELS" }, { "VIDEO", "SAVED", "" }, { "VIDEO", "FAILED", "" }, { "NO VIDEO", "", "" },
	{ "PRACTICE", "", "MENU GOES BACK" },
	{ "REW <<", "-0:12", "WARIO LAND 4" }, { "FF >>", "2X", "" }
};
#define N ((int)(sizeof LINES / sizeof *LINES))
static int g_fail, g_pass;

static void ck(int cond, const char *file, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s: %s\n", file, what);
}

static bool there(const char *top, const char *under)
{
	char k[64];

	if (!strncmp(top, "TRY ", 4)) top = "TRY";
	if (!strncmp(top, "LAST TRY ", 9)) top = "LAST TRY";
	if (!strncmp(top, "SELECT+", 7) || !strncmp(top, "X ", 2)) top = strchr(top, ' ') + 1;
	snprintf(k, sizeof k, "%s\n%s", top, under);
	return (*under && tapewords_find(k, strlen(k), 1, false)) || tapewords_find(top, strlen(top), 0, false);
}

static void keep(const char *dir, const char *file, int page, const uint32_t *px, int w, int h)
{
	const char *b = strrchr(file, '/');
	char p[512];
	FILE *f;
	int i;

	snprintf(p, sizeof p, "%s/%s-%02d.ppm", dir, b ? b + 1 : file, page);
	if (!(f = fopen(p, "wb"))) return;
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (i = 0; i < w * h; i++) { fputc(px[i] >> 16 & 255, f); fputc(px[i] >> 8 & 255, f); fputc(px[i] & 255, f); }
	fclose(f);
}

static void pictures(const char *file, const char *dir)
{
	static const int size[][2] = { { 256, 224 }, { 160, 144 }, { 320, 240 }, { 640, 480 }, { 96, 64 }, { 1, 1 } };
	int s, i, plain, ow, oh;

	for (s = 0; s < 6; s++) {
		const int w = size[s][0], h = size[s][1];
		uint32_t *px = malloc((size_t)(w * h) * 4);

		for (i = 0; i < w * h; i++) px[i] = i / w < h / 2 ? 0x3a6ea5 : 0x2f7d32;
		for (plain = 0; plain < 2; plain++)
			for (i = 0; i < N; i++) {
				const tape_look l = { .plain = plain, .forward = true, .top = LINES[i][0], .under = LINES[i][1], .foot = LINES[i][2],
				                      .key = "X SAVE A CLIP" };
				const uint32_t *o = tape_draw(px, w, h, (size_t)w * 4, 4, &l, 4000, &ow, &oh);

				if (!o) { ck(0, file, "a picture"); continue; }
				if (dir && s == 0) keep(dir, file, plain * 50 + i, o, ow, oh);
			}
		free(px);
	}
}

/* Use actual source-frame sizes. In particular 160 x 144 is doubled
 * before drawing, whereas 160 x 224 stays 160 wide. The panel's size
 * does not enter the tape renderer. */
static void recap(const char *file, const char *dir)
{
	static const int size[][2] = {
		{ 144, 224 }, { 160, 224 }, { 256, 224 }, { 320, 240 }, { 160, 144 },
		{ 144, 448 }, { 160, 400 }, { 256, 448 }, { 320, 480 }, { 640, 480 }
	};
	const bool english = !tapewords_on();

	for (unsigned i = 0; i < sizeof size / sizeof *size; i++)
	for (int bpp = 2; bpp <= 4; bpp += 2) {
		const int w = size[i][0], h = size[i][1];
		void *px = calloc((size_t)w * h, (size_t)bpp);
		if (!px) { ck(0, file, "frame allocation"); return; }
		for (int end = 0; end < 2; end++)
			for (int mode = 0; mode < 4; mode++) {
				const bool plain = mode == 2;
				if (plain && english) continue;   /* the platform HUD */
				const int tall = h >= 200 ? h : h * 2;
				/* Put the moving bar on the footer itself as well. */
				const uint64_t ms = mode == 3 ? (uint64_t)(tall + 30 - (tall >= 400 ? 54 : 27)) * 1000 / 150 :
				                    mode == 1 ? 733 : 4000;
				tape_look l = { .recap = true, .forward = true, .plain = plain, .k = mode == 1 || mode == 3 ? .7 : 0,
				                .top = end ? "PRESS ANY" : "LAST TIME", .under = end ? "BUTTON >" : "ON...",
				                .foot = end ? "ABCDEFGHIJKLMNOPQRSTUVWX" : "ANY BUTTON SKIPS" };
				int W, H;
				const uint32_t *out = tape_draw(px, w, h, (size_t)w * bpp, bpp, &l, ms, &W, &H);
				if (!out) { ck(0, file, "recap output"); continue; }
				if (dir && bpp == 4 && (i == 0 || i == 5)) keep(dir, file, 100 + (int)i * 10 + end * 4 + mode, out, W, H);
				uint32_t *copy = malloc((size_t)W * H * sizeof *copy);
				if (!copy) { ck(0, file, "recap copy"); continue; }
				memcpy(copy, out, (size_t)W * H * sizeof *copy);
				/* A matched blank removes the noise, including the moving
				 * bar. Compare the entire line in plain mode. */
				l.top = l.under = l.foot = NULL;
				out = tape_draw(px, w, h, (size_t)w * bpp, bpp, &l, ms, &W, &H);
				int lo = W, hi = -1, ink = 0;
				if (out) for (int y = plain ? 0 : H / 2; y < (plain ? H / 2 : H); y++)
					for (int x = 0; x < W; x++) {
						const int k = y * W + x;
						if (copy[k] == out[k]) continue;
						if (x < lo) lo = x;
						if (x > hi) hi = x;
						ink++;
					}
				char msg[144];
				snprintf(msg, sizeof msg, "%dx%d %s mode %d, ink %d..%d", w, h, end ? "name" : "skip", mode, lo, hi);
				ck(ink > 20 && lo >= (mode == 0 ? 16 : 2) && hi < W - (mode == 0 ? 8 : 2), file, msg);
				if (english || (end && !plain)) {
					/* Replace the last bitmap letter by a space of the same
					 * width. Missing final glyphs cannot pass this test. */
					l.foot = end ? "ABCDEFGHIJKLMNOPQRSTUVW " : "ANY BUTTON SKIP ";
					out = tape_draw(px, w, h, (size_t)w * bpp, bpp, &l, ms, &W, &H);
					int changed = 0;
					if (out) for (int y = H / 2; y < H; y++)
						for (int x = 0; x < W; x++) changed += copy[y * W + x] != out[y * W + x];
					ck(changed > 0, file, "last bitmap glyph reaches the frame");
				} else {
					/* Hide just the footer. Plain output also has a header. */
					l.top = end ? "PRESS ANY" : "LAST TIME";
					l.under = end ? "BUTTON >" : "ON...";
					out = tape_draw(px, w, h, (size_t)w * bpp, bpp, &l, ms, &W, &H);
					ck(out && memcmp(copy, out, (size_t)W * H * 4), file, "translated footer contributes ink");
				}
				free(copy);
			}
		free(px);
	}
}

int main(int argc, char **argv)
{
	const char *dir = NULL;
	int a, i;

	for (a = 1; a < argc; a++) {
		FILE *f;
		uint8_t *all;
		long n, cut;
		char tmp[512];

		if (!strcmp(argv[a], "--keep") && a + 1 < argc) { dir = argv[++a]; continue; }
		if (!strcmp(argv[a], "--english")) {
			ck(tapewords_load("") && !tapewords_on(), "en", "native bitmap");
			recap("en", dir);
			continue;
		}
		ck(tapewords_load(argv[a]) && tapewords_on(), argv[a], "is read");
		if (!tapewords_on()) continue;
		for (i = 0; i < N - 2; i++) {
			if (!strcmp(LINES[i][0], "INDEX") || !strcmp(LINES[i][0], "STILL")) { ck(there(LINES[i][2], ""), argv[a], LINES[i][2]); continue; }
			ck(there(LINES[i][0], LINES[i][1]), argv[a], LINES[i][0]);
			if (LINES[i][2][0] && strcmp(LINES[i][2], "WARIO LAND 4")) ck(there(LINES[i][2], ""), argv[a], LINES[i][2]);
		}
		/* No line smaller than two thirds of the recorder's letters on 256
		 * dots, which is where the drawing starts to shrink it */
		for (i = 0; i < N - 2; i++) {
			int k;

			for (k = 0; k < 2; k++) {
				char key[64];
				const tape_word *w;

				snprintf(key, sizeof key, "%s\n%s", LINES[i][0], LINES[i][1]);
				w = tapewords_find(key, strlen(key), k, false);
				if (w && w->w * 14 / w->cap_h > 228 * 3 / 2) { printf("  %s %d: %d wide\n", LINES[i][0], k, w->w * 14 / w->cap_h); ck(0, argv[a], "a line too long"); }
			}
			if (LINES[i][2][0]) {
				const tape_word *w = tapewords_find(LINES[i][2], strlen(LINES[i][2]), 0, false);

				if (w && w->w * 14 / w->cap_h > 228 * 3 / 2) { printf("  %s: %d wide\n", LINES[i][2], w->w * 14 / w->cap_h); ck(0, argv[a], "a foot too long"); }
			}
		}
		recap(argv[a], dir);
		pictures(argv[a], dir);
		/* With VHS Effect off the longest line stays inside 256 dots: its
		 * left edge as it was */
		{
			uint32_t *px = calloc(256 * 224, 4);
			int ow, oh, y;

			for (i = 0; i < N; i++) {
				const tape_look l = { .plain = true, .top = LINES[i][0], .under = LINES[i][1], .foot = LINES[i][2] };
				const uint32_t *o = tape_draw(px, 256, 224, 1024, 4, &l, 4000, &ow, &oh);
				bool in = o != NULL;

				for (y = 0; in && y < 40; y++) in = !o[y * ow] && !o[y * ow + 3];
				ck(in, argv[a], LINES[i][0]);
			}
			free(px);
		}
		/* Cut short anywhere, and a line said to be longer than the file */
		if (!(f = fopen(argv[a], "rb"))) return 1;
		fseek(f, 0, SEEK_END);
		n = ftell(f);
		rewind(f);
		all = malloc((size_t)n);
		if (fread(all, 1, (size_t)n, f) != (size_t)n) return 1;
		fclose(f);
		snprintf(tmp, sizeof tmp, "%s.cut", argv[a]);
		for (cut = 0; cut < n; cut += cut < 64 ? 1 : n / 40) {
			f = fopen(tmp, "wb");
			fwrite(all, 1, (size_t)cut, f);
			fclose(f);
			if (tapewords_load(tmp) || tapewords_on()) { ck(0, argv[a], "a file cut short is refused"); break; }
		}
		free(all);
		remove(tmp);
		ck(tapewords_load("") && !tapewords_on(), argv[a], "and none is English");
		/* A word as each is done: on a slow computer the whole list takes
		 * minutes, and tools/check-run.py takes two with none for a hang */
		printf("  %s: read and drawn\n", argv[a]);
		fflush(stdout);
	}
	tape_free();
	printf("tapewords_test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
