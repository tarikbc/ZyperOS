/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame codec. See codec.h for the message. The encoder runs 60 times a
 * second next to the game, so a pixel maps to its palette index through the
 * last color seen and a small hash table, and nothing is allocated per frame
 * once the size is known. */
#include "codec.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define KEY_EVERY 120
#define HASH_BITS 10
#define HASH_SIZE (1u << HASH_BITS)
#define MAX_PIXELS (4096u * 4096u)

struct p2c_enc {
	z_stream z;
	uint8_t *cur, *prev, *diff;
	size_t cap;			/* bytes in each of the three buffers */
	unsigned w, h;			/* size of prev; 0 when none */
	uint32_t pal[256];
	unsigned npal;
	uint32_t hkey[HASH_SIZE];
	int16_t hidx[HASH_SIZE];	/* -1 empty */
	unsigned since_key;
	int need_key;
	/* Frames with moves (p2c_moves) */
	int moves;
	int wide;			/* the last frame's pixels were 5-6-5 */
	uint16_t *cur16, *prev16, *diff16;
	uint8_t *pack;			/* what deflate reads: the table, then the pixels */
	uint32_t *half;			/* a wide or a tall frame at half */
	uint32_t *sums;			/* each row's and each column's sum, this frame's and the last's */
	unsigned bw, bh;		/* the size those are for: 0 when none */
};

static void clear_palette(p2c_enc *e)
{
	e->npal = 0;
	for (unsigned i = 0; i < HASH_SIZE; i++) e->hidx[i] = -1;
}

void p2c_reset(p2c_enc *e)
{
	clear_palette(e);
	e->w = e->h = 0;
	e->need_key = 1;
	e->wide = 0;
}

void p2c_moves(p2c_enc *e)
{
	if (e) e->moves = 1;
}

p2c_enc *p2c_new(void)
{
	p2c_enc *e = calloc(1, sizeof *e);
	if (!e) return NULL;
	if (deflateInit2(&e->z, 1, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
		free(e);
		return NULL;
	}
	p2c_reset(e);
	return e;
}

void p2c_free(p2c_enc *e)
{
	if (!e) return;
	deflateEnd(&e->z);
	free(e->cur);
	free(e->prev);
	free(e->diff);
	free(e->cur16);
	free(e->prev16);
	free(e->diff16);
	free(e->pack);
	free(e->half);
	free(e->sums);
	free(e);
}

/* The index of color c, adding it when new; -1 when the palette is full. */
static int lookup(p2c_enc *e, uint32_t c)
{
	unsigned s = (c * 2654435761u) >> (32 - HASH_BITS);
	while (e->hidx[s] >= 0) {
		if (e->hkey[s] == c) return e->hidx[s];
		s = (s + 1) & (HASH_SIZE - 1);
	}
	if (e->npal >= 256) return -1;
	e->hkey[s] = c;
	e->hidx[s] = (int16_t)e->npal;
	e->pal[e->npal] = c;
	return (int)e->npal++;
}

/* Map a frame to indices in e->cur; -1 when the palette overflows. */
static int map_frame(p2c_enc *e, const uint8_t *xrgb, size_t n)
{
	uint32_t last = 0;
	int lastidx = -1;
	for (size_t i = 0; i < n; i++) {
		uint32_t c;
		memcpy(&c, xrgb + i * 4, 4);
		c &= 0xFFFFFF;
		if (lastidx < 0 || c != last) {
			lastidx = lookup(e, c);
			if (lastidx < 0) return -1;
			last = c;
		}
		e->cur[i] = (uint8_t)lastidx;
	}
	return 0;
}

static long encode_moves(p2c_enc *e, const uint8_t *xrgb, unsigned w, unsigned h,
                         uint32_t frame, uint8_t *out, size_t cap);

long p2c_encode(p2c_enc *e, const uint8_t *xrgb, unsigned w, unsigned h,
                uint32_t frame, uint8_t *out, size_t cap)
{
	size_t n = (size_t)w * h;
	if (!e || w == 0 || h == 0 || w > 0xFFFF || h > 0xFFFF || n > MAX_PIXELS || cap < P2C_HEAD) return -1;
	if (e->moves) return encode_moves(e, xrgb, w, h, frame, out, cap);

	if (n > e->cap) {
		uint8_t *b[3];
		for (int i = 0; i < 3; i++) b[i] = malloc(n);
		if (!b[0] || !b[1] || !b[2]) {
			for (int i = 0; i < 3; i++) free(b[i]);
			p2c_reset(e);
			return -1;
		}
		free(e->cur); free(e->prev); free(e->diff);
		e->cur = b[0]; e->prev = b[1]; e->diff = b[2];
		e->cap = n;
		p2c_reset(e);	/* prev is gone */
	}

	unsigned before = e->npal;
	if (map_frame(e, xrgb, n) < 0) {
		/* Old colors may fill the palette: start a fresh one, once. */
		p2c_reset(e);
		before = 0;
		if (map_frame(e, xrgb, n) < 0) {
			p2c_reset(e);
			return -1;
		}
	}
	int key = e->need_key || e->w != w || e->h != h || e->since_key >= KEY_EVERY || e->npal != before;
	int pal = e->need_key || e->npal != before;

	const uint8_t *src = e->cur;
	if (!key) {
		/* A byte-wise XOR loop; the compiler vectorizes it. */
		for (size_t i = 0; i < n; i++) e->diff[i] = e->cur[i] ^ e->prev[i];
		src = e->diff;
	}

	size_t o = P2C_HEAD;
	size_t palbytes = pal ? 2 + (size_t)e->npal * 3 : 0;
	if (cap < o + palbytes) {
		p2c_reset(e);
		return -1;
	}
	out[0] = 'F';
	out[1] = (uint8_t)((key ? P2C_KEY : 0) | (pal ? P2C_PAL : 0));
	out[2] = (uint8_t)w; out[3] = (uint8_t)(w >> 8);
	out[4] = (uint8_t)h; out[5] = (uint8_t)(h >> 8);
	out[6] = (uint8_t)frame; out[7] = (uint8_t)(frame >> 8);
	out[8] = (uint8_t)(frame >> 16); out[9] = (uint8_t)(frame >> 24);
	if (pal) {
		out[o++] = (uint8_t)e->npal;
		out[o++] = (uint8_t)(e->npal >> 8);
		for (unsigned i = 0; i < e->npal; i++) {
			out[o++] = (uint8_t)(e->pal[i] >> 16);
			out[o++] = (uint8_t)(e->pal[i] >> 8);
			out[o++] = (uint8_t)e->pal[i];
		}
	}

	/* A delta is mostly zeros, which RLE finds and packs far smaller (a still
	 * frame is 76 bytes against 286); a key is shapes, where it does worse. */
	deflateReset(&e->z);
	deflateParams(&e->z, 1, key ? Z_DEFAULT_STRATEGY : Z_RLE);
	e->z.next_in = (Bytef *)src;
	e->z.avail_in = (uInt)n;
	e->z.next_out = out + o;
	e->z.avail_out = (uInt)(cap - o);
	if (deflate(&e->z, Z_FINISH) != Z_STREAM_END) {
		p2c_reset(e);
		return -1;
	}

	uint8_t *t = e->prev; e->prev = e->cur; e->cur = t;
	e->w = w;
	e->h = h;
	e->need_key = 0;
	e->since_key = key ? 1 : e->since_key + 1;
	return (long)(cap - o - e->z.avail_out + o);
}


/* ---- frames with moves --------------------------------------------------- */

/* A game's picture scrolls, and its layers each at their own speed. A plain
 * delta of a scrolled picture is every pixel; against the last frame moved
 * as the game moved it, it is the new edge and the sprites. So: how far the
 * picture went up or down (each row's sum, matched), how far each band of 16
 * rows went sideways (each column's sum, matched), the three moves most
 * bands took, and each 16 x 16 block against the one of those (or none) that
 * leaves it the fewest changed pixels. Sums and counts only, so it costs
 * less than the deflate after it. */
#define BLOCK 16
#define MOVES 4
#define REACH_X 16
#define REACH_Y 8
#define HALF_W 480
#define HALF_H 400

static inline uint16_t to565(uint32_t c)
{
	return (uint16_t)((c >> 8 & 0xF800u) | (c >> 5 & 0x07E0u) | (c >> 3 & 0x001Fu));
}

static inline uint32_t from565(uint16_t v)
{
	uint32_t r = v >> 11 & 31u, g = v >> 5 & 63u, b = v & 31u;

	return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

/* The moved pixel of the last frame, 0 off the picture */
static inline uint16_t moved(const uint16_t *prev, unsigned w, unsigned h, int x, int y)
{
	return x >= 0 && y >= 0 && x < (int)w && y < (int)h ? prev[(size_t)y * w + (unsigned)x] : 0;
}

/* A row of a block, x0 to x1 of row y, against the last frame moved by (dx,
 * dy): the part of it that has a pixel there, as xa to xb, and that pixel's
 * row (NULL when the whole row is off the picture) */
static inline const uint16_t *moved_row(const uint16_t *prev, unsigned w, unsigned h, unsigned x0, unsigned x1,
                                        unsigned y, int dx, int dy, unsigned *xa, unsigned *xb)
{
	int sy = (int)y + dy, a = (int)x0 > -dx ? (int)x0 : -dx, b = (int)x1 < (int)w - dx ? (int)x1 : (int)w - dx;

	if (sy < 0 || sy >= (int)h || a >= b) {
		*xa = *xb = x1;
		return NULL;
	}
	*xa = (unsigned)a;
	*xb = (unsigned)b;
	return prev + (size_t)sy * w + dx;
}

/* 0, 1, -1, 2, -2 ...: no move first, so a tie stays still */
static inline int nth(int t)
{
	return t == 0 ? 0 : (t & 1 ? (t + 1) / 2 : -(t / 2));
}

/* The frame's moves into mx, my (the first is none): how many */
static unsigned find_moves(p2c_enc *e, unsigned w, unsigned h, int *mx, int *my)
{
	uint32_t *rc = e->sums, *rp = rc + h, *cc = rp + h, *cp = cc + w;
	int votes[2 * REACH_X + 1] = { 0 }, dy = 0;
	uint64_t best = UINT64_MAX;
	unsigned n = 1;

	for (unsigned y = 0; y < h; y++) {
		const uint16_t *a = e->cur16 + (size_t)y * w, *b = e->prev16 + (size_t)y * w;
		uint32_t sa = 0, sb = 0;

		for (unsigned x = 0; x < w; x++) { sa += a[x]; sb += b[x]; }
		rc[y] = sa;
		rp[y] = sb;
	}
	for (int t = 0; t <= 2 * REACH_Y; t++) {
		int c = nth(t);
		uint64_t cost = 0;
		unsigned cnt = 0;

		for (unsigned y = 0; y < h; y++) {
			int sy = (int)y + c;

			if (sy < 0 || sy >= (int)h) continue;
			cost += rc[y] > rp[sy] ? rc[y] - rp[sy] : rp[sy] - rc[y];
			cnt++;
		}
		if (!cnt) continue;
		cost = cost * h / cnt;
		if (cost < best) { best = cost; dy = c; }
	}
	for (unsigned y0 = 0; y0 < h; y0 += BLOCK) {
		unsigned y1 = y0 + BLOCK < h ? y0 + BLOCK : h;
		int dx = 0;

		memset(cc, 0, (size_t)w * 2 * sizeof *cc);
		for (unsigned y = y0; y < y1; y++) {
			const uint16_t *a = e->cur16 + (size_t)y * w;
			int sy = (int)y + dy;

			for (unsigned x = 0; x < w; x++) cc[x] += a[x];
			if (sy >= 0 && sy < (int)h) {
				const uint16_t *b = e->prev16 + (size_t)sy * w;

				for (unsigned x = 0; x < w; x++) cp[x] += b[x];
			}
		}
		best = UINT64_MAX;
		for (int t = 0; t <= 2 * REACH_X; t++) {
			int c = nth(t), xa = c < 0 ? -c : 0, xb = c > 0 ? (int)w - c : (int)w;
			uint64_t cost = 0;

			if (xa >= xb) continue;
			for (int x = xa; x < xb; x++) {
				int32_t v = (int32_t)(cc[x] - cp[x + c]);

				cost += (uint32_t)(v < 0 ? -v : v);
			}
			cost = cost * w / (unsigned)(xb - xa);
			if (cost < best) { best = cost; dx = c; }
		}
		votes[dx + REACH_X]++;
	}
	mx[0] = my[0] = 0;
	if (!dy) votes[REACH_X] = 0;	/* that one is the first already */
	while (n < MOVES) {
		int top = -1;

		for (int k = 0; k <= 2 * REACH_X; k++)
			if (votes[k] > 0 && (top < 0 || votes[k] > votes[top])) top = k;
		if (top < 0) break;
		mx[n] = top - REACH_X;
		my[n] = dy;
		votes[top] = 0;
		n++;
	}
	return n;
}

/* The delta into diff16 and its table into t: the table's length */
static size_t delta_moves(p2c_enc *e, unsigned w, unsigned h, uint8_t *t)
{
	int mx[MOVES], my[MOVES];
	unsigned nv = find_moves(e, w, h, mx, my);
	size_t o = 0;

	t[o++] = (uint8_t)nv;
	for (unsigned k = 1; k < nv; k++) {
		t[o++] = (uint8_t)(int8_t)mx[k];
		t[o++] = (uint8_t)(int8_t)my[k];
	}
	for (unsigned y0 = 0; y0 < h; y0 += BLOCK) {
		unsigned y1 = y0 + BLOCK < h ? y0 + BLOCK : h;

		for (unsigned x0 = 0; x0 < w; x0 += BLOCK) {
			unsigned x1 = x0 + BLOCK < w ? x0 + BLOCK : w, pick = 0, least = UINT32_MAX;

			for (unsigned k = 0; k < nv && least; k++) {
				unsigned miss = 0;

				for (unsigned y = y0; y < y1 && miss < least; y++) {
					const uint16_t *c = e->cur16 + (size_t)y * w;
					unsigned xa, xb;
					const uint16_t *p = moved_row(e->prev16, w, h, x0, x1, y, mx[k], my[k], &xa, &xb);

					for (unsigned x = x0; x < (p ? xa : x1); x++) miss += c[x] != 0;
					for (unsigned x = xa; x < xb; x++) miss += c[x] != p[x];
					for (unsigned x = xb; x < x1; x++) miss += c[x] != 0;
				}
				if (miss < least) { least = miss; pick = k; }
			}
			t[o++] = (uint8_t)pick;
			for (unsigned y = y0; y < y1; y++) {
				const uint16_t *c = e->cur16 + (size_t)y * w;
				uint16_t *d = e->diff16 + (size_t)y * w;
				unsigned xa, xb;
				const uint16_t *p = moved_row(e->prev16, w, h, x0, x1, y, mx[pick], my[pick], &xa, &xb);

				for (unsigned x = x0; x < (p ? xa : x1); x++) d[x] = c[x];
				for (unsigned x = xa; x < xb; x++) d[x] = (uint16_t)(c[x] ^ p[x]);
				for (unsigned x = xb; x < x1; x++) d[x] = c[x];
			}
		}
	}
	return o;
}

/* The frame's colors as palette indices in cur16; -1 when the palette overflows */
static int map_indices(p2c_enc *e, const uint32_t *px, size_t n)
{
	uint32_t last = 0;
	int lastidx = -1;

	for (size_t i = 0; i < n; i++) {
		uint32_t c = px[i] & 0xFFFFFF;

		if (lastidx < 0 || c != last) {
			lastidx = lookup(e, c);
			if (lastidx < 0) return -1;
			last = c;
		}
		e->cur16[i] = (uint16_t)lastidx;
	}
	return 0;
}

static long encode_moves(p2c_enc *e, const uint8_t *xrgb, unsigned w, unsigned h,
                         uint32_t frame, uint8_t *out, size_t cap)
{
	unsigned nw = w >= HALF_W ? w / 2 : w, nh = h >= HALF_H ? h / 2 : h;
	size_t n = (size_t)nw * nh, blocks = (size_t)((nw + BLOCK - 1) / BLOCK) * ((nh + BLOCK - 1) / BLOCK);
	size_t table = 1 + 2 * (MOVES - 1) + blocks;
	const uint32_t *px;

	/* Made for this size and no other: the table's length and the sums' go
	 * by the width and the height, not by how many pixels there are */
	if (nw != e->bw || nh != e->bh) {
		uint16_t *a = malloc(n * 2), *b = malloc(n * 2), *c = malloc(n * 2);
		uint8_t *p = malloc(n * 2 + table);
		uint32_t *hf = malloc(n * 4), *sm = malloc(((size_t)nw + nh) * 2 * sizeof *sm);

		free(e->cur16); free(e->prev16); free(e->diff16); free(e->pack); free(e->half); free(e->sums);
		e->cur16 = a; e->prev16 = b; e->diff16 = c; e->pack = p; e->half = hf; e->sums = sm;
		e->bw = e->bh = 0;
		p2c_reset(e);	/* prev is gone */
		if (!a || !b || !c || !p || !hf || !sm) return -1;
		e->bw = nw;
		e->bh = nh;
	}

	/* The frame as the phone shows it: every pixel in turn, or at half */
	for (unsigned y = 0; y < nh; y++) {
		const uint8_t *row = xrgb + (size_t)(nh == h ? y : y * 2) * w * 4;
		uint32_t *o = e->half + (size_t)y * nw;

		if (nw == w) {
			memcpy(o, row, (size_t)w * 4);
			continue;
		}
		for (unsigned x = 0; x < nw; x++) {
			uint32_t a, b;

			memcpy(&a, row + (size_t)x * 8, 4);
			memcpy(&b, row + (size_t)x * 8 + 4, 4);
			/* the two's mean, on 5-6-5's own steps */
			o[x] = from565((uint16_t)((((a >> 19 & 31u) + (b >> 19 & 31u)) >> 1) << 11
				| (((a >> 10 & 63u) + (b >> 10 & 63u)) >> 1) << 5
				| (((a >> 3 & 31u) + (b >> 3 & 31u)) >> 1)));
		}
	}
	px = e->half;

	/* The palette while a frame fits one; 5-6-5 from the first that does
	 * not, and until a key frame's turn finds one that fits again */
	int was_wide = e->wide, turn = e->need_key || e->w != nw || e->h != nh || e->since_key >= KEY_EVERY;
	int fresh = 0;			/* a new palette: the indices mean other colors */
	unsigned before = e->npal;

	if (e->wide && turn) {
		clear_palette(e);
		fresh = 1;
		e->wide = 0;
	}
	if (!e->wide && map_indices(e, px, n) < 0) {
		/* Old colors may fill the palette: a fresh one, once */
		clear_palette(e);
		fresh = 1;
		if (map_indices(e, px, n) < 0) {
			clear_palette(e);
			e->wide = 1;
		}
	}
	if (e->wide)
		for (size_t i = 0; i < n; i++) e->cur16[i] = to565(px[i]);

	/* A color that is only new goes with its palette in a delta: the
	 * indices before it still mean what they meant */
	int key = turn || e->wide != was_wide || fresh;
	int pal = !e->wide && (e->need_key || fresh || e->npal != before);
	size_t o = P2C_HEAD, palbytes = pal ? 2 + (size_t)e->npal * 3 : 0, t = 0;

	if (cap < o + palbytes) {
		p2c_reset(e);
		return -1;
	}
	out[0] = 'F';
	out[1] = (uint8_t)((key ? P2C_KEY : P2C_MOVES) | (pal ? P2C_PAL : 0) | (e->wide ? P2C_WIDE : 0));
	out[2] = (uint8_t)nw; out[3] = (uint8_t)(nw >> 8);
	out[4] = (uint8_t)nh; out[5] = (uint8_t)(nh >> 8);
	out[6] = (uint8_t)frame; out[7] = (uint8_t)(frame >> 8);
	out[8] = (uint8_t)(frame >> 16); out[9] = (uint8_t)(frame >> 24);
	if (pal) {
		out[o++] = (uint8_t)e->npal;
		out[o++] = (uint8_t)(e->npal >> 8);
		for (unsigned i = 0; i < e->npal; i++) {
			out[o++] = (uint8_t)(e->pal[i] >> 16);
			out[o++] = (uint8_t)(e->pal[i] >> 8);
			out[o++] = (uint8_t)e->pal[i];
		}
	}

	const uint16_t *src = e->cur16;
	if (!key) {
		t = delta_moves(e, nw, nh, e->pack);
		src = e->diff16;
	}
	if (e->wide) {
		for (size_t i = 0; i < n; i++) {
			e->pack[t + i * 2] = (uint8_t)src[i];
			e->pack[t + i * 2 + 1] = (uint8_t)(src[i] >> 8);
		}
	} else {
		for (size_t i = 0; i < n; i++) e->pack[t + i] = (uint8_t)src[i];
	}

	/* Matches, never RLE alone: what a move leaves is shapes, not runs */
	deflateReset(&e->z);
	deflateParams(&e->z, 1, Z_DEFAULT_STRATEGY);
	e->z.next_in = e->pack;
	e->z.avail_in = (uInt)(t + n * (e->wide ? 2u : 1u));
	e->z.next_out = out + o;
	e->z.avail_out = (uInt)(cap - o);
	if (deflate(&e->z, Z_FINISH) != Z_STREAM_END) {
		p2c_reset(e);
		return -1;
	}

	uint16_t *sw = e->prev16; e->prev16 = e->cur16; e->cur16 = sw;
	e->w = nw;
	e->h = nh;
	e->need_key = 0;
	e->since_key = key ? 1 : e->since_key + 1;
	return (long)(cap - e->z.avail_out);
}

/* The decoder: the test's mirror of the page's. */

struct p2c_dec {
	z_stream z;
	uint16_t *val, *was;		/* the last frame: palette indices or 5-6-5 */
	uint8_t *tmp;
	size_t cap;
	unsigned w, h;
	uint32_t pal[256];
	int have_key;
	int wide;
};

p2c_dec *p2c_dec_new(void)
{
	p2c_dec *d = calloc(1, sizeof *d);
	if (!d) return NULL;
	if (inflateInit2(&d->z, -15) != Z_OK) {
		free(d);
		return NULL;
	}
	return d;
}

void p2c_dec_free(p2c_dec *d)
{
	if (!d) return;
	inflateEnd(&d->z);
	free(d->val);
	free(d->was);
	free(d->tmp);
	free(d);
}

long p2c_decode(p2c_dec *d, const uint8_t *msg, size_t n, uint8_t *xrgb_out, unsigned *w, unsigned *h)
{
	if (n < P2C_HEAD || msg[0] != 'F') return -1;
	unsigned flags = msg[1];
	unsigned mw = msg[2] | msg[3] << 8, mh = msg[4] | msg[5] << 8;
	uint32_t frame = (uint32_t)msg[6] | (uint32_t)msg[7] << 8 | (uint32_t)msg[8] << 16 | (uint32_t)msg[9] << 24;
	size_t px = (size_t)mw * mh;
	if (px == 0 || px > MAX_PIXELS) return -1;
	int key = flags & P2C_KEY, wide = (flags & P2C_WIDE) != 0, mv = (flags & P2C_MOVES) != 0;
	if (flags & ~(P2C_KEY | P2C_PAL | P2C_WIDE | P2C_MOVES)) return -1;
	if ((key && mv) || (wide && (flags & P2C_PAL))) return -1;
	if (!key && (!d->have_key || d->w != mw || d->h != mh || d->wide != wide)) return -1;

	size_t o = P2C_HEAD;
	uint32_t pal[256];
	memcpy(pal, d->pal, sizeof pal);
	if (flags & P2C_PAL) {
		if (n < o + 2) return -1;
		unsigned cnt = msg[o] | msg[o + 1] << 8;
		o += 2;
		if (cnt < 1 || cnt > 256 || n < o + (size_t)cnt * 3) return -1;
		for (unsigned i = 0; i < cnt; i++, o += 3)
			pal[i] = (uint32_t)msg[o] << 16 | (uint32_t)msg[o + 1] << 8 | msg[o + 2];
	}

	size_t blocks = (size_t)((mw + BLOCK - 1) / BLOCK) * ((mh + BLOCK - 1) / BLOCK);
	size_t bytes = px * (wide ? 2u : 1u), most = bytes + (mv ? 1 + 2 * (MOVES - 1) + blocks : 0);
	if (px > d->cap) {
		uint16_t *a = realloc(d->val, px * 2), *b;
		uint8_t *t;
		if (!a) return -1;
		d->val = a;
		b = realloc(d->was, px * 2);
		if (!b) return -1;
		d->was = b;
		/* Two bytes a pixel and the table: a block has a pixel or more, so
		 * never more blocks than pixels, whatever the next frame's shape */
		t = realloc(d->tmp, px * 3 + 1 + 2 * (MOVES - 1));
		if (!t) return -1;
		d->tmp = t;
		d->cap = px;
	}
	inflateReset(&d->z);
	d->z.next_in = (Bytef *)(msg + o);
	d->z.avail_in = (uInt)(n - o);
	d->z.next_out = d->tmp;
	d->z.avail_out = (uInt)most;
	if (inflate(&d->z, Z_FINISH) != Z_STREAM_END) return -1;

	/* The moves' table, and where the pixels start */
	int mx[MOVES] = { 0 }, my[MOVES] = { 0 };
	const uint8_t *pick = NULL, *p = d->tmp;
	if (mv) {
		unsigned nv = d->z.total_out ? p[0] : 0;
		size_t t = 1 + 2 * ((size_t)nv - 1) + blocks;

		if (nv < 1 || nv > MOVES || d->z.total_out != t + bytes) return -1;
		for (unsigned k = 1; k < nv; k++) {
			mx[k] = (int8_t)p[1 + (k - 1) * 2];
			my[k] = (int8_t)p[2 + (k - 1) * 2];
		}
		pick = p + 1 + 2 * (nv - 1);
		for (size_t i = 0; i < blocks; i++) if (pick[i] >= nv) return -1;
		p += t;
	} else if (d->z.total_out != bytes) {
		return -1;
	}
#define PIXEL(i) (wide ? (uint16_t)(p[(i) * 2] | p[(i) * 2 + 1] << 8) : (uint16_t)p[i])
	if (key) {
		for (size_t i = 0; i < px; i++) d->val[i] = PIXEL(i);
	} else if (!mv) {
		for (size_t i = 0; i < px; i++) d->val[i] ^= PIXEL(i);
	} else {
		uint16_t *sw = d->was;
		unsigned across = (mw + BLOCK - 1) / BLOCK;

		d->was = d->val;
		d->val = sw;
		for (unsigned y = 0; y < mh; y++)
			for (unsigned x = 0; x < mw; x++) {
				unsigned k = pick[(size_t)(y / BLOCK) * across + x / BLOCK];
				size_t i = (size_t)y * mw + x;

				d->val[i] = (uint16_t)(PIXEL(i) ^ moved(d->was, mw, mh, (int)x + mx[k], (int)y + my[k]));
			}
	}
#undef PIXEL
	if (!wide) for (size_t i = 0; i < px; i++) if (d->val[i] > 255) return -1;
	memcpy(d->pal, pal, sizeof pal);
	d->w = mw;
	d->h = mh;
	d->have_key = 1;
	d->wide = wide;
	for (size_t i = 0; i < px; i++) {
		uint32_t c = wide ? from565(d->val[i]) : d->pal[d->val[i]];
		memcpy(xrgb_out + i * 4, &c, 4);
	}
	*w = mw;
	*h = mh;
	return (long)frame;
}
