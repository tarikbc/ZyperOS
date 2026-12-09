/* SPDX-License-Identifier: GPL-3.0-only */
/* The Smart Pro's DX delays kept on its card: the boot loader's own code
 * (dram_sun50i_a133_dxrec.h as plastron/buildroot/board/smartpro/u-boot/
 * patches/0003-a133-dram-dx-record.patch adds it, which
 * tools/smartpro-dxrec-check.sh takes out of the patch) on a made-up unit,
 * card and DRAM:
 *
 *   - the record: one 512-byte sector, its words where the format says, a
 *     zlib CRC-32, packed and read back; every state a sector can be in, and
 *     only an empty or our own sector written over;
 *   - the first start on a card scans and saves; the next ones use the
 *     saved values with no scan and no write, and log so;
 *   - another unit, another SPL or other DRAM values, a damaged or older
 *     record: a scan, saved again;
 *   - a sector that is not ours, a partial scan, scanned values that fail
 *     the check, a card that does not read or keep the write: a scan and no
 *     write;
 *   - saved values that fail the check, or find another size: a scan at once
 *     from where a first start scans, saved over the record when it passes
 *     (my choice, docs/devices/smartpro.md), never when it is partial,
 *     the configured values when it fails too; one scan, never more;
 *   - FEL or another boot place, no chip ID: no card I/O at all.
 *
 *   smartpro-dxrec-check DIR   DIR holds dram_sun50i_a133_dxrec.h */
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

#define CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR 8191

/* What of the driver's types the record's code touches */
struct dram_para {
	u32 clk;
	u32 tpr11;
	u32 tpr12;
};

struct dram_config {
	u8 cols;
	u8 rows;
	u8 ranks;
	bool bus_full_width;
};

/* zlib's CRC-32, as lib/crc32.c (and the A133's crc32 instructions) */
static u32 crc32(u32 crc, const unsigned char *p, unsigned int n)
{
	int k;

	crc = ~crc;
	while (n--) {
		crc ^= *p++;
		for (k = 0; k < 8; k++)
			crc = crc & 1 ? (crc >> 1) ^ 0xedb88320u : crc >> 1;
	}
	return ~crc;
}

/* The serial line, kept to look at */
static char serial[4096];
static int printf_(const char *fmt, ...)
{
	size_t n = strlen(serial);
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsnprintf(serial + n, sizeof(serial) - n, fmt, ap);
	va_end(ap);
	return r;
}
#define printf printf_

/* The unit, its card and its DRAM */
static struct dram_para para = { 792, 0x211b151e, 0x14141312 };

static struct {
	bool from_card;		/* the BROM took SPL from the card's 128 KiB */
	u32 sid[4];
	u32 spl_sum;
	u32 scan11, scan12;	/* what a scan finds on this unit */
	u32 scan_failed;	/* lanes whose window the scan did not find */
	u32 good11, good12;	/* values that pass the check now */
	bool configured_pass;	/* the configured values pass the check */
	bool bss_bad;		/* the configured values fail under BSS */
	unsigned long size;	/* what the check finds */
	unsigned long size_saved;	/* what it finds later, when not 0 */
	bool card_fails, read_fails, write_fails, write_lost;
	u8 sector[512];
} hw;

static struct {
	int scans, checked, configured, cards, reads, writes, core_inits;
	u32 used11, used12;	/* the values the start ends with */
	u32 from11, from12;	/* the values the scan starts from */
	u8 from_cols, from_rows;	/* and the layout it sets up */
	const char *why;	/* what mctl_dx_init_configured() was told */
	ulong us;
} seen;

static void auto_detect_ranks(const struct dram_para *p, struct dram_config *c)
{
	(void)p;
	c->ranks = 1;
	c->bus_full_width = true;
	c->cols = 9;
	c->rows = 14;
}

static void mctl_auto_detect_dram_size(const struct dram_para *p,
				       struct dram_config *c)
{
	(void)p;
	c->cols = 10;
	c->rows = 16;
}

static bool mctl_core_init(const struct dram_para *p, struct dram_config *c)
{
	(void)c;
	seen.core_inits++;
	seen.used11 = p->tpr11;
	seen.used12 = p->tpr12;
	return true;
}

static u32 mctl_dx_scan(struct dram_para *p, const struct dram_config *c)
{
	seen.scans++;
	seen.from11 = p->tpr11;
	seen.from12 = p->tpr12;
	seen.from_cols = c->cols;
	seen.from_rows = c->rows;
	p->tpr11 = hw.scan11;
	p->tpr12 = hw.scan12;
	return hw.scan_failed;
}

static unsigned long mctl_dx_init_checked(const struct dram_para *p,
					  struct dram_config *c)
{
	seen.checked++;
	mctl_auto_detect_dram_size(p, c);
	mctl_core_init(p, c);
	if (c->ranks != 1 || !c->bus_full_width)
		return 0;	/* the ranks auto_detect_ranks() found, kept */
	if (p->tpr11 == hw.good11 && p->tpr12 == hw.good12)
		return hw.size_saved ? hw.size_saved : hw.size;
	if (p->tpr11 == para.tpr11 && p->tpr12 == para.tpr12 &&
	    hw.configured_pass)
		return hw.size;
	return 0;
}

static unsigned long mctl_dx_init_configured(struct dram_config *c,
					     const char *why)
{
	struct dram_para p = para;

	seen.configured++;
	seen.why = why;
	mctl_dx_init_checked(&p, c);
	printf("\nDRAM: configured: %s\nDRAM:", why);
	return hw.size;
}

static ulong timer_get_us(void)
{
	return seen.us += 7000;
}

#include "dram_sun50i_a133_dxrec.h"

/* The card's side, as dram_sun50i_a133.c has it, on the made-up unit */
static enum dxrec_state dxrec_unit(struct dxrec_id *id)
{
	if (!hw.from_card)
		return DXREC_OFF;
	if (!(hw.sid[0] | hw.sid[1] | hw.sid[2] | hw.sid[3]))
		return DXREC_NOID;
	memcpy(id->sid, hw.sid, sizeof(id->sid));
	id->spl_sum = hw.spl_sum;
	id->para_crc = crc32(0, (const unsigned char *)&para, sizeof(para));
	id->clk = para.clk;
	return DXREC_OK;
}

static bool dxrec_bss_ok(const struct dram_config *c)
{
	(void)c;
	return !hw.bss_bad;
}

static void *dxrec_card(void)
{
	seen.cards++;
	return hw.card_fails ? NULL : hw.sector;
}

static bool dxrec_rw(void *card, bool write, struct dxrec *r)
{
	if (card != hw.sector)
		return false;
	if (write) {
		seen.writes++;
		if (hw.write_fails)
			return false;
		if (!hw.write_lost)
			memcpy(hw.sector, r, sizeof(*r));
		return true;
	}
	seen.reads++;
	if (hw.read_fails)
		return false;
	memcpy(r, hw.sector, sizeof(*r));
	return true;
}

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++;				\
	fprintf(stdout, "FAIL %s:%d: ", __FILE__, __LINE__);			\
	fprintf(stdout, __VA_ARGS__); fprintf(stdout, "\n"); } } while (0)

#define SCAN11 0x1a141118u
#define SCAN12 0x15141312u
#define SIZE (1024ul << 20)

/* A Smart Pro that starts from a new card: its scan's values pass */
static void unit(void)
{
	memset(&hw, 0, sizeof(hw));
	hw.from_card = true;
	hw.sid[0] = 0x33806c00;
	hw.sid[1] = 0x0c004814;
	hw.sid[2] = 0x0145830b;
	hw.sid[3] = 0x5c2a12d4;
	hw.spl_sum = 0x5f0a2c41;
	hw.scan11 = hw.good11 = SCAN11;
	hw.scan12 = hw.good12 = SCAN12;
	hw.configured_pass = true;
	hw.size = SIZE;
}

/* One start; its size, the serial line and what it did in seen */
static unsigned long start(void)
{
	struct dram_config c;

	memset(&seen, 0, sizeof(seen));
	memset(&c, 0xa5, sizeof(c));
	serial[0] = 0;
	return mctl_dx_init_saved(&c);
}

static bool said(const char *s)
{
	return strstr(serial, s) != NULL;
}

/* A start that ends as SPL's own "DRAM:" line wants it */
static bool ends_dram(void)
{
	size_t n = strlen(serial);

	return n >= 6 && !strcmp(serial + n - 6, "\nDRAM:");
}

static void sector_rec(struct dxrec *r)
{
	memcpy(r, hw.sector, sizeof(*r));
}

static void the_record(void)
{
	struct dxrec r, z;
	struct dxrec_id id = { { 1, 2, 3, 4 }, 5, 6, 792 }, o;
	const u8 *b = (const u8 *)&r;
	unsigned int i;

	CHECK(sizeof(struct dxrec) == 512, "a record is %zu bytes", sizeof(struct dxrec));
	CHECK(offsetof(struct dxrec, magic) == 0 && offsetof(struct dxrec, version) == 4 &&
	      offsetof(struct dxrec, sid) == 8 && offsetof(struct dxrec, spl_sum) == 0x18 &&
	      offsetof(struct dxrec, para_crc) == 0x1c && offsetof(struct dxrec, clk) == 0x20 &&
	      offsetof(struct dxrec, tpr11) == 0x24 && offsetof(struct dxrec, tpr12) == 0x28 &&
	      offsetof(struct dxrec, size_mb) == 0x2c && offsetof(struct dxrec, crc) == 0x1fc,
	      "the record's words moved");
	CHECK(crc32(0, (const unsigned char *)"123456789", 9) == 0xcbf43926u,
	      "the CRC is not zlib's");
	CHECK(CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR == 8191, "not sector 8191");

	dxrec_pack(&r, &id, SCAN11, SCAN12, 1024);
	CHECK(!memcmp(b, "ZYDX", 4) && b[4] == 1 && !b[5] && !b[6] && !b[7],
	      "the record does not start \"ZYDX\", version 1");
	CHECK(r.crc == crc32(0, b, 0x1fc), "the CRC is not over the 508 bytes before it");
	CHECK(r.tpr11 == SCAN11 && r.tpr12 == SCAN12 && r.size_mb == 1024 && r.clk == 792 &&
	      r.spl_sum == 5 && r.para_crc == 6 && r.sid[3] == 4, "the record does not hold its values");
	for (i = 0; i < DXREC_WORDS - 13; i++)
		CHECK(!r.zero[i], "word %u of the record's spare is not zero", 12 + i);
	CHECK(dxrec_check(&r, &id) == DXREC_OK, "a packed record does not read back");

	memset(&z, 0, sizeof(z));
	CHECK(dxrec_check(&z, &id) == DXREC_EMPTY, "zeros are not an empty sector");
	memset(&z, 0xff, sizeof(z));
	CHECK(dxrec_check(&z, &id) == DXREC_OTHER, "0xff is not someone else's sector");
	z = r; z.magic = 0x30474745;
	CHECK(dxrec_check(&z, &id) == DXREC_OTHER, "another magic is ours");
	z = r; z.tpr12 ^= 0x100;
	CHECK(dxrec_check(&z, &id) == DXREC_TORN, "a changed value passes its CRC");
	z = r; z.crc ^= 1;
	CHECK(dxrec_check(&z, &id) == DXREC_TORN, "a wrong CRC passes");
	dxrec_pack(&z, &id, 0x40141118, SCAN12, 1024);
	CHECK(dxrec_check(&z, &id) == DXREC_TORN, "a delay past DX_DELAY_MAX passes");
	dxrec_pack(&z, &id, SCAN11, SCAN12, 0);
	CHECK(dxrec_check(&z, &id) == DXREC_TORN, "a size of 0 passes");
	z = r; z.version = 2; z.crc = dxrec_crc(&z);
	CHECK(dxrec_check(&z, &id) == DXREC_OLD, "another version is this one");
	o = id; o.sid[0] ^= 1;
	CHECK(dxrec_check(&r, &o) == DXREC_UNIT, "another unit's record is this unit's");
	o = id; o.spl_sum ^= 1;
	CHECK(dxrec_check(&r, &o) == DXREC_SPL, "another SPL's record is this SPL's");
	o = id; o.para_crc ^= 1;
	CHECK(dxrec_check(&r, &o) == DXREC_SPL, "a record from other DRAM values passes");
	o = id; o.clk = 720;
	CHECK(dxrec_check(&r, &o) == DXREC_SPL, "a record from another clock passes");

	CHECK(dxrec_may_write(DXREC_OK) && dxrec_may_write(DXREC_EMPTY) &&
	      dxrec_may_write(DXREC_TORN) && dxrec_may_write(DXREC_OLD) &&
	      dxrec_may_write(DXREC_UNIT) && dxrec_may_write(DXREC_SPL),
	      "an empty sector or one of ours may not be written");
	CHECK(!dxrec_may_write(DXREC_OTHER) && !dxrec_may_write(DXREC_NODRAM) &&
	      !dxrec_may_write(DXREC_UNREAD) && !dxrec_may_write(DXREC_NOID) &&
	      !dxrec_may_write(DXREC_OFF), "a sector not ours, or not read, may be written");
	for (i = 0; i <= DXREC_OFF; i++)
		CHECK(dxrec_why[i] && dxrec_why[i][0], "state %u has no words for the log", i);
}

static void first_and_next(void)
{
	u8 before[512];
	struct dxrec r;
	unsigned long size;
	int i;

	unit();
	size = start();
	CHECK(size == SIZE, "the first start: %lu", size);
	CHECK(seen.scans == 1 && seen.writes == 1, "the first start: %d scans, %d writes",
	      seen.scans, seen.writes);
	CHECK(said("\nDRAM: no saved DX delays, none on the card"), "the first start says: %s", serial);
	CHECK(said("\nDRAM: 792 MHz, dram_tpr11 = 0x1a141118, dram_tpr12 = 0x15141312, scanned ("),
	      "the first start says: %s", serial);
	CHECK(said("\nDRAM: saved to sector 8191"), "the first start says: %s", serial);
	CHECK(ends_dram(), "the first start does not end in \"DRAM:\": %s", serial);
	CHECK(seen.from11 == para.tpr11 && seen.from12 == para.tpr12 && seen.from_cols == 9 &&
	      seen.from_rows == 14, "the first scan starts from 0x%08x 0x%08x, %u columns, %u rows",
	      seen.from11, seen.from12, seen.from_cols, seen.from_rows);
	sector_rec(&r);
	CHECK(r.magic == DXREC_MAGIC && r.tpr11 == SCAN11 && r.tpr12 == SCAN12 &&
	      r.size_mb == 1024 && !memcmp(r.sid, hw.sid, sizeof(r.sid)) &&
	      r.spl_sum == hw.spl_sum, "the sector does not hold the scan's values");

	for (i = 0; i < 3; i++) {
		memcpy(before, hw.sector, sizeof(before));
		size = start();
		CHECK(size == SIZE, "start %d: %lu", i + 2, size);
		CHECK(!seen.scans && !seen.writes && seen.reads == 1 && seen.checked == 1 &&
		      !seen.configured, "start %d: %d scans, %d writes, %d reads, %d checks",
		      i + 2, seen.scans, seen.writes, seen.reads, seen.checked);
		CHECK(seen.used11 == SCAN11 && seen.used12 == SCAN12,
		      "start %d ends on 0x%08x 0x%08x", i + 2, seen.used11, seen.used12);
		CHECK(said("\nDRAM: 792 MHz, dram_tpr11 = 0x1a141118, dram_tpr12 = 0x15141312, saved (") &&
		      !said("no saved") && !said("scanned") && ends_dram(),
		      "start %d says: %s", i + 2, serial);
		CHECK(!memcmp(before, hw.sector, sizeof(before)), "start %d changed the sector", i + 2);
	}
}

/* A start that scans again and saves, from what the card holds */
static void scans_and_saves(const char *what, const char *why)
{
	struct dxrec r;

	start();
	sector_rec(&r);
	CHECK(seen.scans == 1 && seen.writes == 1 && r.tpr11 == hw.scan11 &&
	      !memcmp(r.sid, hw.sid, sizeof(r.sid)) && r.spl_sum == hw.spl_sum &&
	      r.para_crc == crc32(0, (const unsigned char *)&para, sizeof(para)),
	      "%s: %d scans, %d writes", what, seen.scans, seen.writes);
	CHECK(strstr(serial, why) && said("\nDRAM: saved to sector 8191") && ends_dram(),
	      "%s says: %s", what, serial);
	start();
	CHECK(!seen.scans && !seen.writes, "%s, the start after: %d scans, %d writes",
	      what, seen.scans, seen.writes);
}

static void scans_again(void)
{
	unit();
	start();
	hw.sid[2] ^= 0x10;
	hw.scan11 = hw.good11 = 0x1b141117;
	scans_and_saves("the card in another unit", "no saved DX delays, another unit's");

	hw.spl_sum ^= 0x8000;
	scans_and_saves("another boot loader", "no saved DX delays, another boot loader's");

	para.tpr12 = 0x14141412;
	scans_and_saves("other DRAM values", "no saved DX delays, another boot loader's");
	para.tpr12 = 0x14141312;
	start();

	hw.sector[0x24] ^= 0x01;
	scans_and_saves("a damaged record", "no saved DX delays, damaged");

	{
		struct dxrec r;

		sector_rec(&r);
		r.version = 0;
		r.crc = dxrec_crc(&r);
		memcpy(hw.sector, &r, sizeof(r));
	}
	scans_and_saves("an older record", "no saved DX delays, an older format");
}

static void no_write(void)
{
	u8 before[512];
	struct dxrec r;

	/* Someone else's sector: never written over, the card opened once */
	unit();
	memset(hw.sector, 0, sizeof(hw.sector));
	memcpy(hw.sector, "EFI PART", 8);
	memcpy(before, hw.sector, sizeof(before));
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes && seen.cards == 1,
	      "a sector not ours: %d scans, %d writes, %d card starts", seen.scans, seen.writes, seen.cards);
	CHECK(said("no saved DX delays, the sector is not ours") && !said("saved to") && ends_dram(),
	      "a sector not ours says: %s", serial);
	CHECK(!memcmp(before, hw.sector, sizeof(before)), "a sector not ours was written");

	/* A scan that missed a lane's window: used, never saved */
	unit();
	hw.scan_failed = 0x2;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes,
	      "a partial scan: %d scans, %d writes", seen.scans, seen.writes);
	CHECK(said("partly scanned (") && !said("saved to") && ends_dram(), "a partial scan says: %s", serial);
	start();
	CHECK(seen.scans == 1 && !seen.writes, "after a partial scan: %d scans, %d writes",
	      seen.scans, seen.writes);

	/* Scanned values that fail the check: the configured ones, not saved */
	unit();
	hw.good11 = 0;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes && seen.configured == 1 &&
	      seen.why && !strcmp(seen.why, "the scanned values failed the check"),
	      "scanned values that fail: %d scans, %d writes, %d configured", seen.scans,
	      seen.writes, seen.configured);

	/* The card did not read, then or after the scan */
	unit();
	hw.read_fails = true;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes, "a card that does not read: %d writes",
	      seen.writes);
	CHECK(said("no saved DX delays, the card did not read") &&
	      said("\nDRAM: not saved, the card did not read") && ends_dram(),
	      "a card that does not read says: %s", serial);

	unit();
	hw.card_fails = true;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes && !seen.reads,
	      "a card that does not start: %d writes", seen.writes);
	CHECK(said("no saved DX delays, the card did not read"), "a card that does not start says: %s", serial);

	/* The card took the write and kept something else */
	unit();
	hw.write_lost = true;
	CHECK(start() == SIZE && seen.writes == 1, "a lost write: %d writes", seen.writes);
	CHECK(said("\nDRAM: not saved, the card did not keep it") && !said("saved to"),
	      "a lost write says: %s", serial);
	unit();
	hw.write_fails = true;
	start();
	CHECK(said("\nDRAM: not saved, the card did not keep it"), "a failed write says: %s", serial);

	/* The configured values fail under BSS: no card before the scan; saved
	 * once after it, and never written again with the same values */
	unit();
	hw.bss_bad = true;
	CHECK(start() == SIZE && seen.scans == 1 && seen.writes == 1 && seen.cards == 1,
	      "no memory for the card: %d scans, %d writes, %d card starts", seen.scans,
	      seen.writes, seen.cards);
	CHECK(said("no saved DX delays, no memory for the card driver") && said("saved to sector 8191"),
	      "no memory for the card says: %s", serial);
	sector_rec(&r);
	CHECK(r.tpr11 == SCAN11, "no memory for the card: the sector has 0x%08x", r.tpr11);
	start();
	CHECK(seen.scans == 1 && !seen.writes && said("\nDRAM: sector 8191 has these values already"),
	      "no memory for the card, again: %d writes: %s", seen.writes, serial);
}

static void saved_fail(void)
{
	u8 before[512];
	struct dxrec r;

	/* The saved values fail the check (the unit's window moved): a scan at
	 * once, from where a first start scans, saved over the record (my choice,
	 * 2026-12-03); the start after uses the new values */
	unit();
	start();
	hw.scan11 = hw.good11 = 0x1b141118;
	CHECK(start() == SIZE && seen.scans == 1 && seen.writes == 1 && !seen.configured,
	      "saved values that fail: %d scans, %d writes, %d configured", seen.scans,
	      seen.writes, seen.configured);
	CHECK(seen.from11 == para.tpr11 && seen.from12 == para.tpr12 && seen.from_cols == 9 &&
	      seen.from_rows == 14, "the scan after saved values failed starts from 0x%08x 0x%08x, "
	      "%u columns, %u rows", seen.from11, seen.from12, seen.from_cols, seen.from_rows);
	CHECK(said("\nDRAM: 792 MHz, dram_tpr11 = 0x1a141118, dram_tpr12 = 0x15141312, saved, failed the check (") &&
	      said("\nDRAM: 792 MHz, dram_tpr11 = 0x1b141118, dram_tpr12 = 0x15141312, scanned (") &&
	      said("\nDRAM: saved to sector 8191") && !said("no saved DX delays") && ends_dram(),
	      "saved values that fail say: %s", serial);
	sector_rec(&r);
	CHECK(r.magic == DXREC_MAGIC && r.tpr11 == 0x1b141118 && r.tpr12 == SCAN12 && r.size_mb == 1024,
	      "after saved values failed, the sector has 0x%08x 0x%08x", r.tpr11, r.tpr12);
	start();
	CHECK(!seen.scans && !seen.writes && seen.used11 == 0x1b141118 && said(", saved (") &&
	      !said("failed"), "the start after the new scan: %d scans, %d writes: %s", seen.scans,
	      seen.writes, serial);

	/* The new scan misses a lane's window: its values used, never saved;
	 * the record stays, so the next start scans again */
	unit();
	start();
	memcpy(before, hw.sector, sizeof(before));
	hw.scan11 = hw.good11 = 0x1b141118;
	hw.scan_failed = 0x1;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes && seen.used11 == 0x1b141118,
	      "saved values that fail, a partial scan: %d scans, %d writes", seen.scans, seen.writes);
	CHECK(said("partly scanned (") && !said("saved to"), "saved values that fail, a partial scan, say: %s",
	      serial);
	CHECK(!memcmp(before, hw.sector, sizeof(before)),
	      "saved values that fail, a partial scan: the sector changed");

	/* The new scan's values fail the check too: the configured values,
	 * after one scan; nothing written */
	unit();
	start();
	memcpy(before, hw.sector, sizeof(before));
	hw.good11 = 0;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.writes && seen.configured == 1 &&
	      seen.why && !strcmp(seen.why, "the scanned values failed the check"),
	      "saved and scanned values that fail: %d scans, %d writes, %d configured: %s", seen.scans,
	      seen.writes, seen.configured, seen.why ? seen.why : "-");
	CHECK(seen.used11 == para.tpr11, "saved and scanned values that fail end on 0x%08x", seen.used11);
	CHECK(!memcmp(before, hw.sector, sizeof(before)), "saved and scanned values that fail changed the sector");

	/* They pass, but DRAM is another size than when saved: scanned, and
	 * saved with the size found now */
	unit();
	start();
	hw.size_saved = 512ul << 20;
	CHECK(start() == hw.size_saved && seen.scans == 1 && seen.writes == 1 && !seen.configured,
	      "another size: %d scans, %d writes, %d configured", seen.scans, seen.writes, seen.configured);
	sector_rec(&r);
	CHECK(r.size_mb == 512, "another size: the sector says %u MiB", r.size_mb);
	start();
	CHECK(!seen.scans && !seen.writes, "another size, the start after: %d scans, %d writes",
	      seen.scans, seen.writes);
}

static void no_card(void)
{
	/* FEL, eMMC or the card's 8 KiB: no sector read or written */
	unit();
	hw.from_card = false;
	CHECK(start() == SIZE && seen.scans == 1 && !seen.cards && !seen.reads && !seen.writes,
	      "not from the card: %d card starts, %d reads, %d writes", seen.cards, seen.reads, seen.writes);
	CHECK(said("no saved DX delays, not started from the card") && ends_dram(),
	      "not from the card says: %s", serial);
	CHECK(seen.core_inits == 1, "not from the card: %d DRAM setups, one for the card", seen.core_inits);

	unit();
	memset(hw.sid, 0, sizeof(hw.sid));
	CHECK(start() == SIZE && seen.scans == 1 && !seen.cards && !seen.writes,
	      "no chip ID: %d card starts, %d writes", seen.cards, seen.writes);
	CHECK(said("no saved DX delays, no chip ID"), "no chip ID says: %s", serial);
}

int main(void)
{
	the_record();
	first_and_next();
	scans_again();
	no_write();
	saved_fail();
	no_card();
	fprintf(stdout, "smartpro-dxrec: %d failed\n", fails);
	return fails != 0;
}
