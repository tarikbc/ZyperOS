/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-fbpage: what plastron's splash on a framebuffer (splash-fb.c,
 * the TrimUI Brick's and Smart Pro's) writes to its page reaches the panel
 * (package/splash/src/fbpage.h). Two stand-in framebuffers: one whose panel
 * shows the page itself, as the Brick's display scans fb0, and one whose
 * panel shows only a copy of the page made at each pan, as the Smart Pro's
 * fb0, which Allwinner's driver turns onto its portrait panel with the G2D.
 * On both, after every frame put, the panel is the frame; the turned one is
 * panned once for each write and never for nothing, the other never; a
 * page cleared under it (EGL's setup) is written again whole and shown; a
 * pan refused (another page on the screen) is not counted. Then splash-fb.c
 * as it ships: the turn read from the framebuffer's rotate, and no write to
 * the page in its main but through fbpage_put, the first frame's alone
 * before its own pan.
 *
 *   build-native/fbpage-check [splash-fb.c]
 */
#include "../plastron/buildroot/package/splash/src/fbpage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

/* A small framebuffer page: 64 x 40 pixels */
#define W 64
#define H 40
#define LINE (W * 4)
#define SIZE (LINE * H)

/* A stand-in framebuffer: the page splash-fb.c draws into, and the panel. A
 * turned one's panel is a copy of the page made at each pan; another's is
 * the page itself. `elsewhere` is the screen on another page (EGL's,
 * ZyperOS's): a pan is refused then, as splash-fb.c's page_pan does. */
struct standin {
	uint8_t page[SIZE];
	uint8_t copy[SIZE];
	int turned, elsewhere;
	unsigned pans;
};

static int standin_pan(void *ctx)
{
	struct standin *s = ctx;

	if (s->elsewhere) return -1;
	s->pans++;
	if (s->turned) memcpy(s->copy, s->page, SIZE);
	return 0;
}

/* What the stand-in's panel shows */
static const uint8_t *panel(const struct standin *s)
{
	return s->turned ? s->copy : s->page;
}

/* Frame n of a small animation: a ground, and a band of rows that moves
 * down a row a frame and changes colour, as the boot animation's bands do.
 * Its changed rows from frame n - 1 in *lo, *hi. */
static void frame(uint8_t *pixels, unsigned n, unsigned *lo, unsigned *hi)
{
	uint32_t *p = (uint32_t *)pixels;
	unsigned top = 4 + n % 24;

	for (unsigned y = 0; y < H; y++)
		for (unsigned x = 0; x < W; x++)
			p[y * W + x] = y >= top && y < top + 8 ? 0xff000000u | (n * 0x0a1b2c) : 0xff111310u;
	*lo = n ? top - 1 : 0;
	*hi = n ? top + 8 : H;
}

/* Twelve frames through fbpage_put on stand-in `s`, as splash-fb.c's loop
 * puts them: whether its panel was each frame right after it was put */
static int animate(struct standin *s, struct fbpage *fp, uint8_t *pixels)
{
	int each = 1;

	for (unsigned n = 0; n < 12; n++) {
		unsigned lo, hi;

		frame(pixels, n, &lo, &hi);
		fbpage_put(fp, lo, hi);
		if (memcmp(panel(s), pixels, SIZE)) each = 0;
	}
	return each;
}

static void setup(struct standin *s, struct fbpage *fp, uint8_t *pixels, int turned)
{
	memset(s, 0, sizeof *s);
	s->turned = turned;
	memset(fp, 0, sizeof *fp);
	fp->page = s->page;
	fp->pixels = pixels;
	fp->line = LINE;
	fp->rows = H;
	fp->turned = turned;
	fp->pan = standin_pan;
	fp->ctx = s;
}

/* The source at `path`, whole, or NULL */
static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *text = NULL;
	long n;

	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (text = malloc((size_t)n + 1))) {
		if (fread(text, 1, (size_t)n, f) != (size_t)n) { free(text); text = NULL; }
		else text[n] = 0;
	}
	fclose(f);
	return text;
}

/* How often `what` is in `text` */
static int count(const char *text, const char *what)
{
	int n = 0;

	for (const char *p = text; (p = strstr(p, what)); p += strlen(what)) n++;
	return n;
}

int main(int argc, char **argv)
{
	static uint8_t pixels[SIZE];
	struct standin s;
	struct fbpage fp;
	unsigned lo, hi;

	printf("check-fbpage:\n");
	printf("  which framebuffers show their page only through a pan (fb_var_screeninfo's rotate):\n");
	CHECK(!fbpage_turned(0), "rotate 0, nothing turns it (the Brick's fb0): the panel shows the page");
	CHECK(fbpage_turned(0x300), "the G2D's turn, 0x300, as Allwinner's driver sets it (the Smart Pro's fb0)");
	CHECK(fbpage_turned(0x100) && fbpage_turned(1), "any other turn");

	printf("  a framebuffer whose panel shows the page itself (the Brick's):\n");
	setup(&s, &fp, pixels, 0);
	CHECK(animate(&s, &fp, pixels), "the panel is each frame as it is put");
	CHECK(s.pans == 0 && fp.panned == 0, "never panned");

	printf("  a framebuffer whose panel shows a copy made at each pan (the Smart Pro's):\n");
	setup(&s, &fp, pixels, 1);
	CHECK(animate(&s, &fp, pixels), "the panel is each frame as it is put");
	CHECK(s.pans == 12 && fp.panned == 12, "panned once a frame");
	fbpage_put(&fp, 5, 5);
	CHECK(s.pans == 12, "nothing written, the page whole: no pan (the held last frame, 8 ms a look)");
	memset(s.page, 0, SIZE);
	CHECK(fbpage_put(&fp, 0, 0) && fp.repaired == 1 && s.pans == 13 && !memcmp(panel(&s), pixels, SIZE),
	      "the page cleared under it (EGL's setup): written again whole, and shown");
	frame(pixels, 12, &lo, &hi);
	CHECK(fbpage_put(&fp, lo, hi + 1000) && !memcmp(panel(&s), pixels, SIZE) && s.pans == 14,
	      "rows past the page's foot: as far as the foot");
	s.elsewhere = 1;
	frame(pixels, 13, &lo, &hi);
	CHECK(fbpage_put(&fp, lo, hi) && s.pans == 14 && fp.panned == 14 && !memcmp(s.page, pixels, SIZE),
	      "the screen on another page: the page written, no pan, none counted");

	printf("  the same framebuffer written without the pan, as splash-fb.c did until now:\n");
	setup(&s, &fp, pixels, 1);
	fp.turned = 0;
	frame(pixels, 0, &lo, &hi);
	memcpy(s.page, pixels, SIZE);
	standin_pan(&s); /* the first frame's own pan */
	uint8_t first[SIZE];
	memcpy(first, pixels, SIZE);
	animate(&s, &fp, pixels);
	CHECK(!memcmp(panel(&s), first, SIZE) && memcmp(panel(&s), pixels, SIZE),
	      "its panel keeps the first frame, the plain ground, whatever is put after (what the Smart Pro showed)");

	printf("  splash-fb.c as it ships:\n");
	const char *path = argc > 1 ? argv[1] : "plastron/buildroot/package/splash/src/splash-fb.c";
	char *text = slurp(path), *m = text ? strstr(text, "\nint main(") : NULL;
	if (!m) {
		printf("  FAIL cannot read %s's main\n", path);
		fails++;
	} else {
		char *pan = strstr(m, "FBIOPAN_DISPLAY"), *write = strstr(m, "memcpy(page");

		CHECK(strstr(m, "fbpage_turned(var.rotate)") != NULL,
		      "the turn read from the framebuffer's rotate, before the first frame");
		CHECK(write && pan && write < pan && count(m, "memcpy(page") == 1,
		      "no write to the page in its main but the first frame's, before its own pan");
		CHECK(count(m, "fbpage_put(&fp") >= 2, "the frames and the held frame's lines through fbpage_put");
		CHECK(strstr(text, ".pan = page_pan") && strstr(text, "var.yoffset != fb.yoffset"),
		      "its pan never moves the screen off another page");
	}
	free(text);
	if (fails) { printf("check-fbpage: %d failed\n", fails); return 1; }
	printf("check-fbpage: all passed\n");
	return 0;
}
