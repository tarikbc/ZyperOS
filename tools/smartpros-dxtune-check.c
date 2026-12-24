/*
 * make check-smartpros-dxtune: the Smart Pro S's DX delay search
 * (dram_sun55i_a523_dxtune.h, from U-Boot patch 0006) on a made-up memory:
 * each byte lane has its own window of steps that work, reads and writes,
 * and a byte that goes through a lane outside it comes out wrong. SPL's
 * driver, its clock and its traffic (dram_sun55i_a523_dxtraffic.h) are
 * stand-ins here; with -DREAL_TRAFFIC on an arm64 host the traffic's own code
 * runs, on plain memory with single bytes changed.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef unsigned long ulong;
#define BIT(n) (1u << (n))
#ifndef __aligned
#define __aligned(n) __attribute__((aligned(n)))
#endif

/* The driver's structures (dram_sun55i_a523.h), the fields the search reads
 * and those it must not touch */
struct dram_para { u32 type, dx_odt, dx_dri, ca_dri, tpr0, tpr1, tpr2, tpr6, tpr10; };
struct dram_config { u8 cols, rows, ranks, bus_full_width; u32 clk, odt_en, tpr11, tpr12, tpr14; };

static char *mem;
#define CFG_SYS_SDRAM_BASE ((ulong)mem)
#define HALF (1u << 20)

static int fails;
static void check(bool ok, const char *what)
{
	if (!ok) {
		printf("FAIL %s\n", what);
		fails++;
	}
}

/* ---- the made-up unit ---- */
struct unit {
	int lo[2][4], hi[2][4];		/* [0] read, [1] write: the steps that work */
	int fuzz;			/* a wide edge: every other step works */
	int hole[2][4];			/* one step inside that doesn't, -1 none */
	int random;			/* one byte in this many wrong, 0 none */
	bool init_fails;		/* mctl_core_init() with other values fails */
	bool long_fails;		/* so does the longer test after it */
	u32 slow;			/* a burst's time, nanoseconds */
	bool stopped;			/* the clock never moves */
};
static struct unit U;
static u32 now11, now12;		/* the delays in the PHY */
static unsigned long long ns;
static unsigned long inits, sets, other_inits, last_init_moved;
static bool range_bad, foreign;
static struct dram_config first;
static u32 rnd = 1;

static u32 rand32(void)
{
	rnd ^= rnd << 13;
	rnd ^= rnd >> 17;
	rnd ^= rnd << 5;
	return rnd;
}

static ulong timer_get_us(void) { return U.stopped ? 5 : 1000 + ns / 1000; }
static void udelay(ulong us) { ns += us * 1000; }

static bool works(int side, int lane)
{
	int v = ((side ? now11 : now12) >> (lane * 8)) & 0xff;

	if (v == U.hole[side][lane])
		return false;
	if (v >= U.lo[side][lane] && v <= U.hi[side][lane])
		return true;
	/* a wide edge: the steps past it work by turns */
	if (U.fuzz && v >= U.lo[side][lane] - U.fuzz && v <= U.hi[side][lane] + U.fuzz)
		return (v ^ (v < U.lo[side][lane] ? U.lo[side][lane] : U.hi[side][lane])) % 2 == 0;
	return false;
}

/* Bytes after a read (side 0) or a write (1) */
static void through(int side, const u8 *from, u8 *to, u32 bytes)
{
	bool ok[4];
	u32 i;

	for (i = 0; i < 4; i++)
		ok[i] = works(side, first.bus_full_width ? i : i & 1);
	if (U.long_fails && last_init_moved)
		ok[2] = false;
	ns += (unsigned long long)bytes / 128 * U.slow;
	memcpy(to, from, bytes);
	for (i = 0; i < 4; i++)
		for (u32 b = i; !ok[i] && b < bytes; b += 4)
			to[b] ^= side ? 0x81 >> (b % 7) : 0x42 >> (b % 6);
	for (i = rand32() % bytes; U.random && i < bytes; i += rand32() % U.random + 1)
		to[i] ^= 0x10;
}

static void mctl_phy_bit_delay_compensation(const struct dram_para *para,
					    const struct dram_config *c)
{
	(void)para;
	sets++;
	ns += 12000;
	now11 = c->tpr11;
	now12 = c->tpr12;
	for (int l = 0; l < 4; l++)
		if (((c->tpr12 >> (l * 8)) & 0xff) > 0x7f)
			range_bad = true;
	/* nothing but the two delays ever differs */
	if (c->clk != first.clk || c->odt_en != first.odt_en || c->tpr14 != first.tpr14 ||
	    c->cols != first.cols || c->rows != first.rows || c->ranks != first.ranks ||
	    c->bus_full_width != first.bus_full_width)
		foreign = true;
}

static bool mctl_core_init(const struct dram_para *para, const struct dram_config *c)
{
	inits++;
	ns += 6000000;
	last_init_moved = c->tpr11 != first.tpr11 || c->tpr12 != first.tpr12;
	other_inits += last_init_moved;
	mctl_phy_bit_delay_compensation(para, c);
	return !(U.init_fails && last_init_moved);
}

static int quiet(const char *fmt, ...) { (void)fmt; return 0; }

#include "dram_sun55i_a523_dxnote.h"
#ifdef REAL_TRAFFIC
#include "dram_sun55i_a523_dxtraffic.h"
#else
#define DX_WORDS 128
static u8 buf[64 * 1024];
static void dx_fill(ulong to, const u32 *pat, u32 bytes)
{
	for (u32 i = 0; i < bytes; i += DX_WORDS * 4)
		memcpy(buf + i, pat, DX_WORDS * 4);
	through(1, buf, (u8 *)to, bytes);
}
static void dx_copy(ulong to, ulong from, u32 bytes)
{
	through(0, (u8 *)from, buf, bytes);
	through(1, buf, (u8 *)to, bytes);
}
static void dx_compare(ulong at, const u32 *pat, u32 bytes, u32 *bad)
{
	through(0, (u8 *)at, buf, bytes);
	for (u32 i = 0; i < bytes / 4; i++)
		bad[i % 4] |= ((u32 *)buf)[i] ^ pat[i % DX_WORDS];
}
#endif
#define printf quiet
#include "dram_sun55i_a523_dxtune.h"
#undef printf
#include "dram_sun55i_a523_dxsay.h"

#ifdef REAL_TRAFFIC
/* The bursts on plain memory: what one changed byte does, everywhere */
int main(void)
{
	static const struct dram_para para;
	struct dram_config c = { 10, 15, 1, 1, 1200, 0x84848484, 0xc7c5c4c2, 0x3533302f, 0x48484848 };
	struct dx_tune t = { .para = &para, .config = c, .lanes = 0xf, .half = HALF };
	u32 pat[DX_WORDS] __aligned(16), bad[4] __aligned(16);
	u32 i, n;

	if (posix_memalign((void **)&mem, 4096, 2 * HALF))
		return 1;
	first = c;
	check(dx_errors(&t, DX_STEP_BYTES) == 0, "good memory reads good, a step's test");
	check(dx_errors(&t, DX_LONG_BYTES) == 0, "good memory reads good, the longer test");
	for (n = 0; n < DX_PATTERNS; n++) {
		dx_pattern(pat, n);
		memset(mem, 0x3c, 2 * HALF);
		dx_fill((ulong)mem, pat, DX_STEP_BYTES);
		for (i = 0; i < DX_STEP_BYTES / 4; i++)
			if (((u32 *)mem)[i] != pat[i % DX_WORDS])
				break;
		check(i == DX_STEP_BYTES / 4, "the pattern lands as it is");
		check(mem[DX_STEP_BYTES] == 0x3c, "and no further than its length");
		dx_copy((ulong)mem + HALF, (ulong)mem, DX_STEP_BYTES);
		check(!memcmp(mem, mem + HALF, DX_STEP_BYTES) && mem[HALF + DX_STEP_BYTES] == 0x3c,
		      "the copy is the same, and no longer");
		for (i = 0; i < DX_STEP_BYTES; i++) {
			memset(bad, 0, sizeof(bad));
			mem[i] ^= 0x04;
			dx_compare((ulong)mem, pat, DX_STEP_BYTES, bad);
			mem[i] ^= 0x04;
			if (bad[i / 4 % 4] != 0x04u << (i % 4 * 8) ||
			    (bad[0] | bad[1] | bad[2] | bad[3]) != bad[i / 4 % 4])
				break;
		}
		check(i == DX_STEP_BYTES, "one wrong bit, at any place, is seen in its lane");
	}
	printf("%s\n", fails ? "failed" : "the bursts write, copy and compare as they say");
	return fails != 0;
}
#else

static const struct dram_para para = { 8, 0x07070707, 0x0d0d0d0d, 0x0e0e, 0x80808080, 0x06060606, 0, 0x38000000, 0x802f3333 };
static const struct dram_config today = { 10, 8, 1, 1, 1200, 0x84848484, 0xc7c5c4c2, 0x3533302f, 0x48484848 };
static struct dram_config c;
static struct dx_note note;
static char line[DX_SAY_MAX];

/* A unit whose windows are r (read) and w (write) steps either side of today's */
static void unit(int r, int w)
{
	memset(&U, 0, sizeof(U));
	U.slow = 1500;
	for (int l = 0; l < 4; l++) {
		int rd = (today.tpr12 >> (l * 8)) & 0xff, wr = (today.tpr11 >> (l * 8)) & 0xff;

		U.lo[0][l] = rd - r;
		U.hi[0][l] = rd + r;
		U.lo[1][l] = wr - w;
		U.hi[1][l] = wr + w;
		U.hole[0][l] = U.hole[1][l] = -1;
	}
}

static enum dx_said run(const struct dram_config *from)
{
	c = first = *from;
	inits = sets = other_inits = last_init_moved = 0;
	ns = 0;
	range_bad = foreign = false;
	memset(&note, 0xee, sizeof(note));
	mctl_core_init(&para, &c);
	mctl_dx_tune(&para, &c, &note);
	check(!range_bad, "a read delay past 0x7f never reaches the PHY");
	check(!foreign, "nothing but the two delays changes, on the way or at the end");
	check(note.magic == DX_NOTE_MAGIC && note.sum == dx_note_sum(&note), "the note is whole");
	check(note.tpr11 == c.tpr11 && note.tpr12 == c.tpr12 && now11 == c.tpr11 && now12 == c.tpr12,
	      "the note, the driver and the PHY have the same values");
	check(note.was_tpr11 == from->tpr11 && note.was_tpr12 == from->tpr12, "the note has the configured values");
	check(U.stopped || ns / 1000 < 1100000 + 40000, "the search ends within its second");
	check(sets < 600, "and within the ranges' steps");
	dx_note_say(&note, line);
	return note.said;
}

static bool same(void)
{
	return c.tpr11 == first.tpr11 && c.tpr12 == first.tpr12;
}

int main(void)
{
	unsigned long moved = 0, kept = 0;
	int i, l;

	/* The second place is 4 MiB up, for today's 10 columns and 8 rows */
	mem = calloc(1, (4u << 20) + DX_LONG_BYTES);

	unit(12, 20);
	check(run(&today) == DX_KEPT && same() && !other_inits, "a unit in the middle keeps every value");
	check(strstr(line, " ms; read 23-3b 2f, 24-3c 30, 27-3f 33, 29-41 35; "
		     "write ae-d6 c2, b0-d8 c4, b1-d9 c5, b3-db c7"), "its line");
	printf("  in the middle     %s\n", line);
	check(note.ms > 20 && note.ms < 600, "in well under a second");

	/* The reporter's case: today's read value of a lane at the window's end */
	unit(12, 20);
	U.lo[0][2] = 0x33; U.hi[0][2] = 0x33 + 24;
	check(run(&today) == DX_MOVED && c.tpr12 == 0x353f302f && c.tpr11 == today.tpr11,
	      "a read value at the edge goes to the middle, the other lanes stay");
	printf("  a read edge       %s\n", line);

	unit(12, 20);
	U.lo[1][0] = 0xc2 - 40; U.hi[1][0] = 0xc3;
	check(run(&today) == DX_MOVED && c.tpr11 == 0xc7c5c4ae && c.tpr12 == today.tpr12,
	      "a write value at the edge goes to the middle");
	printf("  a write edge      %s\n", line);

	unit(12, 20);
	U.lo[0][1] = 0x31;
	check(run(&today) == DX_NOW_BAD && same(), "today's values failing the test: they stay");
	printf("  today's bad       %s\n", line);

	unit(12, 20);
	U.lo[1][3] = 0xc6; U.hi[1][3] = 0xcb;
	check(run(&today) == DX_NARROW && same(), "six steps are no window: today's values stay");
	U.lo[1][3] = 0xc6; U.hi[1][3] = 0xcc;
	check(run(&today) != DX_NARROW, "seven are one, as for the vendor");
	printf("  narrow            ");
	unit(3, 2);
	run(&today);
	printf("%s\n", line);

	unit(6, 20);
	U.fuzz = 6;
	check(run(&today) == DX_UNCLEAR && same(), "an edge of good and bad steps: today's values stay");
	printf("  a mixed edge      %s\n", line);
	unit(12, 20);
	U.fuzz = 2;
	check(run(&today) == DX_KEPT, "one good step past the first bad one is still an edge");

	unit(12, 20);
	U.hole[0][0] = 0x2f + 4;
	check(run(&today) == DX_UNCLEAR && same(), "one bad step well inside: today's values stay");
	printf("  a bad step inside %s\n", line);

	unit(12, 20);
	U.lo[0][2] = 0x33;
	U.slow = 20000;
	check(run(&today) == DX_LATE && same(), "a slow unit: the time ends it, today's values stay");
	printf("  too slow          %s\n", line);
	U.stopped = true;
	U.slow = 1500;
	run(&today);
	check(sets < 600, "a clock that stands still: the ranges end it");

	unit(12, 20);
	U.lo[0][2] = 0x33; U.hi[0][2] = 0x33 + 24;
	U.init_fails = true;
	check(run(&today) == DX_FAILED && same() && !last_init_moved, "a setup that fails with the new values: today's again");
	U.init_fails = false;
	U.long_fails = true;
	check(run(&today) == DX_FAILED && same() && !last_init_moved, "a longer test that fails with them: today's again");
	printf("  new values fail   %s\n", line);

	unit(12, 90);
	check(run(&today) == DX_KEPT && same() && strstr(line, "68-ff> c2"), "a window past the range's end: today's value on its side stays");
	printf("  an open end       %s\n", line);
	unit(12, 90);
	for (l = 0; l < 4; l++)
		U.lo[1][l] = ((today.tpr11 >> (l * 8)) & 0xff) - 2;
	check(run(&today) == DX_MOVED && (c.tpr11 & 0xff) == (0xc0 + 0xff) / 2, "but not one at its other end");

	unit(12, 20);
	{
		struct dram_config half = today;

		half.bus_full_width = 0;
		half.cols = 11;
		U.lo[0][1] = 0x30; U.hi[0][1] = 0x30 + 20;
		check(run(&half) == DX_MOVED && c.tpr12 == ((today.tpr12 & 0xffff00ff) | 0x3a00),
		      "a 16-bit bus: its two lanes only");
	}

	/* Units at random: whatever comes out is today's, or the middle */
	for (i = 0; i < 600; i++) {
		enum dx_said said;

		unit(12, 20);
		for (l = 0; l < 4; l++) {
			int rd = (today.tpr12 >> (l * 8)) & 0xff, wr = (today.tpr11 >> (l * 8)) & 0xff;

			U.lo[0][l] = rd - rand32() % 30;
			U.hi[0][l] = rd + rand32() % 30;
			U.lo[1][l] = wr - rand32() % 50;
			U.hi[1][l] = wr + rand32() % 50;
			if (rand32() % 40 == 0)
				U.hole[rand32() % 2][l] = rand32() % 256;
		}
		U.fuzz = rand32() % 4 ? 0 : rand32() % 3;
		U.random = rand32() % 10 ? 0 : 1 << (10 + rand32() % 12);
		said = run(&today);
		check(said == DX_MOVED || same(), "at random: only a clear search changes a value");
		if (said == DX_MOVED)
			moved++;
		else
			kept++;
		for (l = 0; said == DX_MOVED && l < 4; l++) {
			int rd = (c.tpr12 >> (l * 8)) & 0xff, wr = (c.tpr11 >> (l * 8)) & 0xff;
			int rm = (U.lo[0][l] + U.hi[0][l]) / 2, wm = (U.lo[1][l] + (U.hi[1][l] > 255 ? 255 : U.hi[1][l])) / 2;
			int rr = (U.hi[0][l] - U.lo[0][l] + 1) / 8 + 1, wr8 = (U.hi[1][l] - U.lo[1][l] + 1) / 8 + 1;

			check(works(0, l) && works(1, l), "at random: every value in use works");
			check(abs(rd - rm) <= rr && abs(wr - wm) <= wr8, "at random: every value in use is near its middle");
		}
		if (said == DX_KEPT)
			for (l = 0; l < 4; l++)
				check(works(0, l) && works(1, l), "at random: kept values work");
		if (fails > 5)
			break;
	}
	check(moved > 100 && kept > 50, "at random: both ways come up");
	printf("  at random         %lu moved, %lu kept\n", moved, kept);
	printf("%s\n", fails ? "failed" : "every search ended with today's values or the middle of a clear window");
	return fails != 0;
}
#endif
