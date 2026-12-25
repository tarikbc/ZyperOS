/* SPDX-License-Identifier: GPL-3.0-only */
/* The shelf's status corner: what src/status.c decides and draws, without a
 * screen.
 *
 *     make check-status
 *
 * The rules first, at their edges: the battery's low and critical warnings
 * (the same 10% and 5% as Diatom's disc over a game) and that the charger
 * silences both; the fill's width, never under 5 while there is any charge;
 * the signal's steps, -60 and -70 dBm; and wpa_cli's signal_poll read for
 * them, a driver that cannot say read as nothing. Then the marks as the
 * status lab draws them, in BOTH themes and from the design tokens, probed
 * where each shape is solid: the fan's lit and unlit parts, the crossed fan
 * of a radio that is on and not connected and the cut around its slash, the
 * Bluetooth rune, the battery's outline, fill and the air between, low in
 * **warning**, critical with its fill gone for the blink's second off, and
 * charging, the fill and bolt in **accent-ink** and the outline cut away
 * around the bolt; the mute switch's crossed speaker, the two links of
 * being online through a phone, and the second card being read, filled, its
 * corner cut and its notch, at its pulse's steps. And where the marks
 * stand: 15 apart, the battery last. Every measure is the 24-unit row's of
 * 1.1.2-rc.1 and before, a quarter larger: the row 30 tall, the battery 55 by 30.
 *
 *   status-check                checks
 *   status-check --pam DIR      also writes the marks it drew as PAM images
 *
 * Links src/status.c and NOT SDL. */
#include "../src/design.h"
#include "../src/status.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static const char *pam_dir;

#define CK(cond, ...) do { snprintf(what, sizeof what, __VA_ARGS__); ck(cond, what); } while (0)

static void dump(const char *name, const uint32_t *px, int w, int h)
{
	char path[512];
	FILE *f;
	int i;

	if (!pam_dir) return;
	snprintf(path, sizeof path, "%s/%s.pam", pam_dir, name);
	if (!(f = fopen(path, "wb"))) return;
	fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
	for (i = 0; i < w * h; i++) {
		unsigned char b[4] = { px[i] >> 16 & 255, px[i] >> 8 & 255, px[i] & 255, px[i] >> 24 };
		fwrite(b, 1, 4, f);
	}
	fclose(f);
}

static void rules(void)
{
	printf("the battery's warnings:\n");
	ck(status_batt_level(100, false) == 0, "full is fine");
	ck(status_batt_level(11, false) == 0, "11% is fine");
	ck(status_batt_level(10, false) == 1, "10% is low");
	ck(status_batt_level(6, false) == 1, "and 6%");
	ck(status_batt_level(5, false) == 2, "5% is critical");
	ck(status_batt_level(0, false) == 2, "and empty");
	ck(status_batt_level(5, true) == 0, "on the charger nothing warns");
	ck(status_batt_level(1, true) == 0, "even at 1%");

	printf("the battery's fill:\n");
	ck(status_batt_fill(0) == 0, "none at 0%");
	ck(status_batt_fill(-1) == 0, "or under");
	ck(status_batt_fill(1) == 5, "5 wide at 1%, so it shows");
	ck(status_batt_fill(9) == 5, "and at 9%");
	ck(status_batt_fill(50) == 18, "half of 35 at 50%");
	ck(status_batt_fill(82) == 29, "29 at 82%");
	ck(status_batt_fill(100) == 35, "35 at 100%");
	ck(status_batt_fill(140) == 35, "and never past it");

	printf("the signal's steps:\n");
	ck(status_wifi_steps(-40) == 3, "-40 dBm is three");
	ck(status_wifi_steps(-60) == 3, "and -60");
	ck(status_wifi_steps(-61) == 2, "-61 is two");
	ck(status_wifi_steps(-70) == 2, "and -70");
	ck(status_wifi_steps(-71) == 1, "-71 is one");
	ck(status_wifi_steps(-95) == 1, "and -95, still connected");

	printf("wpa_cli signal_poll:\n");
	{
		int dbm = 0;

		ck(status_rssi_dbm("RSSI=-56\nLINKSPEED=72\nNOISE=9999\nFREQUENCY=2437\n", &dbm) &&
		   dbm == -56, "RSSI=-56 is -56 dBm");
		dbm = 0;
		ck(status_rssi_dbm("LINKSPEED=150\nRSSI=-71\nAVG_RSSI=-70\n", &dbm) && dbm == -71,
		   "RSSI on any line, and not AVG_RSSI");
		ck(status_rssi_dbm("AVG_RSSI=-40\nRSSI=-63\n", &dbm) && dbm == -63,
		   "even when AVG_RSSI comes first");
		ck(!status_rssi_dbm("FAIL\n", &dbm), "a driver that cannot say gives FAIL, and no signal");
		ck(!status_rssi_dbm("RSSI=-9999\n", &dbm), "nor a level nobody heard");
		ck(!status_rssi_dbm("RSSI=0\n", &dbm), "nor zero");
		ck(!status_rssi_dbm("RSSI=\n", &dbm), "nor nothing");
		ck(!status_rssi_dbm("", &dbm), "an empty answer is none");
		ck(!status_rssi_dbm(NULL, &dbm), "and so is no answer");
	}
}

/* ---- the marks, drawn ------------------------------------------------------ */

/* room for the widest row drawn here: the fan, the link and the battery */
static uint32_t px[(STATUS_PAD * 2 + 200) * (STATUS_PAD * 2 + STATUS_ROW)];
static int pw, ph;

static void draw(const status_marks *m, int theme, const char *name)
{
	status_marks_size(m, 1.0f, &pw, &ph);
	if ((size_t)pw * ph > sizeof px / sizeof px[0]) { pw = ph = 0; return; }
	status_marks_render(px, pw, ph, pw, 1.0f, theme, m);
	dump(name, px, pw, ph);
}

/* The pixel whose center is at (x, y) units in the mark that starts x0 units
 * into the row: x and y end in .5, the middle of a pixel at scale 1. */
static uint32_t at(int x0, float x, float y)
{
	int i = STATUS_PAD + x0 + (int)x, j = STATUS_PAD + (int)y;

	if (i < 0 || j < 0 || i >= pw || j >= ph) return 0;
	return px[j * pw + i];
}

static int is(uint32_t p, ds_rgb c)
{
	return p >> 24 == 255 && (p >> 16 & 255) == c.r && (p >> 8 & 255) == c.g &&
	       (p & 255) == c.b;
}

static int clear(uint32_t p) { return p >> 24 == 0; }

/* Two strokes of a digit, as the cell's digits come (status_digits): a mask
 * 25 wide and 16 tall, its top at y 7, its ink in columns 3 to 7 and 16 to
 * 20, so in a 50-unit body (left at 12) at x 15 to 19 and 28 to 32 */
static uint8_t two[25 * 16];

static status_digits digits(int adv)
{
	int x, y;

	for (y = 0; y < 16; y++)
		for (x = 0; x < 25; x++)
			two[y * 25 + x] = (x >= 3 && x <= 7) || (x >= 16 && x <= 20) ? 255 : 0;
	return (status_digits){ two, 25, 16, adv, 7 };
}

/* MENU > Battery Icon > Percentage and Both (2026-12-11): the charge in the
 * cell, the digits cut out of the fill and in the outline's ink past its
 * end, the cell grown for 100, the bolt beside it on the cable, all of it
 * in warning when low */
static void cell(int theme)
{
	const ds_theme *th = &DS_THEME[theme];
	char name[64], what[160];
	status_marks m;
	const char *t = theme ? "dark" : "light";

	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82, .num = digits(25) };
	snprintf(name, sizeof name, "%s-cell82", t);
	draw(&m, theme, name);
	CK(status_batt_width(&m) == 55 && pw == STATUS_PAD * 2 + 55,
	   "82%% in the cell: the mark is 55 wide, as without it (%d)", pw);
	CK(ph == STATUS_PAD * 2 + 30, "and the row is 30 tall (%d)", ph);
	CK(is(at(0, 1.5, 15.5), th->text_soft) && is(at(0, 52.5, 15.5), th->text_soft),
	   "the outline and the tip in text-soft");
	CK(clear(at(0, 4.5, 15.5)), "the fill 1 in from the outline");
	CK(is(at(0, 6.5, 15.5), th->text_soft) && is(at(0, 10.5, 5.5), th->text_soft) &&
	   is(at(0, 10.5, 24.5), th->text_soft), "the fill 20 tall, 5 to 25");
	CK(clear(at(0, 10.5, 4.5)) && clear(at(0, 10.5, 25.5)), "and no taller");
	CK(clear(at(0, 17.5, 15.5)) && clear(at(0, 30.5, 15.5)),
	   "the digits cut out of the fill, the ground through them");
	CK(is(at(0, 24.5, 15.5), th->text_soft), "the fill between them");
	CK(is(at(0, 37.5, 15.5), th->text_soft) && clear(at(0, 39.5, 15.5)),
	   "the fill to 38, 33 of 40 at 82%%");
	CK(status_cell_fill(82, 50) == 33 && status_cell_fill(1, 50) == 5 && status_cell_fill(0, 50) == 0 &&
	   status_cell_fill(100, 55) == 45 && status_cell_fill(150, 50) == 40,
	   "the fill: the body less 10, at least 5 while there is any charge");

	m.batt = 30;
	snprintf(name, sizeof name, "%s-cell30", t);
	draw(&m, theme, name);
	CK(clear(at(0, 15.5, 15.5)) && clear(at(0, 16.5, 15.5)),
	   "30%%: a digit cut out of the fill where it is over it");
	CK(is(at(0, 18.5, 15.5), th->text_soft), "and in the outline's ink past the fill's end");
	CK(is(at(0, 30.5, 15.5), th->text_soft), "the other digit, past it, in the outline's ink");
	CK(clear(at(0, 24.5, 15.5)) && clear(at(0, 38.5, 15.5)), "air where neither is");

	m.batt = 100;
	m.num = digits(40);
	snprintf(name, sizeof name, "%s-cell100", t);
	draw(&m, theme, name);
	CK(status_batt_width(&m) == 57 && pw == STATUS_PAD * 2 + 57,
	   "100%%: the cell grows to its digits and 12 more, 57 with the tip (%d)", pw);
	CK(is(at(0, 49.5, 15.5), th->text_soft), "its outline at 48 to 52");
	CK(is(at(0, 55.5, 15.5), th->text_soft), "and the tip at 53 to 57");
	CK(is(at(0, 45.5, 15.5), th->text_soft), "the fill to 47, the body less 10 (42 wide)");
	CK(is(at(0, 8.5, 15.5), th->text_soft) && clear(at(0, 9.5, 15.5)),
	   "the digits centred: their mask's left at 6");
	m.num = digits(38);
	CK(status_batt_width(&m) == 55, "under 39 of digits the cell stays 50 (55 with the tip)");
	m.num = digits(39);
	CK(status_batt_width(&m) == 56, "39 of digits: the cell 51 (56 with the tip)");

	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 46, .charging = true, .num = digits(25) };
	snprintf(name, sizeof name, "%s-cell-charging", t);
	draw(&m, theme, name);
	CK(status_batt_width(&m) == 55 + STATUS_BESIDE && pw == STATUS_PAD * 2 + 55 + STATUS_BESIDE,
	   "charging: the bolt's room beside the cell, %d more (%d)", STATUS_BESIDE, pw);
	CK(is(at(0, 6.5, 15.5), th->accent_ink), "the fill in accent-ink");
	CK(clear(at(0, 17.5, 15.5)), "the digits cut out of it");
	CK(is(at(0, 30.5, 15.5), th->text_soft), "past it, the digits in text-soft, not warning");
	CK(is(at(0, 19.5, 27.5), th->text_soft) && is(at(0, 30.5, 1.5), th->text_soft),
	   "the outline whole: no bolt over the cell");
	CK(is(at(0, 67.5, 15.5), th->accent_ink), "the bolt beside it, in accent-ink");
	CK(clear(at(0, 57.5, 15.5)), "air between the tip and the bolt");
	CK(clear(at(0, 67.5, 2.5)) && clear(at(0, 67.5, 27.5)), "the bolt 23 tall, on the row's middle");
	m.held = true;
	snprintf(name, sizeof name, "%s-cell-held", t);
	draw(&m, theme, name);
	CK(is(at(0, 67.5, 14.5), th->text), "held at the charge limit: the plug beside it, in text");
	CK(is(at(0, 6.5, 15.5), th->accent_ink), "the fill still in accent-ink");
	/* The same bolt and plug drawn apart (status_beside_render), for the top
	 * bar's glide: pixel for pixel what the mark draws in its room, and the
	 * room empty in the mark when it is apart */
	{
		static uint32_t bp[(STATUS_PAD * 2 + STATUS_BESIDE) * (STATUS_PAD * 2 + STATUS_ROW)];
		int bw, bh, x, y, k, same = 1, empty = 1;

		status_beside_size(1.0f, &bw, &bh);
		for (k = 0; k < 2; k++) {
			m.held = k == 1;
			draw(&m, theme, "scratch");
			status_beside_render(bp, bw, bh, bw, 1.0f, theme, m.held);
			/* from the room's own left: the margin before it is the tip's */
			for (y = 0; y < bh; y++)
				for (x = STATUS_PAD; x < bw; x++)
					if (bp[y * bw + x] != px[y * pw + (pw - bw) + x]) same = 0;
			m.beside_apart = true;
			draw(&m, theme, "scratch");
			for (y = 0; y < bh; y++)
				for (x = STATUS_PAD + 1; x < bw; x++)
					if (!clear(px[y * pw + (pw - bw) + x])) empty = 0;
			CK(pw == STATUS_PAD * 2 + 55 + STATUS_BESIDE, "apart, the room is still kept (%d)", pw);
			m.beside_apart = false;
		}
		CK(same, "the bolt and the plug drawn apart are the mark's own, pixel for pixel");
		CK(empty, "and drawn apart, the mark leaves their room empty");
	}
	m.held = false;
	m.batt = 4;
	draw(&m, theme, "scratch");
	CK(is(at(0, 1.5, 15.5), th->text_soft) && is(at(0, 30.5, 15.5), th->text_soft),
	   "4%% on the cable does not warn: outline and digits text_soft");

	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 9, .num = digits(25) };
	snprintf(name, sizeof name, "%s-cell9", t);
	draw(&m, theme, name);
	CK(is(at(0, 1.5, 15.5), th->warning) && is(at(0, 52.5, 15.5), th->warning),
	   "9%%: the outline and the tip in warning");
	CK(is(at(0, 6.5, 15.5), th->warning), "the fill, 5 wide, in warning");
	CK(is(at(0, 17.5, 15.5), th->warning) && is(at(0, 30.5, 15.5), th->warning),
	   "and the digits in warning: all of it red");
	CK(clear(at(0, 24.5, 15.5)), "air between them");
	m.batt = 4;
	m.blink_off = true;
	snprintf(name, sizeof name, "%s-cell4-off", t);
	draw(&m, theme, name);
	CK(clear(at(0, 6.5, 15.5)), "critical, blink off: the fill is gone");
	CK(is(at(0, 17.5, 15.5), th->warning) && is(at(0, 1.5, 15.5), th->warning),
	   "the digits and the outline stay, in warning");
	m.blink_off = false;
	draw(&m, theme, "scratch");
	CK(is(at(0, 6.5, 15.5), th->warning), "blink on: the fill is back");

	/* The time left before it, 10 from the cell, and the marks 15 before that */
	m = (status_marks){ .wifi = 3, .batt = 82, .num = digits(25), .pct_w = 62 };
	CK(status_marks_width(&m) == 45 + 15 + 62 + 10 + 55, "the fan, the time's room and the cell");
	draw(&m, theme, "scratch");
	CK(is(at(45 + 15 + 62 + 10, 1.5, 15.5), th->text_soft), "the cell 10 after the time's room");
	CK(clear(at(45 + 15, 31.5, 15.5)), "the room is the caller's, empty here");
	m.charging = true;
	CK(status_marks_width(&m) == 45 + 15 + 62 + 10 + 55 + STATUS_BESIDE, "and the bolt's room after the cell");

	/* With no number the mark is the 55 it was, on the cable too */
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 100, .charging = true };
	CK(status_batt_width(&m) == 55, "without the number: 55, the bolt over the cell");
}

static void marks(int theme)
{
	const ds_theme *th = &DS_THEME[theme];
	char name[64], what[160];
	status_marks m;
	int k, x0;

	printf("the marks, %s:\n", th->name);


	/* Wi-Fi alone first, so it starts at 0 */
	for (k = 1; k <= 3; k++) {
		m = (status_marks){ .wifi = k, .batt = -1 };
		snprintf(name, sizeof name, "%s-wifi%d", theme ? "dark" : "light", k);
		draw(&m, theme, name);
		CK(pw == STATUS_PAD * 2 + 45, "Wi-Fi alone is 45 wide (%d)", pw);
		CK(is(at(0, 22.5, 25.5), th->text_soft), "%d step(s): the wedge is lit, text-soft", k);
		CK(is(at(0, 22.5, 12.5), k >= 2 ? th->text_soft : th->track),
		   "%d step(s): the inner arc is %s", k, k >= 2 ? "lit" : "track");
		CK(is(at(0, 22.5, 2.5), k >= 3 ? th->text_soft : th->track),
		   "%d step(s): the outer arc is %s", k, k >= 3 ? "lit" : "track");
		CK(clear(at(0, 22.5, 17.5)), "%d step(s): air between the wedge and the arc", k);
		CK(is(at(0, 6.5, 7.5), k >= 3 ? th->text_soft : th->track),
		   "%d step(s): the outer arc near its left end", k);
	}
	m = (status_marks){ .wifi = STATUS_WIFI_IDLE, .batt = -1 };
	draw(&m, theme, theme ? "dark-wifi-idle" : "light-wifi-idle");
	CK(is(at(0, 22.5, 25.5), th->text_dim), "not connected: the wedge in text-dim");
	CK(is(at(0, 22.5, 2.5), th->text_dim), "and the outer arc");
	CK(is(at(0, 8.5, 3.5), th->text_dim), "crossed by the slash");
	CK(clear(at(0, 6.5, 7.5)), "which is cut out of the fan around it");
	m.wifi = STATUS_WIFI_NONE;
	CK(status_marks_width(&m) == 0, "off: no mark at all");

	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .bt = true, .batt = -1 };
	draw(&m, theme, theme ? "dark-bt" : "light-bt");
	CK(pw == STATUS_PAD * 2 + 20, "Bluetooth alone is 20 wide (%d)", pw);
	CK(is(at(0, 9.5, 15.5), th->text_soft), "the rune's stem, text-soft");
	CK(is(at(0, 16.5, 8.5), th->text_soft), "and its upper corner");
	CK(clear(at(0, 1.5, 15.5)), "and nothing beside it");

	/* the battery alone: it starts at 0 */
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82 };
	draw(&m, theme, theme ? "dark-batt82" : "light-batt82");
	CK(pw == STATUS_PAD * 2 + 55, "the battery alone is 55 wide (%d)", pw);
	CK(ph == STATUS_PAD * 2 + 30, "and 30 tall (%d)", ph);
	CK(is(at(0, 1.5, 15.5), th->text_soft), "82%%: the outline, text-soft");
	CK(is(at(0, 53.5, 15.5), th->text_soft), "the tip");
	CK(clear(at(0, 5.5, 15.5)), "air between the outline and the fill");
	CK(is(at(0, 21.5, 15.5), th->text_soft), "the fill");
	CK(clear(at(0, 40.5, 15.5)), "and air past it, 29 of 35");

	m.batt = 9;
	draw(&m, theme, theme ? "dark-batt9" : "light-batt9");
	CK(is(at(0, 1.5, 15.5), th->warning), "9%%: the outline in warning");
	CK(is(at(0, 53.5, 15.5), th->warning), "and the tip");
	CK(is(at(0, 9.5, 15.5), th->warning), "and the fill, 5 wide");
	CK(clear(at(0, 13.5, 15.5)), "and no wider");

	m.batt = 4;
	m.blink_off = true;
	draw(&m, theme, theme ? "dark-batt4-off" : "light-batt4-off");
	CK(is(at(0, 1.5, 15.5), th->warning), "critical, blink off: the outline stays");
	CK(clear(at(0, 9.5, 15.5)), "and the fill is gone");
	m.blink_off = false;
	draw(&m, theme, theme ? "dark-batt4-on" : "light-batt4-on");
	CK(is(at(0, 9.5, 15.5), th->warning), "blink on: the fill is back");

	m.batt = 46;
	m.charging = true;
	draw(&m, theme, theme ? "dark-charging" : "light-charging");
	CK(is(at(0, 1.5, 15.5), th->text_soft), "charging: the outline text-soft, not warning");
	CK(is(at(0, 10.5, 15.5), th->accent_ink), "the fill in accent-ink");
	CK(is(at(0, 30.5, 14.5), th->accent_ink), "and the bolt over the empty part");
	CK(clear(at(0, 19.5, 27.5)), "with the outline cut away around it");
	m.charging = false;
	draw(&m, theme, "scratch");
	CK(is(at(0, 19.5, 27.5), th->text_soft), "where off the charger the outline is whole");
	CK(clear(at(0, 30.5, 14.5)), "and there is no bolt");
	m.batt = 4;
	m.charging = true;
	CK(status_batt_level(m.batt, m.charging) == 0, "4%% on the charger does not warn");
	draw(&m, theme, "scratch");
	CK(is(at(0, 1.5, 15.5), th->text_soft), "so its outline is text-soft");

	cell(theme);

	/* all of them: Bluetooth, Wi-Fi, the battery, 15 apart */
	m = (status_marks){ .wifi = 3, .bt = true, .batt = 82 };
	draw(&m, theme, theme ? "dark-all" : "light-all");
	CK(status_marks_width(&m) == 20 + 15 + 45 + 15 + 55, "all three are 150 wide");
	x0 = 20 + 15;
	CK(is(at(x0, 22.5, 25.5), th->text_soft), "Wi-Fi 15 after the rune");
	x0 += 45 + 15;
	CK(is(at(x0, 1.5, 15.5), th->text_soft), "and the battery 15 after Wi-Fi");
	CK(is(at(x0, 53.5, 15.5), th->text_soft), "its tip at the row's right end");
	CK(clear(at(0, 27.5, 15.5)), "nothing in a gap");

	/* Private Network: three devices, each joined to both others, 30 wide,
	 * directly left of the fan and right of the headphones; in text-soft
	 * connected, unlit while it connects, in warning when it is lost */
	m = (status_marks){ .wifi = 3, .phones = true, .batt = -1, .mesh = STATUS_MESH_UP };
	draw(&m, theme, theme ? "dark-mesh" : "light-mesh");
	CK(status_marks_width(&m) == 30 + 15 + 30 + 15 + 45, "headphones, the network and the fan are 135 wide");
	x0 = 30 + 15;
	CK(is(at(x0, 15.5, 6.5), th->text_soft), "the device at the top, in text-soft");
	CK(is(at(x0, 5.5, 24.5), th->text_soft) && is(at(x0, 24.5, 24.5), th->text_soft), "and the two under it");
	CK(is(at(x0, 10.5, 14.5), th->text_soft) && is(at(x0, 19.5, 14.5), th->text_soft) &&
	   is(at(x0, 15.5, 24.5), th->text_soft), "joined, each to both others");
	CK(clear(at(x0, 15.5, 18.5)), "air between them");
	CK(clear(at(x0, 37.5, 15.5)), "nothing in the gap");
	CK(is(at(x0 + 30 + 15, 22.5, 25.5), th->text_soft), "the fan 15 after it");
	m.mesh = STATUS_MESH_WAIT;
	draw(&m, theme, theme ? "dark-mesh-wait" : "light-mesh-wait");
	CK(is(at(x0, 15.5, 6.5), th->track), "unlit while it connects");
	m.mesh = STATUS_MESH_LOST;
	draw(&m, theme, theme ? "dark-mesh-lost" : "light-mesh-lost");
	CK(is(at(x0, 15.5, 6.5), th->warning), "in warning when it is lost");
	m.mesh = STATUS_MESH_NONE;
	CK(status_marks_width(&m) == 30 + 15 + 45, "off: no mark and no room");

	/* every mark at once, the longest time left and a full battery on the
	 * cable: the top bar's buffer (STATUS_MARKS_MAX) holds it, for it draws
	 * no mark at all when it does not */
	m = (status_marks){ .wifi = 3, .bt = true, .batt = 100, .charging = true, .num = digits(38), .pct_w = STATUS_PCT_MAX,
	                    .xfer = true, .sync = STATUS_SYNC_RING, .phones = true, .usb = true, .update = true,
	                    .tether = true, .muted = true, .card2 = true, .mesh = STATUS_MESH_UP };
	CK(status_marks_width(&m) <= STATUS_MARKS_MAX, "every mark at once is %d wide, over %d", status_marks_width(&m), STATUS_MARKS_MAX);

	/* the mute switch down: the crossed speaker between the fan and the
	 * battery, 33 wide, in text-soft, and the battery 15 after it */
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82, .muted = true };
	draw(&m, theme, theme ? "dark-muted" : "light-muted");
	CK(status_marks_width(&m) == 33 + 15 + 55, "muted and the battery are 103 wide");
	CK(is(at(0, 5.5, 15.5), th->text_soft), "the speaker's body in text-soft");
	CK(is(at(0, 14.5, 15.5), th->text_soft), "and its cone");
	CK(is(at(0, 26.5, 14.5), th->text_soft), "the cross where the waves would be");
	CK(clear(at(0, 26.5, 5.5)), "nothing over the cross");
	CK(clear(at(0, 40.5, 15.5)), "nothing in the gap");
	CK(is(at(33 + 15, 1.5, 15.5), th->text_soft), "the battery 15 after it");
	m.muted = false;
	CK(status_marks_width(&m) == 55, "not muted: no mark and no room");

	/* online through a phone (#481): two links of a chain and the bar
	 * through them, 38 wide, in text-soft, the battery 15 after; right of
	 * the fan when both are there */
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82, .tether = true };
	draw(&m, theme, theme ? "dark-tether" : "light-tether");
	CK(status_marks_width(&m) == 38 + 15 + 55, "the link and the battery are 108 wide");
	CK(is(at(0, 5, 15), th->text_soft), "the left link's curve in text-soft");
	CK(is(at(0, 13, 9), th->text_soft) && is(at(0, 13, 20), th->text_soft), "and its two arms");
	CK(is(at(0, 32, 15), th->text_soft), "the right link's curve");
	CK(is(at(0, 24, 9), th->text_soft) && is(at(0, 24, 20), th->text_soft), "and its arms");
	CK(is(at(0, 19, 15), th->text_soft), "the bar through the middle");
	CK(clear(at(0, 9, 15)) && clear(at(0, 28, 15)), "air inside each link");
	CK(clear(at(0, 19, 9)) && clear(at(0, 19, 20)), "air between the arms");
	CK(clear(at(0, 19, 3)) && clear(at(0, 19, 27)), "nothing over or under it");
	CK(clear(at(0, 45, 15.5f)), "nothing in the gap");
	CK(is(at(38 + 15, 1.5, 15.5), th->text_soft), "the battery 15 after it");
	m.wifi = 3;
	CK(status_marks_width(&m) == 45 + 15 + 38 + 15 + 55, "the fan, the link and the battery");
	draw(&m, theme, "scratch");
	CK(is(at(45 + 15, 5, 15), th->text_soft), "the link 15 after the fan");
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82 };
	CK(status_marks_width(&m) == 55, "not online through a phone: no mark and no room");

	/* the second card being read: a card, filled, 25 wide, in text-soft
	 * at its pulse's step, between the mute switch and the battery */
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82, .card2 = true };
	draw(&m, theme, theme ? "dark-card2" : "light-card2");
	CK(status_marks_width(&m) == 25 + 15 + 55, "the card and the battery are 95 wide");
	CK(is(at(0, 10, 15), th->text_soft), "the card filled, in text-soft");
	CK(is(at(0, 6, 4), th->text_soft) && is(at(0, 6, 26), th->text_soft), "from its top to its foot");
	CK(clear(at(0, 21.5f, 3.5f)), "its top right corner cut");
	CK(clear(at(0, 21.5f, 15)), "the notch in its right side");
	CK(is(at(0, 20, 22), th->text_soft) && is(at(0, 20, 9), th->text_soft), "and its side above and under the notch");
	CK(clear(at(0, 32, 15.5f)), "nothing in the gap");
	CK(is(at(25 + 15, 1.5, 15.5), th->text_soft), "the battery 15 after it");
	m.card2_step = 2;
	draw(&m, theme, "scratch");
	CK((at(0, 10, 15) >> 24) < 120 && (at(0, 10, 15) >> 24) > 60, "its pulse at a third at step 2");
	m.card2_step = 4;
	draw(&m, theme, "scratch");
	CK(is(at(0, 10, 15), th->text_soft), "and full again after four steps");
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82, .muted = true, .card2 = true };
	draw(&m, theme, "scratch");
	CK(is(at(33 + 15, 10, 15), th->text_soft),
	   "the card 15 after the mute switch");
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = 82 };
	CK(status_marks_width(&m) == 55, "no second card read: no mark and no room");
}

static void layout(void)
{
	status_marks m;
	int w, h;

	printf("where they stand:\n");
	m = (status_marks){ .wifi = STATUS_WIFI_NONE, .batt = -1 };
	ck(status_marks_width(&m) == 0, "no marks, no width");
	m.batt = 50;
	ck(status_marks_width(&m) == 55, "the battery alone, 55");
	m.wifi = 2;
	ck(status_marks_width(&m) == 45 + 15 + 55, "Wi-Fi and the battery, 115");
	m.wifi = STATUS_WIFI_NONE;
	m.bt = true;
	ck(status_marks_width(&m) == 20 + 15 + 55, "Bluetooth and the battery, 90");
	m.batt = -1;
	ck(status_marks_width(&m) == 20, "Bluetooth alone, 20");
	m = (status_marks){ .wifi = 3, .bt = true, .batt = 100 };
	status_marks_size(&m, 0.625f, &w, &h);
	ck(w == 95 && h == 20, "at the Pixel 2's 0.625 the buffer is 95 by 20");
	ck(STATUS_RIGHT == 1000 && STATUS_TOP == 24 && STATUS_MID == 39,
	   "the row ends at x 1000, from y 24, its middle on 39");
	ck(STATUS_ROW == 30, "the row is 30 tall, a quarter over the 24 it was");
	ck(STATUS_GAP == 15, "marks 15 apart, a quarter over the 12 the lab drew");
	ck(STATUS_BATT_W == 55 && STATUS_PCT_GAP == 10 && STATUS_PCT_MAX == 200,
	   "the battery 55 wide, 10 from its words, which have 200");
	/* the same marks at the old measures' scale, a quarter smaller, are the
	 * old row: one a unit here is 0.8 of one there */
	m = (status_marks){ .wifi = 3, .bt = true, .batt = 82 };
	status_marks_size(&m, 0.8f, &w, &h);
	ck(w == 122 && h == 26, "at 0.8 a unit the corner is the size it was: 120 wide, 24 tall, and the margin");

	/* a theme from a file another process wrote may be anything */
	{
		uint32_t a[sizeof px / sizeof px[0]];

		m = (status_marks){ .wifi = 1, .batt = 9 };
		status_marks_size(&m, 1.0f, &w, &h);
		status_marks_render(a, w, h, w, 1.0f, 7, &m);
		status_marks_render(px, w, h, w, 1.0f, DS_LIGHT, &m);
		ck(!memcmp(a, px, (size_t)w * h * sizeof a[0]), "a theme out of range draws Beard");
	}
}

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "--pam")) pam_dir = argv[2];
	rules();
	marks(DS_LIGHT);
	marks(DS_DARK);
	layout();
	if (fails) { printf("\n%d status check(s) failed\n", fails); return 1; }
	printf("\nok: the corner's rules hold and its marks are drawn as the lab drew them\n");
	return 0;
}
