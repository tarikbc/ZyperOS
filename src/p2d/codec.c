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
	uint16_t *cur16, *prev16;
	uint8_t *pack;			/* what deflate reads: the table, then the pixels */
	uint32_t *half;			/* a row of a wide frame at half */
	uint32_t *rows, *rows_was;	/* each row's sum, this frame's and the last's */
	uint32_t *cols;			/* a band's sum down each column, this frame's and the last's */
	uint8_t *same;			/* for each row: it is the last frame's */
	uint8_t *raw;			/* the last frame's rows as they came in, to tell that */
	size_t raw_row;			/* how many bytes of a row count: 0 when none */
	uint8_t *still[2];		/* a frame with no change as it is sent, by WIDE: kept from the first */
	size_t still_len[2];
	unsigned bw, bh;		/* the size those are for: 0 when none */
	uint8_t run_sym[256];		/* a run of 3 to 258 bytes: which of deflate's 29 lengths */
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

static void pk_runs(p2c_enc *e);

p2c_enc *p2c_new(void)
{
	p2c_enc *e = calloc(1, sizeof *e);
	if (!e) return NULL;
	if (deflateInit2(&e->z, 1, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
		free(e);
		return NULL;
	}
	pk_runs(e);
	p2c_reset(e);
	return e;
}

static void free_moves(p2c_enc *e);

void p2c_free(p2c_enc *e)
{
	if (!e) return;
	deflateEnd(&e->z);
	free(e->cur);
	free(e->prev);
	free(e->diff);
	free_moves(e);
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


/* ---- packing ------------------------------------------------------------- */

/* The frames with moves are deflated here, not by zlib. zlib looks for a
 * repeat anywhere in the 32 KB before each byte, and next to a game that
 * search is most of a frame's time. A delta has one repeat worth the name,
 * the run (zeros: nothing changed). So a run is a match one byte back, any
 * other byte is itself, and the block's codes are made from this frame's
 * own counts (RFC 1951, 3.2.7): what any inflate reads, at a few times the
 * speed, and for a delta about as small. Bytes that do not pack at all
 * (noise) go as they are, so a frame is never longer than its pixels and a
 * few bytes. */
#define PK_LITS 286			/* literals, the end of the block, lengths */
#define PK_LENS 19			/* the alphabet of the code lengths themselves */
#define PK_RUN 258			/* a match's longest */
#define PK_DEEP 320			/* more than a code of PK_LITS symbols can be long */

static const uint16_t pk_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
	67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t pk_extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4,
	5, 5, 5, 5, 0 };
static const uint8_t pk_order[PK_LENS] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

/* Which of the 29 lengths a run of 3 to 258 bytes is */
static void pk_runs(p2c_enc *e)
{
	for (unsigned s = 0; s < 29; s++)
		for (unsigned n = pk_base[s]; n <= (s < 28 ? pk_base[s + 1] - 1u : PK_RUN); n++) e->run_sym[n - 3] = (uint8_t)s;
}

typedef struct {
	uint64_t acc;
	unsigned fill;
	uint8_t *p, *end;
	int over;
} pk_bits;

/* n bits of v, low bit first: n is 15 at most */
static inline void pk_put(pk_bits *b, uint32_t v, unsigned n)
{
	b->acc |= (uint64_t)v << b->fill;
	b->fill += n;
	if (b->fill < 32) return;
	if (b->end - b->p < 4) {
		b->over = 1;
	} else {
		b->p[0] = (uint8_t)b->acc;
		b->p[1] = (uint8_t)(b->acc >> 8);
		b->p[2] = (uint8_t)(b->acc >> 16);
		b->p[3] = (uint8_t)(b->acc >> 24);
		b->p += 4;
	}
	b->acc >>= 32;
	b->fill -= 32;
}

static void pk_end(pk_bits *b)
{
	while (b->fill > 0) {
		if (b->p >= b->end) {
			b->over = 1;
			return;
		}
		*b->p++ = (uint8_t)b->acc;
		b->acc >>= 8;
		b->fill = b->fill > 8 ? b->fill - 8 : 0;
	}
}

typedef struct {
	uint32_t n;
	uint16_t sym;
} pk_count;

static int pk_by_count(const void *a, const void *b)
{
	const pk_count *x = a, *y = b;

	if (x->n != y->n) return x->n < y->n ? -1 : 1;
	return (int)x->sym - (int)y->sym;
}

/* A Huffman code's lengths for the counts, none over `limit`, and complete:
 * a symbol that is never there gets 0. With one symbol there, a second gets
 * a length too, as a code of one is not a code to every inflate. */
static void pk_lengths(const uint32_t *count, unsigned syms, unsigned limit, uint8_t *len)
{
	pk_count leaf[PK_LITS];
	uint32_t weight[PK_LITS];		/* the inner nodes, in the order they are made */
	uint16_t up[2 * PK_LITS];		/* each node's parent: leaves first, then inner nodes */
	uint16_t depth[PK_LITS], deep[PK_DEEP] = { 0 };
	unsigned m = 0, a = 0, b = 0, made = 0;

	memset(len, 0, syms);
	for (unsigned s = 0; s < syms; s++)
		if (count[s]) {
			leaf[m].n = count[s];
			leaf[m].sym = (uint16_t)s;
			m++;
		}
	if (m == 0) return;
	if (m == 1) {
		len[leaf[0].sym] = 1;
		len[leaf[0].sym ? 0 : 1] = 1;
		return;
	}
	qsort(leaf, m, sizeof *leaf, pk_by_count);
	/* The two lightest, over and over: the leaves are in order, and so are
	 * the inner nodes as they are made, so each is the front of one of two
	 * queues */
	while (made < m - 1) {
		uint32_t w = 0;

		for (int k = 0; k < 2; k++) {
			if (a < m && (b >= made || leaf[a].n <= weight[b])) {
				w += leaf[a].n;
				up[a++] = (uint16_t)(m + made);
			} else {
				w += weight[b];
				up[m + b++] = (uint16_t)(m + made);
			}
		}
		weight[made++] = w;
	}
	depth[made - 1] = 0;
	for (unsigned k = made - 1; k-- > 0;) depth[k] = (uint16_t)(depth[up[m + k] - m] + 1);
	for (unsigned k = 0; k < m; k++) deep[depth[up[k] - m] + 1]++;
	/* No code longer than the limit: the too long ones come up to it, and
	 * for each a shorter one goes down a step, until the code is whole */
	{
		uint32_t total = 0;

		for (unsigned d = limit + 1; d < PK_DEEP; d++) deep[limit] = (uint16_t)(deep[limit] + deep[d]);
		for (unsigned d = limit; d > 0; d--) total += (uint32_t)deep[d] << (limit - d);
		while (total != 1u << limit) {
			deep[limit]--;
			for (unsigned d = limit - 1; d > 0; d--)
				if (deep[d]) {
					deep[d]--;
					deep[d + 1] = (uint16_t)(deep[d + 1] + 2);
					break;
				}
			total--;
		}
	}
	/* The rarest symbols get the longest codes */
	for (unsigned d = limit, k = 0; d > 0; d--)
		for (unsigned c = deep[d]; c > 0; c--) len[leaf[k++].sym] = (uint8_t)d;
}

/* The codes for those lengths (RFC 1951, 3.2.2), each with its bits turned
 * round, as deflate sends a code's first bit first */
static void pk_codes(const uint8_t *len, unsigned syms, uint16_t *code)
{
	unsigned at[17] = { 0 }, next[17], c = 0;

	for (unsigned s = 0; s < syms; s++) at[len[s]]++;
	at[0] = 0;
	for (unsigned d = 1; d <= 15; d++) {
		c = (c + at[d - 1]) << 1;
		next[d] = c;
	}
	for (unsigned s = 0; s < syms; s++) {
		unsigned v, r = 0;

		if (!len[s]) continue;
		v = next[len[s]]++;
		for (unsigned k = 0; k < len[s]; k++) r |= (v >> k & 1u) << (len[s] - 1 - k);
		code[s] = (uint16_t)r;
	}
}

/* How many of the bytes from i on are the byte before i: PK_RUN at most */
static inline size_t pk_run(const uint8_t *in, size_t i, size_t n)
{
	size_t max = n - i < PK_RUN ? n - i : PK_RUN, len = 0;
	uint8_t byte = in[i - 1];
	uint64_t all = byte * 0x0101010101010101ull;

	while (len + 8 <= max) {
		uint64_t v;

		memcpy(&v, in + i + len, 8);
		if (v != all) break;
		len += 8;
	}
	while (len < max && in[i + len] == byte) len++;
	return len;
}

/* The n bytes as raw deflate into out: its length, or 0 when cap is too
 * small */
static size_t pack(p2c_enc *e, const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
	uint32_t count[PK_LITS] = { 0 }, lens[PK_LENS] = { 0 };
	uint8_t len[PK_LITS + 2], llen[PK_LENS], seq[PK_LITS + 2], arg[PK_LITS + 2];
	uint16_t code[PK_LITS], lcode[PK_LENS];
	unsigned lits = 257, nseq = 0, nlens = 4;
	uint64_t bits;
	size_t plain = n + 5 * ((n + 65534) / 65535);
	pk_bits b = { 0, 0, out, out + cap, 0 };

	/* What is there, and how often */
	count[256] = 1;
	for (size_t i = 0; i < n;) {
		if (i && in[i] == in[i - 1]) {
			size_t run = pk_run(in, i, n);

			if (run >= 3) {
				count[257 + e->run_sym[run - 3]]++;
				i += run;
				continue;
			}
		}
		count[in[i++]]++;
	}
	pk_lengths(count, PK_LITS, 15, len);
	pk_codes(len, PK_LITS, code);
	for (unsigned s = 257; s < PK_LITS; s++)
		if (len[s]) lits = s + 1;
	/* A match is always one byte back. Two distances with a bit each, the
	 * second never sent: a code of one alone is not whole */
	len[lits] = len[lits + 1] = 1;

	/* The lengths, as deflate writes them: themselves, 16 for the last one
	 * 3 to 6 times more, 17 and 18 for 3 to 10 and 11 to 138 zeros */
	for (unsigned i = 0; i < lits + 2;) {
		unsigned v = len[i], same = 1;

		while (i + same < lits + 2 && len[i + same] == v) same++;
		i += same;
		if (v) {
			seq[nseq] = (uint8_t)v;
			arg[nseq++] = 0;
			same--;
		}
		while (same >= 3) {
			unsigned take = same < (v ? 6u : 138u) ? same : (v ? 6u : 138u);

			seq[nseq] = (uint8_t)(v ? 16 : take <= 10 ? 17 : 18);
			arg[nseq++] = (uint8_t)(take - (v ? 3 : take <= 10 ? 3 : 11));
			same -= take;
		}
		while (same--) {
			seq[nseq] = (uint8_t)v;
			arg[nseq++] = 0;
		}
	}
	for (unsigned k = 0; k < nseq; k++) lens[seq[k]]++;
	pk_lengths(lens, PK_LENS, 7, llen);
	pk_codes(llen, PK_LENS, lcode);
	for (unsigned k = 4; k < PK_LENS; k++)
		if (llen[pk_order[k]]) nlens = k + 1;

	/* How long it gets, to the bit, before a byte is written */
	bits = 3 + 5 + 5 + 4 + 3 * (uint64_t)nlens;
	for (unsigned k = 0; k < nseq; k++) bits += llen[seq[k]] + (seq[k] == 16 ? 2u : seq[k] == 17 ? 3u : seq[k] == 18 ? 7u : 0u);
	for (unsigned s = 0; s < 257; s++) bits += (uint64_t)count[s] * len[s];
	for (unsigned s = 257; s < PK_LITS; s++) bits += (uint64_t)count[s] * (len[s] + pk_extra[s - 257] + 1u);

	if ((bits + 7) / 8 >= plain) {
		/* Noise: as it is, in blocks of 65535 bytes at most */
		size_t o = 0;

		if (cap < plain) return 0;
		for (size_t i = 0; i < n || !o;) {
			size_t take = n - i < 65535 ? n - i : 65535;

			out[o++] = i + take >= n;
			out[o++] = (uint8_t)take;
			out[o++] = (uint8_t)(take >> 8);
			out[o++] = (uint8_t)~take;
			out[o++] = (uint8_t)(~take >> 8);
			memcpy(out + o, in + i, take);
			o += take;
			i += take;
		}
		return o;
	}
	if (cap < (bits + 7) / 8 + 4) return 0;

	pk_put(&b, 1, 1);			/* the last block */
	pk_put(&b, 2, 2);			/* with its own codes */
	pk_put(&b, lits - 257, 5);
	pk_put(&b, 1, 5);			/* two distance codes */
	pk_put(&b, nlens - 4, 4);
	for (unsigned k = 0; k < nlens; k++) pk_put(&b, llen[pk_order[k]], 3);
	for (unsigned k = 0; k < nseq; k++) {
		pk_put(&b, lcode[seq[k]], llen[seq[k]]);
		if (seq[k] >= 16) pk_put(&b, arg[k], seq[k] == 16 ? 2 : seq[k] == 17 ? 3 : 7);
	}
	for (size_t i = 0; i < n;) {
		if (i && in[i] == in[i - 1]) {
			size_t run = pk_run(in, i, n);

			if (run >= 3) {
				unsigned s = e->run_sym[run - 3];

				pk_put(&b, code[257 + s], len[257 + s]);
				/* its extra bits, then the distance: one bit, 0 */
				pk_put(&b, (uint32_t)(run - pk_base[s]), pk_extra[s] + 1u);
				i += run;
				continue;
			}
		}
		pk_put(&b, code[in[i]], len[in[i]]);
		i++;
	}
	pk_put(&b, code[256], len[256]);
	pk_end(&b);
	return b.over ? 0 : (size_t)(b.p - out);
}

/* ---- frames with moves --------------------------------------------------- */

/* A game's picture scrolls, and its layers each at their own speed. A plain
 * delta of a scrolled picture is every pixel; against the last frame moved
 * as the game moved it, it is the new edge and the sprites. So: how far the
 * picture went up or down (each row's sum, matched), how far each band of 16
 * rows went sideways (each column's sum, matched), the three moves most
 * bands took, and each 16 x 16 block against the one of those (or none) that
 * leaves it the fewest changed pixels. Sums and counts only, so it costs
 * less than the deflate after it.
 *
 * Most of a game's frames change little, and a still screen not at all. So
 * the work goes by what changed: a row is compared with the last frame's as
 * soon as it is read, a band of rows that are all the same is looked at no
 * further, and a frame of such bands alone is the same bytes each time, kept
 * from the first. */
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

/* Rows y0 to y1 are all the last frame's */
static inline int band_same(const p2c_enc *e, unsigned y0, unsigned y1)
{
	for (unsigned y = y0; y < y1; y++)
		if (!e->same[y]) return 0;
	return 1;
}

/* The frame's moves into mx, my (the first is none): how many */
static unsigned find_moves(p2c_enc *e, unsigned w, unsigned h, int *mx, int *my)
{
	const uint32_t *rc = e->rows, *rp = e->rows_was;
	uint32_t *cc = e->cols, *cp = cc + w;
	int votes[2 * REACH_X + 1] = { 0 }, dy = 0;
	uint64_t best = UINT64_MAX;
	unsigned n = 1;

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

		/* A band that did not change did not move */
		if (!dy && band_same(e, y0, y1)) {
			votes[REACH_X]++;
			continue;
		}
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
		for (int t = 0; t <= 2 * REACH_X && best; t++) {
			int c = nth(t), xa = c < 0 ? -c : 0, xb = c > 0 ? (int)w - c : (int)w, x = xa;
			uint64_t cost = 0, len;

			if (xa >= xb) continue;
			len = (uint64_t)(xb - xa);
			/* Sixteen columns at a time, and no further once this move
			 * cannot be the best any more: most are out after the first */
			for (; x + BLOCK <= xb; x += BLOCK) {
				const uint32_t *a = cc + x, *b = cp + x + c;
				uint32_t s = 0;

				for (int i = 0; i < BLOCK; i++) s += a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
				cost += s;
				if (best != UINT64_MAX && cost * w >= best * len) break;
			}
			if (x + BLOCK <= xb) continue;
			for (; x < xb; x++) cost += cc[x] > cp[x + c] ? cc[x] - cp[x + c] : cp[x + c] - cc[x];
			cost = cost * w / len;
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

/* How many of a block's pixels are not the last frame's moved by (dx, dy);
 * it stops counting at a row's end once there are `stop` */
static unsigned block_miss(const p2c_enc *e, unsigned w, unsigned h, unsigned x0, unsigned x1,
                           unsigned y0, unsigned y1, int dx, int dy, unsigned stop)
{
	unsigned miss = 0;

	if (x1 - x0 == BLOCK && (int)x0 + dx >= 0 && (int)x1 + dx <= (int)w && (int)y0 + dy >= 0 && (int)y1 + dy <= (int)h) {
		/* All of it on the picture: sixteen pixels of a row at a time */
		for (unsigned y = y0; y < y1 && miss < stop; y++) {
			const uint16_t *c = e->cur16 + (size_t)y * w + x0;
			const uint16_t *p = e->prev16 + (size_t)((int)y + dy) * w + x0 + dx;
			unsigned m = 0;

			for (int i = 0; i < BLOCK; i++) m += c[i] != p[i];
			miss += m;
		}
		return miss;
	}
	for (unsigned y = y0; y < y1 && miss < stop; y++) {
		const uint16_t *c = e->cur16 + (size_t)y * w;
		unsigned xa, xb;
		const uint16_t *p = moved_row(e->prev16, w, h, x0, x1, y, dx, dy, &xa, &xb);

		for (unsigned x = x0; x < (p ? xa : x1); x++) miss += c[x] != 0;
		for (unsigned x = xa; x < xb; x++) miss += c[x] != p[x];
		for (unsigned x = xb; x < x1; x++) miss += c[x] != 0;
	}
	return miss;
}

/* A block's pixels against the last frame's moved by (dx, dy), as the bytes
 * that are packed: one for a pixel, or two (low first) with `two` */
static void block_delta(const p2c_enc *e, unsigned w, unsigned h, unsigned x0, unsigned x1,
                        unsigned y0, unsigned y1, int dx, int dy, uint8_t *px, int two)
{
	for (unsigned y = y0; y < y1; y++) {
		const uint16_t *c = e->cur16 + (size_t)y * w;
		uint16_t d[BLOCK];
		unsigned xa, xb, len = x1 - x0;
		const uint16_t *p = moved_row(e->prev16, w, h, x0, x1, y, dx, dy, &xa, &xb);
		uint8_t *o = px + ((size_t)y * w + x0) * (two ? 2u : 1u);

		for (unsigned x = x0; x < (p ? xa : x1); x++) d[x - x0] = c[x];
		for (unsigned x = xa; x < xb; x++) d[x - x0] = (uint16_t)(c[x] ^ p[x]);
		for (unsigned x = xb; x < x1; x++) d[x - x0] = c[x];
		if (two) {
			for (unsigned i = 0; i < len; i++) {
				o[i * 2] = (uint8_t)d[i];
				o[i * 2 + 1] = (uint8_t)(d[i] >> 8);
			}
		} else {
			for (unsigned i = 0; i < len; i++) o[i] = (uint8_t)d[i];
		}
	}
}

/* The table into t and the delta's bytes after it: the table's length */
static size_t delta_moves(p2c_enc *e, unsigned w, unsigned h, uint8_t *t)
{
	int mx[MOVES], my[MOVES];
	unsigned nv = find_moves(e, w, h, mx, my), bx = (w + BLOCK - 1) / BLOCK, two = e->wide ? 2u : 1u;
	size_t o = 0;
	uint8_t *px;

	t[o++] = (uint8_t)nv;
	for (unsigned k = 1; k < nv; k++) {
		t[o++] = (uint8_t)(int8_t)mx[k];
		t[o++] = (uint8_t)(int8_t)my[k];
	}
	px = t + o + (size_t)bx * ((h + BLOCK - 1) / BLOCK);
	for (unsigned y0 = 0; y0 < h; y0 += BLOCK) {
		unsigned y1 = y0 + BLOCK < h ? y0 + BLOCK : h;

		/* A band that did not change: no move, and nothing left of it */
		if (band_same(e, y0, y1)) {
			memset(t + o, 0, bx);
			o += bx;
			memset(px + (size_t)y0 * w * two, 0, (size_t)(y1 - y0) * w * two);
			continue;
		}
		for (unsigned x0 = 0; x0 < w; x0 += BLOCK) {
			unsigned x1 = x0 + BLOCK < w ? x0 + BLOCK : w, pick = 0, least = UINT32_MAX;

			for (unsigned k = 0; k < nv && least; k++) {
				unsigned miss = block_miss(e, w, h, x0, x1, y0, y1, mx[k], my[k], least);

				if (miss < least) { least = miss; pick = k; }
			}
			t[o++] = (uint8_t)pick;
			if (least) {
				block_delta(e, w, h, x0, x1, y0, y1, mx[pick], my[pick], px, (int)two - 1);
				continue;
			}
			for (unsigned y = y0; y < y1; y++) memset(px + ((size_t)y * w + x0) * two, 0, (size_t)(x1 - x0) * two);
		}
	}
	return o;
}

/* A row's colors as palette indices into o, and their sum; -1 when the
 * palette overflows */
static int map_row(p2c_enc *e, const uint8_t *row, unsigned w, uint16_t *o, uint32_t *sum)
{
	uint32_t last = 0, s = 0;
	int lastidx = -1;

	for (unsigned x = 0; x < w; x++) {
		uint32_t c;

		memcpy(&c, row + (size_t)x * 4, 4);
		c &= 0xFFFFFF;
		if (lastidx < 0 || c != last) {
			lastidx = lookup(e, c);
			if (lastidx < 0) return -1;
			last = c;
		}
		o[x] = (uint16_t)lastidx;
		s += (uint32_t)lastidx;
	}
	*sum = s;
	return 0;
}

/* A row's colors as 5-6-5 into o: their sum */
static uint32_t wide_row(const uint8_t *row, unsigned w, uint16_t *o)
{
	uint32_t s = 0;

	for (unsigned x = 0; x < w; x++) {
		uint32_t c;

		memcpy(&c, row + (size_t)x * 4, 4);
		o[x] = to565(c);
		s += o[x];
	}
	return s;
}

/* A row at half its width into o: each pair's mean, on 5-6-5's own steps */
static void half_row(const uint8_t *row, unsigned nw, uint32_t *o)
{
	for (unsigned x = 0; x < nw; x++) {
		uint32_t a, b;

		memcpy(&a, row + (size_t)x * 8, 4);
		memcpy(&b, row + (size_t)x * 8 + 4, 4);
		o[x] = from565((uint16_t)((((a >> 19 & 31u) + (b >> 19 & 31u)) >> 1) << 11
			| (((a >> 10 & 63u) + (b >> 10 & 63u)) >> 1) << 5
			| (((a >> 3 & 31u) + (b >> 3 & 31u)) >> 1)));
	}
}

static void free_moves(p2c_enc *e)
{
	free(e->cur16); free(e->prev16); free(e->pack); free(e->half);
	free(e->rows); free(e->rows_was); free(e->cols); free(e->same); free(e->raw);
	free(e->still[0]); free(e->still[1]);
	e->cur16 = e->prev16 = NULL;
	e->pack = e->same = e->raw = e->still[0] = e->still[1] = NULL;
	e->half = e->rows = e->rows_was = e->cols = NULL;
	e->bw = e->bh = 0;
}

static long encode_moves(p2c_enc *e, const uint8_t *xrgb, unsigned w, unsigned h,
                         uint32_t frame, uint8_t *out, size_t cap)
{
	unsigned nw = w >= HALF_W ? w / 2 : w, nh = h >= HALF_H ? h / 2 : h;
	size_t n = (size_t)nw * nh, blocks = (size_t)((nw + BLOCK - 1) / BLOCK) * ((nh + BLOCK - 1) / BLOCK);
	size_t table = 1 + 2 * (MOVES - 1) + blocks;

	/* Made for this size and no other: the table's length and the sums' go
	 * by the width and the height, not by how many pixels there are */
	if (nw != e->bw || nh != e->bh) {
		free_moves(e);
		p2c_reset(e);	/* prev is gone */
		e->cur16 = malloc(n * 2);
		e->prev16 = malloc(n * 2);
		e->pack = malloc(n * 2 + table);
		e->half = malloc((size_t)nw * 4);
		e->rows = malloc((size_t)nh * sizeof *e->rows);
		e->rows_was = malloc((size_t)nh * sizeof *e->rows_was);
		e->cols = malloc((size_t)nw * 2 * sizeof *e->cols);
		e->same = malloc(nh);
		e->raw = malloc(n * 8);
		e->raw_row = 0;
		if (!e->cur16 || !e->prev16 || !e->pack || !e->half || !e->rows || !e->rows_was || !e->cols || !e->same
		    || !e->raw) {
			free_moves(e);
			return -1;
		}
		e->bw = nw;
		e->bh = nh;
	}

	/* The palette while a frame fits one; 5-6-5 from the first that does
	 * not, and until a key frame's turn finds one that fits again */
	int was_wide = e->wide, turn = e->need_key || e->w != nw || e->h != nh || e->since_key >= KEY_EVERY;
	int fresh = 0;			/* a new palette: the indices mean other colors */
	unsigned before = e->npal;
	size_t rows_changed = 0, used = (size_t)(nw == w ? nw : nw * 2) * 4;

	if (e->wide && turn) {
		clear_palette(e);
		fresh = 1;
		e->wide = 0;
	}
	/* The frame as the phone shows it (every pixel in turn, or at half), a
	 * row at a time. A row that came in as the last frame's did is that
	 * row, in a frame in the last one's colors, and is read no further.
	 * Any other: its indices or 5-6-5, and its sum. */
	for (;;) {
		int against = !turn && !fresh && e->wide == was_wide && e->raw_row == used, full = 0;

		rows_changed = 0;
		for (unsigned y = 0; y < nh; y++) {
			const uint8_t *row = xrgb + (size_t)(nh == h ? y : y * 2) * w * 4;
			uint8_t *was = e->raw + (size_t)y * nw * 8;
			uint16_t *o = e->cur16 + (size_t)y * nw;
			uint32_t s;

			e->same[y] = against && !memcmp(row, was, used);
			if (e->same[y]) continue;
			memcpy(was, row, used);
			rows_changed++;
			if (nw != w) {
				half_row(row, nw, e->half);
				row = (const uint8_t *)e->half;
			}
			if (e->wide) {
				s = wide_row(row, nw, o);
			} else if (map_row(e, row, nw, o, &s) < 0) {
				full = 1;
				break;
			}
			e->rows[y] = s;
		}
		e->raw_row = full ? 0 : used;
		if (!full) break;
		/* Old colors may fill the palette: a fresh one, once; then 5-6-5 */
		clear_palette(e);
		if (fresh) e->wide = 1;
		fresh = 1;
	}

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

	/* The same picture as the last one: the same bytes as the last time */
	int still = !key && !rows_changed, kept = e->wide ? 1 : 0;

	if (still && e->still[kept]) {
		if (cap < o + e->still_len[kept]) {
			p2c_reset(e);
			return -1;
		}
		memcpy(out + o, e->still[kept], e->still_len[kept]);
		e->since_key++;
		return (long)(o + e->still_len[kept]);
	}

	if (!key) {
		for (unsigned y = 0; y < nh; y++) {
			if (!e->same[y]) continue;
			memcpy(e->cur16 + (size_t)y * nw, e->prev16 + (size_t)y * nw, (size_t)nw * 2);
			e->rows[y] = e->rows_was[y];
		}
		t = delta_moves(e, nw, nh, e->pack);
	} else if (e->wide) {
		for (size_t i = 0; i < n; i++) {
			e->pack[i * 2] = (uint8_t)e->cur16[i];
			e->pack[i * 2 + 1] = (uint8_t)(e->cur16[i] >> 8);
		}
	} else {
		for (size_t i = 0; i < n; i++) e->pack[i] = (uint8_t)e->cur16[i];
	}

	size_t len = pack(e, e->pack, t + n * (e->wide ? 2u : 1u), out + o, cap - o);

	if (!len) {
		p2c_reset(e);
		return -1;
	}
	if (still) {
		/* without it the next still frame is packed again, no more */
		if ((e->still[kept] = malloc(len))) {
			memcpy(e->still[kept], out + o, len);
			e->still_len[kept] = len;
		}
	}

	uint16_t *sw = e->prev16; e->prev16 = e->cur16; e->cur16 = sw;
	uint32_t *sr = e->rows_was; e->rows_was = e->rows; e->rows = sr;
	e->w = nw;
	e->h = nh;
	e->need_key = 0;
	e->since_key = key ? 1 : e->since_key + 1;
	return (long)(o + len);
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
