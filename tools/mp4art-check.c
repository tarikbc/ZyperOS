/* SPDX-License-Identifier: GPL-3.0-only */
/* Does MP4 pick the right record, and ask for it the way MusicBrainz asks?
 *
 *     make check-mp4art
 *
 * THE RULE, against what MusicBrainz actually said about the first card's
 * seven albums on 2026-09-19 (tools/fixtures/musicbrainz, trimmed to the fields
 * the rule reads). Two of them put a same-named single first and one matched
 * three bands, so a rule that took the first hit, or the first album, would
 * pass half of this.
 *
 * THE RUN, on a network made of stubs: it keeps MusicBrainz's pace, waits and
 * asks once more when told it is busy, counts a release with no front cover as
 * missing rather than failed, and stops after three failures in a row.
 *
 * No network, no device.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/mp4art.h"
#include "../src/net.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

static char *slurp(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	long n;
	char *b;

	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	b = malloc((size_t)n + 1);
	*len = fread(b, 1, (size_t)n, f);
	b[*len] = '\0';
	fclose(f);
	return b;
}

/* ---- the rule ----------------------------------------------------------- */

static void the_rule(void)
{
	static const struct { const char *file; int tracks; const char *rg, *why; } t[] = {
		{ "la-strada", 6, "7f05f461-7ac5-44af-99f9-8445dbf1547b",
		  "La Strada: three bands answer, and six tracks is the 2009 EP" },
		{ "passion-pit", 5, "038e07e0-18a6-42fe-937c-45d729b605e5",
		  "a five-track rip of a six-track EP still finds it" },
		{ "pixies", 15, "ac9b0a0c-0da6-387f-8c09-65783187346a", "Trompe le Monde" },
		{ "radiohead", 12, "b8048f24-c026-3398-b23a-b5e50716cbc7",
		  "The Bends the album, not the single MusicBrainz lists first" },
		{ "sara-bareilles", 12, "c9b76206-b134-3ba8-a1de-265999104ec2",
		  "Little Voice the album, not the single MusicBrainz lists first" },
		{ "the-xx", 11, "23355caf-a543-4b5f-80fe-449101868fc1", "xx" },
		{ "they-might-be-giants", 19, "9eed8bfd-2eb6-3e02-a1ac-8cd9b2628ce6", "Flood" },
	};
	char path[256], rg[64];
	size_t len, i;

	printf("the rule, against MusicBrainz's own replies\n");
	for (i = 0; i < sizeof t / sizeof t[0]; i++) {
		char *j;

		snprintf(path, sizeof path, "tools/fixtures/musicbrainz/%s.json", t[i].file);
		j = slurp(path, &len);
		CHECK(j != NULL, "fixture %s", path);
		if (!j) continue;
		CHECK(mp4art_pick(j, len, t[i].tracks, rg, sizeof rg) && !strcmp(rg, t[i].rg),
		      "%s: got %s", t[i].why, rg);
		free(j);
	}
	CHECK(!mp4art_pick("{\"releases\":[]}", 15, 5, rg, sizeof rg),
	      "no releases is no album");
	CHECK(!mp4art_pick("{\"releases\":[{\"score\":60,\"track-count\":5,"
	                    "\"release-group\":{\"id\":\"x\"}}]}", 77, 5, rg, sizeof rg),
	      "a match MusicBrainz is not sure of is no match");
	CHECK(!mp4art_pick("not json", 8, 5, rg, sizeof rg), "and a reply that is not JSON");
}

static void the_url(void)
{
	char u[2400];

	printf("the search\n");
	CHECK(mp4art_search_url("Radiohead", "The Bends", u, sizeof u) &&
	      !strcmp(u, "https://musicbrainz.org/ws/2/release/?query=release%3A%22The%20"
	                 "Bends%22%20AND%20artist%3A%22Radiohead%22&fmt=json&limit=25"),
	      "a release by its title and artist: %s", u);
	CHECK(mp4art_search_url("A \"Band\"", "Back\\slash (Deluxe)", u, sizeof u) &&
	      strstr(u, "%5C%22Band%5C%22") && strstr(u, "Back%5C%5Cslash%20%28Deluxe%29"),
	      "quotes and backslashes escaped inside the phrase, parentheses left: %s", u);
	CHECK(!mp4art_search_url("x", "y", u, 40), "a URL that does not fit is refused");
	CHECK(mp4art_search_url("", "Trompe Le Monde", u, sizeof u) &&
	      strstr(u, "query=release%3A%22Trompe%20Le%20Monde%22&") && !strstr(u, "artist"),
	      "no artist is the title alone: %s", u);
}

/* The three albums that missed on the card, 2026-09-28, and what each is asked
 * as after its folder names find nothing. See mp4art_tries. */
static void the_tries(void)
{
	char ar[MP4ART_TRIES][128], al[MP4ART_TRIES][128];
	int n;

	printf("the ways of asking\n");
	n = mp4art_tries("Son Little", "Son Little (Deluxe Edition)", ar, al);
	CHECK(n == 2 && !strcmp(al[1], "Son Little") && !strcmp(ar[1], "Son Little"),
	      "an edition dropped from the title: %d, \"%s\"", n, n > 1 ? al[1] : "");
	n = mp4art_tries("Yo-Yo Ma, Stuart Duncan, Edgar Meyer, Chris Thile",
	                  "The Goat Rodeo Sessions", ar, al);
	CHECK(n == 2 && !strcmp(ar[1], "Yo-Yo Ma") && !strcmp(al[1], "The Goat Rodeo Sessions"),
	      "the first of several artists: %d, \"%s\"", n, n > 1 ? ar[1] : "");
	n = mp4art_tries("Trompe Le Monde", "Trompe Le Monde", ar, al);
	CHECK(n == 2 && !ar[1][0] && !strcmp(al[1], "Trompe Le Monde"),
	      "a folder with no artist above it: the title alone: %d", n);
	n = mp4art_tries("Simon & Garfunkel", "Bookends", ar, al);
	CHECK(n == 2 && !strcmp(ar[0], "Simon & Garfunkel") && !strcmp(ar[1], "Simon"),
	      "the names as typed are always asked first: %d", n);
	n = mp4art_tries("Radiohead", "The Bends", ar, al);
	CHECK(n == 1, "nothing to drop, nothing asked twice: %d", n);
	n = mp4art_tries("Talking Heads", "Fear Of Music [Bonus Tracks]", ar, al);
	CHECK(n == 2 && !strcmp(al[1], "Fear Of Music"), "brackets as well: \"%s\"",
	      n > 1 ? al[1] : "");
	n = mp4art_tries("X", "(Untitled)", ar, al);
	CHECK(n == 1, "a title that is all parentheses is left whole: %d", n);
}

static void the_sizes(void)
{
	/* The headers only: the size is read from them and nothing past. */
	static const unsigned char png[] = {
		0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R',
		0, 0, 0x01, 0x2C, 0, 0, 0x00, 0xE1,                          /* 300 x 225 */
	};
	static const unsigned char jpg[] = {
		0xFF, 0xD8,
		0xFF, 0xE1, 0x00, 0x08, 'E', 'x', 'i', 'f', 0, 0,            /* APP1, skipped */
		0xFF, 0xDB, 0x00, 0x04, 0, 0,                                /* DQT, skipped */
		0xFF, 0xC0, 0x00, 0x11, 0x08, 0x01, 0xF4, 0x01, 0xF3,        /* SOF0 499 x 500 */
	};
	char p[64];
	int w = 0, h = 0;
	FILE *f;

	printf("a cover's size, from its header\n");
	/* This run's own file: two runs at once never read each other's */
	snprintf(p, sizeof p, "/tmp/mp4art-check-%ld.img", (long)getpid());
	f = fopen(p, "wb"); fwrite(png, 1, sizeof png, f); fclose(f);
	CHECK(mp4art_image_size(p, &w, &h) && w == 300 && h == 225, "PNG: %dx%d", w, h);
	f = fopen(p, "wb"); fwrite(jpg, 1, sizeof jpg, f); fclose(f);
	CHECK(mp4art_image_size(p, &w, &h) && w == 499 && h == 500,
	      "JPEG, past the segments before its frame: %dx%d", w, h);
	f = fopen(p, "wb"); fputs("GIF89a....................", f); fclose(f);
	CHECK(!mp4art_image_size(p, &w, &h), "anything else is no size");
	CHECK(!mp4art_image_fits(p), "a file that only begins as a GIF was let through");
	f = fopen(p, "wb"); fputs("P6 12000 12000 255 a picture of a kind whose size is not read", f); fclose(f);
	CHECK(!mp4art_image_size(p, &w, &h) && !mp4art_image_fits(p), "a picture of a kind whose size is not read (it could be of any size) was let through");
	CHECK(mp4art_image_fit(p) == 0, "a picture of a kind whose size is not read is not told from a file that was not opened");
	CHECK(mp4art_image_fit("/nonexistent/zyperos/cover.jpg") == -1 && !mp4art_image_fits("/nonexistent/zyperos/cover.jpg"),
	      "a file that is not there was judged as a picture too large");
	/* A JPEG with bytes that are no marker between two segments, which its decoder passes
	 * over: measured all the same, so a cover that opens is not turned away */
	{
		static const unsigned char stray[] = {
			0xFF, 0xD8,
			0xFF, 0xE1, 0x00, 0x08, 'E', 'x', 'i', 'f', 0, 0,
			0x00, 0x00, 0x41,                                            /* no marker */
			0xFF, 0xDB, 0x00, 0x04, 0, 0,
			0xFF, 0xC0, 0x00, 0x11, 0x08, 0x02, 0x58, 0x03, 0x20,        /* SOF0 800 x 600 */
		}, wide[] = {
			0xFF, 0xD8,
			0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x64, 0x2E, 0xE0,        /* SOF0 12000 x 100 */
		};

		f = fopen(p, "wb"); fwrite(stray, 1, sizeof stray, f); fclose(f);
		CHECK(mp4art_image_size(p, &w, &h) && w == 800 && h == 600 && mp4art_image_fits(p), "a JPEG with stray bytes: %dx%d", w, h);
		f = fopen(p, "wb"); fwrite(wide, 1, sizeof wide, f); fclose(f);
		CHECK(mp4art_image_size(p, &w, &h) && w == 12000 && h == 100 && !mp4art_image_fits(p), "a JPEG too wide: %dx%d", w, h);
	}
	/* The size is the one the decoder comes to. A marker with no length (a restart, TEM, a
	 * stuffed zero) is two bytes to it: read as a segment with a length, the walk went to
	 * wherever the next two bytes said, where a small frame could stand for a huge one */
	{
		static const unsigned char big[] = { 0xFF, 0xC0, 0x00, 0x11, 0x08, 0x2E, 0xE0, 0x2E, 0xE0 };   /* 12000 x 12000 */
		static const unsigned char decoy[] = { 0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x64, 0x00, 0x64 }; /* 100 x 100 */
		static const unsigned char lone[] = { 0xD0, 0x01, 0x00, 0xD7 };
		static unsigned char file[70000];
		size_t k;

		for (k = 0; k < sizeof lone; k++) {
			memset(file, 0, sizeof file);
			file[0] = 0xFF; file[1] = 0xD8; file[2] = 0xFF; file[3] = lone[k];
			memcpy(file + 4, big, sizeof big);
			/* where a length of 0xFFC0 read at the marker would land */
			memcpy(file + 4 + 0xFFC0, decoy, sizeof decoy);
			f = fopen(p, "wb"); fwrite(file, 1, sizeof file, f); fclose(f);
			CHECK(mp4art_image_size(p, &w, &h) && w == 12000 && h == 12000 && !mp4art_image_fits(p),
			      "a JPEG with the marker FF %02X before its frame: %dx%d", lone[k], w, h);
		}
		/* A second start of image, the end, or a scan before any frame: no JPEG to measure */
		{
			static const unsigned char two[] = { 0xFF, 0xD8, 0xFF, 0xD8, 0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x64, 0x00, 0x64 };
			static const unsigned char scan[] = { 0xFF, 0xD8, 0xFF, 0xDA, 0x00, 0x04, 0, 0, 0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x64, 0x00, 0x64 };

			f = fopen(p, "wb"); fwrite(two, 1, sizeof two, f); fclose(f);
			CHECK(!mp4art_image_size(p, &w, &h) && !mp4art_image_fits(p), "a JPEG with two starts was measured");
			f = fopen(p, "wb"); fwrite(scan, 1, sizeof scan, f); fclose(f);
			CHECK(!mp4art_image_size(p, &w, &h), "a JPEG with a scan before its frame was measured");
		}
	}
	/* The other kinds a file under a cover's name is shown as today: a GIF by its first
	 * picture's own size (not the screen's in its head), a BMP of either header, a WebP of
	 * each of its three kinds. Each has the limit, and none is turned away for its kind */
	{
		static const unsigned char gif[] = {
			'G', 'I', 'F', '8', '9', 'a', 0x0A, 0x00, 0x0A, 0x00, 0x80, 0, 0,       /* a screen of 10 x 10, two colors */
			0, 0, 0, 255, 255, 255,
			0x21, 0xF9, 0x04, 0, 0, 0, 0, 0x00,                                     /* an extension, one block */
			0x21, 0xFE, 0x02, 'h', 'i', 0x03, 'y', 'o', 'u', 0x00,                  /* a comment, two blocks */
			0x2C, 0, 0, 0, 0, 0x40, 0x1F, 0x70, 0x17, 0x00,                         /* the picture: 8000 x 6000 */
		};
		static const unsigned char gif_ok[] = {
			'G', 'I', 'F', '8', '7', 'a', 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0, 0,       /* a screen of 65535, no colors */
			0x2C, 0, 0, 0, 0, 0x20, 0x03, 0x58, 0x02, 0x00,                         /* the picture: 800 x 600 */
		};
		static const unsigned char bmp_core[] = { 'B', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 26, 0, 0, 0, 12, 0, 0, 0, 0x20, 0x03, 0x58, 0x02, 1, 0, 24, 0 };
		static const unsigned char bmp_info[] = { 'B', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0,
		                                          0x20, 0x03, 0, 0, 0xA8, 0xFD, 0xFF, 0xFF, 1, 0, 24, 0, 0, 0 };          /* 800 x -600 */
		static const unsigned char bmp_big[] = { 'B', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0,
		                                         0xE0, 0x2E, 0, 0, 0x64, 0, 0, 0, 1, 0, 24, 0, 0, 0 };                    /* 12000 x 100 */
		static const unsigned char webp_x[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', 'X', 10, 0, 0, 0,
		                                        0, 0, 0, 0, 0x1F, 0x03, 0x00, 0x57, 0x02, 0x00, 0, 0 };                   /* 800 x 600 */
		static const unsigned char webp_l[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', 'L', 10, 0, 0, 0,
		                                        0x2F, 0x1F, 0xC3, 0x95, 0x00, 0, 0, 0, 0, 0, 0, 0 };                      /* 800 x 600 */
		static const unsigned char webp_v[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', ' ', 10, 0, 0, 0,
		                                        0, 0, 0, 0x9D, 0x01, 0x2A, 0xE0, 0x2E, 0x64, 0x00, 0, 0 };                /* 12000 x 100 */
		const struct { const unsigned char *b; size_t n; int w, h; const char *what; } kinds[] = {
			{ gif, sizeof gif, 8000, 6000, "a GIF, its picture larger than its screen" },
			{ gif_ok, sizeof gif_ok, 800, 600, "a GIF, its picture smaller than its screen" },
			{ bmp_core, sizeof bmp_core, 800, 600, "a BMP with the short header" },
			{ bmp_info, sizeof bmp_info, 800, 600, "a BMP top to bottom" },
			{ bmp_big, sizeof bmp_big, 12000, 100, "a BMP too wide" },
			{ webp_x, sizeof webp_x, 800, 600, "a WebP, extended" },
			{ webp_l, sizeof webp_l, 800, 600, "a WebP, lossless" },
			{ webp_v, sizeof webp_v, 12000, 100, "a WebP, lossy, too wide" },
		};
		size_t k;

		for (k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
			f = fopen(p, "wb"); fwrite(kinds[k].b, 1, kinds[k].n, f); fclose(f);
			w = h = 0;
			CHECK(mp4art_image_size(p, &w, &h) && w == kinds[k].w && h == kinds[k].h, "%s: %dx%d", kinds[k].what, w, h);
			CHECK(mp4art_image_fits(p) == (kinds[k].w <= MP4ART_MAX_SIDE && kinds[k].h <= MP4ART_MAX_SIDE), "%s: fits %d",
			      kinds[k].what, (int)mp4art_image_fits(p));
		}
	}
	/* A cover's size is its header's word: one past the longest side is not decoded */
	{
		static const unsigned char HEAD[] = "\x89PNG\r\n\x1a\n\0\0\0\rIHDR";
		const int sides[][3] = { { 4096, 4096, 1 }, { 3000, 3000, 1 }, { 4097, 100, 0 }, { 100, 4097, 0 }, { 12000, 12000, 0 } };
		size_t k;

		for (k = 0; k < sizeof sides / sizeof sides[0]; k++) {
			unsigned char b[24];
			FILE *f = fopen(p, "wb");

			memcpy(b, HEAD, 16);
			b[16] = (unsigned char)(sides[k][0] >> 24); b[17] = (unsigned char)(sides[k][0] >> 16);
			b[18] = (unsigned char)(sides[k][0] >> 8);  b[19] = (unsigned char)sides[k][0];
			b[20] = (unsigned char)(sides[k][1] >> 24); b[21] = (unsigned char)(sides[k][1] >> 16);
			b[22] = (unsigned char)(sides[k][1] >> 8);  b[23] = (unsigned char)sides[k][1];
			if (f) { fwrite(b, 1, sizeof b, f); fclose(f); }
			CHECK(mp4art_image_fits(p) == (sides[k][2] != 0), "a cover of %d by %d: fits %d", sides[k][0], sides[k][1],
			      (int)mp4art_image_fits(p));
		}
	}
	remove(p);
}

/* ---- the run, on stubs -------------------------------------------------- */

/* What the stub network will say, request by request: an HTTP status, 0 for a
 * request that never reached a server, or 200 with `body` (NULL writes a small
 * JPEG). */
typedef struct { int http; const char *body; } answer;
static answer   g_script[16];
static int      g_nscript, g_at, g_http = 200;
static char     g_path[1024], g_urls[16][2400];
static int      g_nurls;
static unsigned g_when[16], g_now;

bool net_get_async(const char *url, const char *path, int timeout_s)
{
	(void)timeout_s;
	if (g_nurls < 16) {
		snprintf(g_urls[g_nurls], sizeof g_urls[0], "%s", url);
		g_when[g_nurls++] = g_now;
	}
	snprintf(g_path, sizeof g_path, "%s", path);
	return true;
}

int net_async_poll(void)
{
	answer a = g_at < g_nscript ? g_script[g_at] : (answer){ 0, NULL };

	g_at++;
	g_http = a.http;
	if (a.http != 200) return -1;
	{
		FILE *f = fopen(g_path, "wb");

		if (a.body) fputs(a.body, f);
		else fwrite("\xFF\xD8\xFF\xD9", 1, 4, f);
		fclose(f);
	}
	return 1;
}

int net_async_http(void) { return g_http; }
void net_async_abort(void) { }

static const char *ONE = "{\"releases\":[{\"score\":100,\"track-count\":3,"
                         "\"release-group\":{\"id\":\"rg-one\"}}]}";

static void run(unsigned step_ms, mp4art_status *st, int *landed, int nl)
{
	int k = 0;

	while (mp4art_step(g_now)) {
		mp4art_status_get(st);
		if (st->landed >= 0 && k < nl) landed[k++] = st->landed;
		g_now += step_ms;
	}
	mp4art_status_get(st);
}

static void the_run(void)
{
	mp4art_job jobs[4];
	mp4art_status st;
	int landed[4] = { -1, -1, -1, -1 }, i;
	char dir[] = "/tmp/mp4art-check.XXXXXX";
	char reply[64];

	printf("a run, on a network of stubs\n");
	if (!mkdtemp(dir)) { perror("mkdtemp"); failures++; return; }
	snprintf(reply, sizeof reply, "%s/reply", dir);
	memset(jobs, 0, sizeof jobs);
	for (i = 0; i < 4; i++) {
		snprintf(jobs[i].artist, sizeof jobs[i].artist, "Artist %d", i);
		snprintf(jobs[i].album, sizeof jobs[i].album, "Album %d", i);
		snprintf(jobs[i].base, sizeof jobs[i].base, "%s/a%d/.media/Album %d", dir, i, i);
		jobs[i].tracks = 3;
		jobs[i].id = 10 + i;
		{
			char p[1100];

			snprintf(p, sizeof p, "%s/a%d", dir, i);
			mkdir(p, 0755);
		}
	}

	/* Found; busy then found; found with no front cover; nothing matched. */
	g_nscript = 0;
	g_script[g_nscript++] = (answer){ 200, ONE };
	g_script[g_nscript++] = (answer){ 200, NULL };
	g_script[g_nscript++] = (answer){ 503, NULL };
	g_script[g_nscript++] = (answer){ 200, ONE };
	g_script[g_nscript++] = (answer){ 200, NULL };
	g_script[g_nscript++] = (answer){ 200, ONE };
	g_script[g_nscript++] = (answer){ 404, NULL };
	g_script[g_nscript++] = (answer){ 200, "{\"releases\":[]}" };
	g_at = g_nurls = 0;
	g_now = 5000;

	CHECK(mp4art_begin(jobs, 4, reply), "a run starts");
	run(50, &st, landed, 4);
	CHECK(st.found == 2 && st.missing == 2 && st.failed == 0,
	      "two found, two missing: %d found, %d missing, %d failed",
	      st.found, st.missing, st.failed);
	CHECK(landed[0] == 10 && landed[1] == 11 && landed[2] == -1,
	      "each cover reported as it lands: %d %d %d", landed[0], landed[1], landed[2]);
	/* Five searches - one asked twice, after the busy reply - and three covers:
	 * the last album matched nothing, so it never asks for one. */
	CHECK(g_nurls == 8, "eight requests, the busy search asked twice: %d", g_nurls);
	for (i = 1; i < g_nurls; i++)
		if (strstr(g_urls[i], "musicbrainz.org"))
			for (int k = i - 1; k >= 0; k--)
				if (strstr(g_urls[k], "musicbrainz.org")) {
					CHECK(g_when[i] - g_when[k] >= 1100,
					      "MusicBrainz is asked no more than once a second: %u ms",
					      g_when[i] - g_when[k]);
					break;
				}
	CHECK(strstr(g_urls[1], "coverartarchive.org/release-group/rg-one/front-500") != NULL,
	      "the cover is the release group's front, at 500: %s", g_urls[1]);
	{
		char p[1100];

		snprintf(p, sizeof p, "%s/a0/.media/Album 0.jpg", dir);
		CHECK(access(p, F_OK) == 0,
		      "written into a .media folder that did not exist before: %s", p);
	}

	/* A miss, and the next way of asking finds it: two searches a second
	 * apart, then the cover. */
	{
		mp4art_job one = jobs[0];

		snprintf(one.artist, sizeof one.artist, "Son Little");
		snprintf(one.album, sizeof one.album, "Son Little (Deluxe Edition)");
		g_nscript = 0;
		g_script[g_nscript++] = (answer){ 200, "{\"releases\":[]}" };
		g_script[g_nscript++] = (answer){ 200, ONE };
		g_script[g_nscript++] = (answer){ 200, NULL };
		g_at = g_nurls = 0;
		mp4art_begin(&one, 1, reply);
		run(50, &st, landed, 0);
		CHECK(st.found == 1 && st.missing == 0 && g_nurls == 3,
		      "found on the second search: %d found, %d requests", st.found, g_nurls);
		CHECK(g_nurls == 3 && strstr(g_urls[0], "Deluxe") && !strstr(g_urls[1], "Deluxe") &&
		      g_when[1] - g_when[0] >= 1100,
		      "the edition dropped, a second after the first: %s", g_urls[1]);
	}

	/* Three failures in a row is a network that has gone. */
	g_nscript = 0;
	for (i = 0; i < 4; i++) g_script[g_nscript++] = (answer){ 0, NULL };
	g_at = g_nurls = 0;
	mp4art_begin(jobs, 4, reply);
	run(50, &st, landed, 0);
	CHECK(st.failed == 3 && st.problem[0], "stops after three failures: %d, \"%s\"",
	      st.failed, st.problem);

	{
		char cmd[128];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
		if (system(cmd) != 0) { }
	}
}

int main(void)
{
	printf("mp4art: album covers from MusicBrainz and the Cover Art Archive\n");
	the_rule();
	the_url();
	the_tries();
	the_sizes();
	the_run();
	if (failures) {
		printf("\n%d failure%s\n", failures, failures == 1 ? "" : "s");
		return 1;
	}
	printf("ok\n");
	return 0;
}
