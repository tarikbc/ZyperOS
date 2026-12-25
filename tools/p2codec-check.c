/* SPDX-License-Identifier: GPL-3.0-only */
/* src/p2d/codec.c: every frame survives the round trip, the flags say what the
 * page needs, and the encode time on this machine. Writes the fixtures the
 * page's decoder test reads (build-native/p2codec-fixture.bin and .rgba), and
 * the same for the frames with moves (p2codec-moves-fixture.bin and .rgba):
 * a picture of two layers that scroll, then one of thousands of colors, then
 * the first again. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/p2d/codec.h"

#define W 256
#define H 240
#define NFRAMES 100
#define NCOLORS 40
#define CAP 70000

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint32_t color(unsigned i)
{
	return ((i * 37u + 20u) & 0xFF) << 16 | ((i * 91u + 5u) & 0xFF) << 8 | ((i * 53u + 11u) & 0xFF);
}

/* Frame f (1..): a background of 39 colors in tiles, a 24x24 box of the 40th
 * moving two pixels a frame. Deterministic. */
static void make_frame(uint32_t *px, unsigned f)
{
	unsigned bx = (f * 2) % (W - 24), by = 40 + (f % 7) * 4;
	for (unsigned y = 0; y < H; y++)
		for (unsigned x = 0; x < W; x++) {
			unsigned c = ((x / 8) + (y / 8) * 3) % (NCOLORS - 1);
			if (x >= bx && x < bx + 24 && y >= by && y < by + 24) c = NCOLORS - 1;
			px[y * W + x] = color(c);
		}
}

static void to_rgba(const uint32_t *px, uint8_t *o, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		o[i * 4] = px[i] >> 16; o[i * 4 + 1] = px[i] >> 8; o[i * 4 + 2] = px[i]; o[i * 4 + 3] = 255;
	}
}

static uint32_t src[W * H], dst[W * H];
static uint8_t msg[NFRAMES][CAP];
static long mlen[NFRAMES];

static void colors_are_distinct(void)
{
	for (unsigned i = 0; i < NCOLORS; i++)
		for (unsigned j = i + 1; j < NCOLORS; j++) CHECK(color(i) != color(j));
}

static void round_trip_100_frames(const char *dir)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	char path[512];
	snprintf(path, sizeof path, "%s/p2codec-fixture.bin", dir);
	FILE *fb = fopen(path, "wb");
	snprintf(path, sizeof path, "%s/p2codec-fixture.rgba", dir);
	FILE *fr = fopen(path, "wb");
	CHECK(fb && fr);
	static uint8_t rgba[W * H * 4];
	for (unsigned f = 1; f <= NFRAMES; f++) {
		make_frame(src, f);
		long n = p2c_encode(e, (const uint8_t *)src, W, H, f, msg[f - 1], CAP);
		CHECK(n > 0);
		if (n <= 0) break;
		mlen[f - 1] = n;
		unsigned w = 0, h = 0;
		memset(dst, 0, sizeof dst);
		long r = p2c_decode(d, msg[f - 1], (size_t)n, (uint8_t *)dst, &w, &h);
		CHECK(r == (long)f);
		CHECK(w == W && h == H);
		CHECK(memcmp(src, dst, sizeof src) == 0);
		if (fb && fr) {
			uint8_t le[4] = { n, n >> 8, n >> 16, n >> 24 };
			fwrite(le, 1, 4, fb);
			fwrite(msg[f - 1], 1, (size_t)n, fb);
			to_rgba(src, rgba, W * H);
			fwrite(rgba, 1, sizeof rgba, fr);
		}
	}
	if (fb) fclose(fb);
	if (fr) fclose(fr);
	if (getenv("P2CODEC_SIZES"))
		printf("p2codec: first key %ld bytes, delta %ld bytes, flags %d %d\n",
		       mlen[0], mlen[50], msg[0][1], msg[50][1]);
	p2c_dec_free(d);
	p2c_free(e);
}

static void first_is_key_with_palette(void)
{
	CHECK(mlen[0] > 0 && msg[0][0] == 'F' && msg[0][1] == 3);
	CHECK(msg[1][1] == 0);
}

static void still_frame_is_small(void)
{
	p2c_enc *e = p2c_new();
	static uint8_t a[CAP], b[CAP];
	make_frame(src, 1);
	long n1 = p2c_encode(e, (const uint8_t *)src, W, H, 1, a, CAP);
	long n2 = p2c_encode(e, (const uint8_t *)src, W, H, 2, b, CAP);
	CHECK(n1 > 0 && n2 > 0 && n2 < 200);
	CHECK(b[1] == 0);
	if (getenv("P2CODEC_SIZES")) printf("p2codec: still frame %ld bytes\n", n2);
	p2c_free(e);
}

static void new_color_sends_palette(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	static uint8_t a[CAP];
	unsigned w, h;
	make_frame(src, 1);
	long n1 = p2c_encode(e, (const uint8_t *)src, W, H, 1, a, CAP);
	CHECK(n1 > 0 && p2c_decode(d, a, (size_t)n1, (uint8_t *)dst, &w, &h) == 1);
	long n2 = p2c_encode(e, (const uint8_t *)src, W, H, 2, a, CAP);
	CHECK(n2 > 0 && p2c_decode(d, a, (size_t)n2, (uint8_t *)dst, &w, &h) == 2);
	src[100 * W + 100] = color(NCOLORS);
	long n = p2c_encode(e, (const uint8_t *)src, W, H, 3, a, CAP);
	CHECK(n > 0 && (a[1] & 3) == 3);
	memset(dst, 0, sizeof dst);
	CHECK(p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == 3);
	CHECK(memcmp(src, dst, sizeof src) == 0);
	p2c_dec_free(d);
	p2c_free(e);
}

static void too_many_colors(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	static uint8_t a[CAP];
	unsigned w, h;
	make_frame(src, 1);
	long n = p2c_encode(e, (const uint8_t *)src, W, H, 1, a, CAP);
	CHECK(n > 0 && p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == 1);
	for (unsigned i = 0; i < W * H; i++) src[i] = 0x100000u + (i % 300);
	CHECK(p2c_encode(e, (const uint8_t *)src, W, H, 2, a, CAP) == -1);
	/* A cap too small is a failure too; the next frame still decodes. */
	make_frame(src, 3);
	CHECK(p2c_encode(e, (const uint8_t *)src, W, H, 3, a, 20) == -1);
	make_frame(src, 4);
	n = p2c_encode(e, (const uint8_t *)src, W, H, 4, a, CAP);
	CHECK(n > 0);
	memset(dst, 0, sizeof dst);
	CHECK(p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == 4);
	CHECK(memcmp(src, dst, sizeof src) == 0);
	p2c_dec_free(d);
	p2c_free(e);
}

static void full_palette_history_restarts(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	static uint8_t a[CAP];
	unsigned w, h;
	for (unsigned f = 1; f <= 2; f++) {
		for (unsigned i = 0; i < W * H; i++) src[i] = 0x200000u + (f - 1) * 0x1000u + (i % 200);
		long n = p2c_encode(e, (const uint8_t *)src, W, H, f, a, CAP);
		CHECK(n > 0 && (a[1] & 3) == 3);
		memset(dst, 0, sizeof dst);
		CHECK(n > 0 && p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == (long)f);
		CHECK(memcmp(src, dst, sizeof src) == 0);
	}
	p2c_dec_free(d);
	p2c_free(e);
}

static void size_change_is_key(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	static uint8_t a[CAP];
	unsigned w, h;
	make_frame(src, 1);
	long n = p2c_encode(e, (const uint8_t *)src, W, H, 1, a, CAP);
	CHECK(n > 0 && p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == 1);
	n = p2c_encode(e, (const uint8_t *)src, W, 224, 2, a, CAP);
	CHECK(n > 0 && (a[1] & 1));
	memset(dst, 0, sizeof dst);
	CHECK(p2c_decode(d, a, (size_t)n, (uint8_t *)dst, &w, &h) == 2);
	CHECK(w == W && h == 224 && memcmp(src, dst, (size_t)W * 224 * 4) == 0);
	p2c_dec_free(d);
	p2c_free(e);
}

static void periodic_key_and_bad_messages(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	static uint8_t a[CAP];
	unsigned w, h;
	make_frame(src, 1);
	for (unsigned f = 0; f < 125; f++) {
		long n = p2c_encode(e, (const uint8_t *)src, W, H, f, a, CAP);
		CHECK(n > 0);
		CHECK(((a[1] & 1) != 0) == (f == 0 || f == 120));
	}
	/* A delta before any key, a short header, a bad 'F', a wrong length. */
	CHECK(p2c_decode(d, a, 5, (uint8_t *)dst, &w, &h) == -1);
	CHECK(p2c_decode(d, msg[1], (size_t)mlen[1], (uint8_t *)dst, &w, &h) == -1);
	CHECK(p2c_decode(d, msg[0], 4, (uint8_t *)dst, &w, &h) == -1);
	CHECK(p2c_decode(d, msg[0], (size_t)mlen[0] - 3, (uint8_t *)dst, &w, &h) == -1);
	uint8_t bad[CAP];
	memcpy(bad, msg[0], (size_t)mlen[0]);
	bad[0] = 'X';
	CHECK(p2c_decode(d, bad, (size_t)mlen[0], (uint8_t *)dst, &w, &h) == -1);
	p2c_dec_free(d);
	p2c_free(e);
}

/* ---- frames with moves --------------------------------------------------- */

#define SW 256
#define SH 224
#define MCAP 600000
#define MFRAMES 200

/* A color a 5-6-5 pixel holds exactly, so a WIDE frame comes back to the pixel */
static uint32_t exact(unsigned v)
{
	uint32_t r = v >> 11 & 31u, g = v >> 5 & 63u, b = v & 31u;

	return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

static unsigned tile(unsigned x, unsigned y)
{
	return ((x / 8) * 7u + (y / 8) * 13u + (x / 8) * (y / 8)) % 60u;
}

/* Frame f of a game with two layers: the far one (the top 96 rows) goes left
 * a pixel a frame, the near one three, and a box of its own color crosses
 * the picture. From `rich` on every pixel of the far layer is its own color:
 * thousands in a frame. */
static void scroll_frame(uint32_t *px, unsigned f, int rich)
{
	unsigned bx = (f * 5) % (SW - 20), by = 120 + (f % 5) * 6;

	for (unsigned y = 0; y < SH; y++)
		for (unsigned x = 0; x < SW; x++) {
			unsigned sx = x + f * (y < 96 ? 1 : 3);
			uint32_t c = exact(1000u + tile(sx, y) * 997u);

			if (rich && y < 96) c = exact((sx * 31u + y * 517u) & 0xFFFFu);
			if (x >= bx && x < bx + 20 && y >= by && y < by + 20) c = exact(0xF81Fu);
			px[y * SW + x] = c;
		}
}

static uint32_t msrc[512 * 448], mdst[512 * 448], mwant[512 * 448];
static uint8_t mmsg[MCAP];

/* 200 frames: 60 of the two layers, 40 with thousands of colors, 100 of the
 * two layers again, each back to the pixel; what the flags say on the way;
 * and a scrolled frame far smaller than a whole one. The fixture has every
 * message, and the picture of every eighth frame (a count before each). */
static void moves_round_trip(const char *dir)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	char path[512];
	static uint8_t rgba[SW * SH * 4];
	long keylen = 0, delta = 0, widekey = 0, widedelta = 0;
	unsigned keys = 0, back = 0;

	snprintf(path, sizeof path, "%s/p2codec-moves-fixture.bin", dir);
	FILE *fb = fopen(path, "wb");
	snprintf(path, sizeof path, "%s/p2codec-moves-fixture.rgba", dir);
	FILE *fr = fopen(path, "wb");
	CHECK(fb && fr);
	p2c_moves(e);
	for (unsigned f = 1; f <= MFRAMES; f++) {
		int rich = f > 60 && f <= 100;
		unsigned w = 0, h = 0;

		scroll_frame(msrc, f, rich);
		long n = p2c_encode(e, (const uint8_t *)msrc, SW, SH, f, mmsg, MCAP);
		CHECK(n > 0);
		if (n <= 0) break;
		unsigned fl = mmsg[1];
		/* A key frame or a frame with moves, never both and never neither */
		CHECK(((fl & P2C_KEY) != 0) != ((fl & P2C_MOVES) != 0));
		CHECK(((fl & P2C_WIDE) != 0) == (rich || (f > 100 && !back)) || (f > 100 && (fl & P2C_KEY)));
		CHECK(!((fl & P2C_WIDE) && (fl & P2C_PAL)));
		if (f == 1) { CHECK(fl == (P2C_KEY | P2C_PAL)); keylen = n; }
		if (f == 30) { CHECK(fl == P2C_MOVES); delta = n; }
		if (f == 61) { CHECK(fl == (P2C_KEY | P2C_WIDE)); widekey = n; }
		if (f == 90) { CHECK(fl == (P2C_MOVES | P2C_WIDE)); widedelta = n; }
		/* Back to the palette at a key frame's turn, once a frame fits one */
		if (f > 100 && (fl & P2C_KEY) && !(fl & P2C_WIDE) && !back) { CHECK(fl == (P2C_KEY | P2C_PAL)); back = f; }
		keys += (fl & P2C_KEY) != 0;
		memset(mdst, 0, (size_t)SW * SH * 4);
		CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == (long)f);
		CHECK(w == SW && h == SH);
		CHECK(memcmp(msrc, mdst, (size_t)SW * SH * 4) == 0);
		if (fb && fr) {
			uint8_t le[4] = { n, n >> 8, n >> 16, n >> 24 };

			fwrite(le, 1, 4, fb);
			fwrite(mmsg, 1, (size_t)n, fb);
			if (f % 8 == 0) {
				uint8_t num[4] = { f, f >> 8, 0, 0 };

				fwrite(num, 1, 4, fr);
				to_rgba(msrc, rgba, SW * SH);
				fwrite(rgba, 1, sizeof rgba, fr);
			}
		}
	}
	if (fb) fclose(fb);
	if (fr) fclose(fr);
	/* The first, the change to WIDE, the palette again, and one or two by the 120 */
	CHECK(keys >= 3 && keys <= 5);
	CHECK(back > 100 && back <= 100 + 121);
	/* Two layers that scroll and a box: the new edges and the box, not the picture */
	CHECK(delta > 0 && delta * 3 < keylen);
	CHECK(widedelta > 0 && widedelta * 3 < widekey);
	if (getenv("P2CODEC_SIZES"))
		printf("p2codec: moves: key %ld, scrolled %ld, wide key %ld, wide scrolled %ld bytes\n", keylen, delta, widekey, widedelta);
	p2c_dec_free(d);
	p2c_free(e);
}

/* A still frame is small, and a color that is only new goes with its palette
 * in a frame with moves, not in a key frame */
static void moves_still_and_new_color(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	unsigned w, h;

	p2c_moves(e);
	scroll_frame(msrc, 1, 0);
	long n = p2c_encode(e, (const uint8_t *)msrc, SW, SH, 1, mmsg, MCAP);
	CHECK(n > 0 && p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == 1);
	n = p2c_encode(e, (const uint8_t *)msrc, SW, SH, 2, mmsg, MCAP);
	CHECK(n > 0 && n < 300 && mmsg[1] == P2C_MOVES);
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == 2);
	msrc[50 * SW + 50] = exact(0x07E0u);
	n = p2c_encode(e, (const uint8_t *)msrc, SW, SH, 3, mmsg, MCAP);
	CHECK(n > 0 && mmsg[1] == (P2C_MOVES | P2C_PAL));
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == 3);
	CHECK(memcmp(msrc, mdst, (size_t)SW * SH * 4) == 0);
	p2c_dec_free(d);
	p2c_free(e);
}

/* A frame 512 wide goes at half its width, each pair's mean; one 448 high
 * at every second row; one of 320 by 224 as it is */
static void moves_halves(void)
{
	static const unsigned sizes[][4] = { { 512, 224, 256, 224 }, { 512, 448, 256, 224 }, { 256, 448, 256, 224 },
	                                     { 320, 224, 320, 224 }, { 256, 239, 256, 239 } };

	for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
		unsigned sw = sizes[k][0], sh = sizes[k][1], ww = sizes[k][2], wh = sizes[k][3], w = 0, h = 0;
		p2c_enc *e = p2c_new();
		p2c_dec *d = p2c_dec_new();

		p2c_moves(e);
		for (unsigned f = 1; f <= 3; f++) {
			for (unsigned y = 0; y < sh; y++)
				for (unsigned x = 0; x < sw; x++)
					msrc[y * sw + x] = exact(((x + f * 2) / 4 * 2113u + y / 2 * 89u) & 0xFFFFu);
			for (unsigned y = 0; y < wh; y++)
				for (unsigned x = 0; x < ww; x++) {
					const uint32_t *row = msrc + (size_t)(wh == sh ? y : y * 2) * sw;
					uint32_t a = row[ww == sw ? x : x * 2], b = row[ww == sw ? x : x * 2 + 1];
					uint32_t r = ((a >> 19 & 31u) + (b >> 19 & 31u)) >> 1, g = ((a >> 10 & 63u) + (b >> 10 & 63u)) >> 1;
					uint32_t bl = ((a >> 3 & 31u) + (b >> 3 & 31u)) >> 1;

					mwant[y * ww + x] = exact(r << 11 | g << 5 | bl);
				}
			long n = p2c_encode(e, (const uint8_t *)msrc, sw, sh, f, mmsg, MCAP);
			CHECK(n > 0);
			CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == (long)f);
			CHECK(w == ww && h == wh);
			CHECK(memcmp(mwant, mdst, (size_t)ww * wh * 4) == 0);
		}
		p2c_dec_free(d);
		p2c_free(e);
	}
}

/* One encoder and one decoder through frames of other shapes: fewer pixels
 * but wider, or with more blocks, than the frame before (the table's length
 * and the sums go by the width and the height) */
static void moves_shapes(void)
{
	static const unsigned sizes[][2] = { { 256, 224 }, { 479, 100 }, { 64, 64 }, { 470, 8 }, { 16, 390 }, { 256, 224 }, { 1, 1 } };
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	unsigned f = 0;

	p2c_moves(e);
	for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
		unsigned sw = sizes[k][0], sh = sizes[k][1], w = 0, h = 0;

		for (int rich = 0; rich < 2; rich++)
			for (unsigned i = 0; i < 3; i++) {
				f++;
				for (unsigned y = 0; y < sh; y++)
					for (unsigned x = 0; x < sw; x++)
						msrc[y * sw + x] = exact(rich ? ((x + f) * 71u + y * 331u) & 0xFFFFu : 500u + tile(x + f * 2, y) * 97u);
				long n = p2c_encode(e, (const uint8_t *)msrc, sw, sh, f, mmsg, MCAP);
				CHECK(n > 0);
				CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == (long)f);
				CHECK(w == sw && h == sh);
				CHECK(memcmp(msrc, mdst, (size_t)sw * sh * 4) == 0);
			}
	}
	p2c_dec_free(d);
	p2c_free(e);
}

/* The frames with moves are packed by the codec itself (runs, and codes made
 * from the frame's own counts), so every kind of bytes has to come back to
 * the pixel through zlib's inflate: noise, which is never longer than its
 * pixels and a few bytes; one color; runs of every length around a match's
 * longest; counts that would make codes longer than deflate allows; and a
 * few hundred frames of boxes, noise and scrolls at sizes with cut blocks,
 * where some rows change and some do not. */
static uint32_t pk_seed = 12345;

static uint32_t pk_rnd(void)
{
	pk_seed = pk_seed * 1664525u + 1013904223u;
	return pk_seed >> 8;
}

/* msrc through e and d as frame f: the message's length, 0 when it failed */
static long pk_frame(p2c_enc *e, p2c_dec *d, unsigned sw, unsigned sh, unsigned f)
{
	unsigned w = 0, h = 0;
	long n = p2c_encode(e, (const uint8_t *)msrc, sw, sh, f, mmsg, MCAP);

	CHECK(n > 0);
	if (n <= 0) return 0;
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == (long)f);
	CHECK(w == sw && h == sh);
	CHECK(memcmp(msrc, mdst, (size_t)sw * sh * 4) == 0);
	return n;
}

static void moves_packing(void)
{
	p2c_enc *e = p2c_new();
	p2c_dec *d = p2c_dec_new();
	unsigned f = 0;
	long n;

	p2c_moves(e);
	/* Noise, as a key frame and as a delta: no packing helps, and it is
	 * sent as it is */
	for (int k = 0; k < 2; k++) {
		for (unsigned i = 0; i < SW * SH; i++) msrc[i] = exact(pk_rnd() & 0xFFFFu);
		n = pk_frame(e, d, SW, SH, ++f);
		/* the head, two blocks' five bytes each, and a delta's table */
		CHECK(n <= (long)(P2C_HEAD + SW * SH * 2 + 10 + (k ? 7 + SW / 16 * (SH / 16) : 0)));
		CHECK((mmsg[1] & P2C_WIDE) && ((mmsg[1] & P2C_KEY) != 0) == (k == 0));
	}
	/* One color: a key frame, the same again, and one pixel of it */
	p2c_reset(e);
	for (unsigned i = 0; i < SW * SH; i++) msrc[i] = exact(0x1234u);
	n = pk_frame(e, d, SW, SH, ++f);
	CHECK(n < 200 && (mmsg[1] & P2C_KEY));
	n = pk_frame(e, d, SW, SH, ++f);
	CHECK(n < 100 && mmsg[1] == P2C_MOVES);
	msrc[SW * SH - 1] = exact(0x4321u);
	n = pk_frame(e, d, SW, SH, ++f);
	CHECK(n < 200 && mmsg[1] == (P2C_MOVES | P2C_PAL));
	/* The same picture after that one: the bytes kept from the first such
	 * frame are right for this one too */
	for (int k = 0; k < 3; k++) {
		n = pk_frame(e, d, SW, SH, ++f);
		CHECK(n < 100 && mmsg[1] == P2C_MOVES);
	}
	p2c_dec_free(d);
	p2c_free(e);

	/* Runs of 1 to 600 pixels of two colors, then the same a pixel on: a
	 * match is 258 bytes at most, and a run goes on past it */
	e = p2c_new();
	d = p2c_dec_new();
	p2c_moves(e);
	for (unsigned shift = 0; shift < 3; shift++) {
		unsigned run = 1, left = 1 + shift, c = 0;

		for (unsigned i = 0; i < 479 * 390; i++) {
			if (!left) { run = run % 600 + 1; left = run; c ^= 1; }
			msrc[i] = exact(c ? 0xFFFFu : 0x0010u);
			left--;
		}
		pk_frame(e, d, 479, 390, shift + 1);
	}
	p2c_dec_free(d);
	p2c_free(e);

	/* 24 colors that are there 1, 1, 2, 3, 5 ... 46368 times, never three
	 * in a row (so each is a byte of its own, not a run): the code such
	 * counts make is 23 bits deep, and deflate takes 15 */
	e = p2c_new();
	d = p2c_dec_new();
	p2c_moves(e);
	{
		unsigned left[26], a = 1, b = 1, last = 99, twice = 0, total = 400 * 399;

		for (unsigned k = 0; k < 24; k++) { left[k] = a; total -= a; unsigned t = a + b; a = b; b = t; }
		left[24] = total / 2;
		left[25] = total - total / 2;
		for (unsigned i = 0; i < 400 * 399; i++) {
			unsigned pick = 99;

			for (unsigned k = 0; k < 26; k++)
				if (left[k] && !(k == last && twice) && (pick == 99 || left[k] > left[pick])) pick = k;
			CHECK(pick != 99);
			if (pick == 99) break;
			twice = pick == last;
			last = pick;
			left[pick]--;
			msrc[i] = exact(40u + pick * 1021u);
		}
		n = pk_frame(e, d, 400, 399, 1);
		CHECK((mmsg[1] & P2C_KEY) && !(mmsg[1] & P2C_WIDE));
	}
	p2c_dec_free(d);
	p2c_free(e);

	/* Boxes, noise and scrolls, 80 frames at each size: a size of whole
	 * blocks, two with cut ones, one of a single block */
	{
		static const unsigned sizes[][2] = { { 256, 224 }, { 300, 200 }, { 17, 9 }, { 16, 16 } };

		for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
			unsigned sw = sizes[k][0], sh = sizes[k][1];

			e = p2c_new();
			d = p2c_dec_new();
			p2c_moves(e);
			for (unsigned i = 0; i < sw * sh; i++) msrc[i] = exact(7u);
			for (f = 1; f <= 80; f++) {
				unsigned what = pk_rnd() % 8, x0 = pk_rnd() % sw, y0 = pk_rnd() % sh;
				unsigned x1 = x0 + 1 + pk_rnd() % (sw - x0), y1 = y0 + 1 + pk_rnd() % (sh - y0);

				if (what < 3) {
					/* a box of one color, of a few */
					uint32_t c = exact(100u + pk_rnd() % 12 * 4111u);

					for (unsigned y = y0; y < y1; y++)
						for (unsigned x = x0; x < x1; x++) msrc[y * sw + x] = c;
				} else if (what == 3) {
					/* a box of noise: more colors than a palette holds, in time */
					for (unsigned y = y0; y < y1; y++)
						for (unsigned x = x0; x < x1; x++) msrc[y * sw + x] = exact(pk_rnd() & 0xFFFFu);
				} else if (what < 6) {
					/* the picture goes left and up, as a game scrolls it */
					unsigned dx = pk_rnd() % 9, dy = pk_rnd() % 4;

					for (unsigned y = 0; y < sh; y++)
						for (unsigned x = 0; x < sw; x++)
							mwant[y * sw + x] = msrc[(y + dy) % sh * sw + (x + dx) % sw];
					memcpy(msrc, mwant, (size_t)sw * sh * 4);
				}	/* else the same picture again */
				if (f == 40) for (unsigned i = 0; i < sw * sh; i++) msrc[i] = exact(i % 5 * 33u);
				if (!pk_frame(e, d, sw, sh, f)) break;
			}
			p2c_dec_free(d);
			p2c_free(e);
		}
	}
}

/* An NES's encoder never writes the new flags, with any picture; and the
 * decoder refuses a message whose flags do not go together */
static void moves_flags(void)
{
	p2c_enc *e = p2c_new(), *m = p2c_new();
	p2c_dec *d = p2c_dec_new();
	unsigned w, h;

	for (unsigned f = 1; f <= 130; f++) {
		scroll_frame(msrc, f, 0);
		long n = p2c_encode(e, (const uint8_t *)msrc, SW, SH, f, mmsg, MCAP);
		CHECK(n > 0 && !(mmsg[1] & (P2C_WIDE | P2C_MOVES)));
	}
	scroll_frame(msrc, 1, 1);
	CHECK(p2c_encode(e, (const uint8_t *)msrc, SW, SH, 131, mmsg, MCAP) == -1);

	p2c_moves(m);
	scroll_frame(msrc, 1, 0);
	long n = p2c_encode(m, (const uint8_t *)msrc, SW, SH, 1, mmsg, MCAP);
	CHECK(n > 0 && p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == 1);
	scroll_frame(msrc, 2, 0);
	n = p2c_encode(m, (const uint8_t *)msrc, SW, SH, 2, mmsg, MCAP);
	CHECK(n > 0 && mmsg[1] == P2C_MOVES);
	mmsg[1] = P2C_MOVES | P2C_KEY;
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == -1);
	mmsg[1] = P2C_MOVES | P2C_WIDE;          /* after a frame that was not WIDE */
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == -1);
	mmsg[1] = P2C_MOVES | 16;
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == -1);
	mmsg[1] = 0;                             /* its table read as pixels: the wrong length */
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == -1);
	mmsg[1] = P2C_MOVES;
	CHECK(p2c_decode(d, mmsg, (size_t)n, (uint8_t *)mdst, &w, &h) == 2);
	CHECK(memcmp(msrc, mdst, (size_t)SW * SH * 4) == 0);
	p2c_dec_free(d);
	p2c_free(e);
	p2c_free(m);
}

static void encode_time(void)
{
	p2c_enc *e = p2c_new();
	static uint8_t a[CAP];
	static uint32_t frames[NFRAMES][W * H];
	for (unsigned f = 0; f < NFRAMES; f++) make_frame(frames[f], f + 1);
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (unsigned f = 0; f < NFRAMES; f++)
		CHECK(p2c_encode(e, (const uint8_t *)frames[f], W, H, f + 1, a, CAP) > 0);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	double ms = ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / NFRAMES;
	p2c_free(e);

	/* and the frames with moves: the two layers, then thousands of colors */
	static uint32_t scrolled[NFRAMES][SW * SH];
	double mms[2];
	for (int rich = 0; rich < 2; rich++) {
		e = p2c_new();
		p2c_moves(e);
		for (unsigned f = 0; f < NFRAMES; f++) scroll_frame(scrolled[f], f + 1, rich);
		clock_gettime(CLOCK_MONOTONIC, &t0);
		for (unsigned f = 0; f < NFRAMES; f++)
			CHECK(p2c_encode(e, (const uint8_t *)scrolled[f], SW, SH, f + 1, mmsg, MCAP) > 0);
		clock_gettime(CLOCK_MONOTONIC, &t1);
		mms[rich] = ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / NFRAMES;
		p2c_free(e);
	}
	printf("p2codec: %.2f ms a frame; with moves %.2f, and %.2f with thousands of colors\n", ms, mms[0], mms[1]);
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "build-native";
	colors_are_distinct();
	round_trip_100_frames(dir);
	first_is_key_with_palette();
	still_frame_is_small();
	new_color_sends_palette();
	too_many_colors();
	full_palette_history_restarts();
	size_change_is_key();
	periodic_key_and_bad_messages();
	moves_round_trip(dir);
	moves_still_and_new_color();
	moves_halves();
	moves_shapes();
	moves_packing();
	moves_flags();
	encode_time();
	if (fails) { printf("p2codec: %d FAILED\n", fails); return 1; }
	printf("p2codec: ok\n");
	return 0;
}
