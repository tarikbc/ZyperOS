/* SPDX-License-Identifier: GPL-3.0-only */
/* The status marks, DESIGN.md 11.12: the right end of the top bar
 * (src/topbar.h), on the ground and in no shape. My pick in the status
 * lab, 2026-11-04, "the quiet corner".
 *
 * Right to left, all on one row 30 units tall: the battery, the second card
 * being read, the mute switch down, online through a phone, Wi-Fi, a
 * Bluetooth headset on the Brick, File Transfer. The top bar puts the row's
 * right end at x 960 and its top at y 49, and the clock at its left end;
 * STATUS_RIGHT and STATUS_TOP below are the row as this file measures it, at
 * the screen's edge less the inset. The marks are 15 apart and drawn here, as pixels, into one small buffer the
 * launcher turns into a texture when one of them changes - the clock goes
 * past every minute, a mark at most every couple of seconds - and blits each
 * frame. The clock is text and the launcher's (ui_text_tabular).
 *
 * The marks, in a 30-unit row, flat (every measure here is the 24-unit row's
 * of 1.1.2-rc.1 and before, grown a quarter in the next release):
 *   Wi-Fi, 45 wide: a wedge of radius 10 and arcs at 17.5 and 27.5, +-45
 *     degrees about straight up, 5-unit strokes as the volume bar's speaker
 *     waves. Lit parts **text-soft**, unlit **track**. On and not connected,
 *     the whole fan in **text-dim**, crossed by a 5-unit slash cut 4 units
 *     out of it. Off, or no radio: no mark.
 *   Bluetooth, 20 wide: the rune, a 4-unit stroke in **text-soft**.
 *   Online through a phone, 38 wide: two links of a chain and a bar through
 *     them, a 4-unit stroke in **text-soft**.
 *   Battery, 55 wide: a 50x30 body with a 4-unit outline (**frame**) and
 *     **radius-chip** corners, a 4x10 tip, and a fill up to 35x20, at least 5
 *     wide while there is any charge. **text-soft**; **warning**, outline and
 *     fill, at STATUS_BATT_LOW and under off the charger; charging, the fill
 *     in **accent-ink** and a bolt over the body, cut out of what is behind it.
 *     With its charge in it (MENU > Battery Icon > Percentage or Both,
 *     2026-12-11): the fill up to 40x20, the digits cut out of it and in the
 *     outline's ink past its end, the body as wide as the digits and 12 more
 *     ("100"), and on the cable the bolt beside the body, not over it.
 *
 * Plain C, no SDL and no device: tools/status-check.c links this file alone,
 * for the rules (the battery's thresholds, the signal's steps) and for what
 * the marks look like in every state, in both themes. The shapes are drawn
 * by signed distance, antialiased the way src/osdbar.c draws the volume bar;
 * a copy of that idea rather than of its file, which Diatom and portkeys
 * share and which stays the bar's alone. */
#ifndef ZYPEROS_STATUS_H
#define ZYPEROS_STATUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "canvas.h"
#include "design.h"

/* Where the corner stands, in units. */
#define STATUS_RIGHT     (canvas_w - DS_INSET)   /* the battery's right edge */
#define STATUS_TOP       DS_INSET            /* the row's top */
#define STATUS_ROW       30                  /* the row's height (24 until 1.1.2-rc.1) */
#define STATUS_MID       (STATUS_TOP + STATUS_ROW / 2)  /* the clock's capitals */
#define STATUS_GAP       15                  /* between two marks (12 until 1.1.2-rc.1) */

/* The buffer's margin around the marks, in units, so an edge's antialiasing
 * at the row's top or bottom is not cut off: the buffer's top left goes at
 * (left - STATUS_PAD, STATUS_TOP - STATUS_PAD). */
#define STATUS_PAD 1

/* The battery's warnings, in percent, off the charger: low at or under the
 * first, the fill blinking at or under the second. The same numbers as
 * Diatom's disc over a game, so the shelf and a game never disagree. At or
 * under BATT_EMPTY_PCT (below) the device powers off. */
#define STATUS_BATT_LOW      10
#define STATUS_BATT_CRITICAL 5

/* At or below this, off the charger, the device saves a running game and
 * powers off rather than let the PMIC cut it at its own limit, which loses the
 * game's progress since its last save and leaves the card dirty. A starting
 * point, short of measuring where each device's reading sits when it gives
 * out. A worn battery's level can read far over the truth (a Pixel 2 cut out
 * at 43%), so the voltage counts too: under the device's empty voltage it is
 * empty whatever this says (src/battempty.h, the rule the launcher's
 * battery_empty in src/zyperdraw.c and, over a port, tools/portkeys.c go
 * by). */
#define BATT_EMPTY_PCT  2

/* 0 fine or charging, 1 low, 2 critical: what Diatom is sent, and what the
 * battery mark is drawn in. */
int status_batt_level(int pct, bool charging);

/* The fill's width in units for a charge: 0 when there is none, else
 * 35 * pct / 100, rounded, and at least 5, so 1% still shows. */
int status_batt_fill(int pct);

/* Wi-Fi's mark. NONE draws nothing (off, or no radio), IDLE the crossed fan
 * (on, but not connected: no network, or one joined with no address yet),
 * and 1 to 3 that many parts of the fan lit. */
#define STATUS_WIFI_NONE (-1)
#define STATUS_WIFI_IDLE 0
#define STATUS_WIFI_FULL 3

/* The parts lit for a signal in dBm: all three at -60 or better, two to -70,
 * one under. */
int status_wifi_steps(int dbm);

/* The signal in `text`, what `wpa_cli signal_poll` answers ("RSSI=-56" on a
 * line of its own, with LINKSPEED and the rest), in dBm. False when there is
 * none: FAIL from a driver that cannot say, or a level nobody heard. */
bool status_rssi_dbm(const char *text, int *dbm);

/* The battery's charge as the cell writes it: its digits' coverage, one byte
 * a unit, the caller's to draw in its font (this file draws no text). `a` is
 * w x h, a row after a row, 0 to 255; NULL for no number in the cell. `adv`
 * is the digits' advance, which the cell is centred on and grows to fit;
 * `y` is where the mask's top goes, in units from the row's top, so the
 * digits' ink is on the row's middle. */
typedef struct {
	const uint8_t *a;
	int w, h;
	int adv;
	int y;
} status_digits;

/* What the marks show. */
typedef struct {
	int  wifi;       /* STATUS_WIFI_NONE, STATUS_WIFI_IDLE, or 1 to 3 */
	bool bt;         /* a headset connected (the Brick) */
	int  batt;       /* percent, or -1 for no reading and no mark */
	bool charging;   /* on the cable */
	/* On the cable and held off at the charge limit (MENU > Charge Limit):
	 * a plug where the bolt goes. With charging. */
	bool held;
	bool blink_off;  /* critical, and in the second the fill is not drawn */
	/* MENU > Battery Icon > Percentage or Both: the charge in the cell (its
	 * digits, the caller's); `num.a` NULL draws the cell without it */
	status_digits num;
	/* The bolt or the plug beside the cell (num, on the cable) is the
	 * caller's to draw (status_beside_render), its room left empty here:
	 * the top bar glides it on its own (src/topbar.c) */
	bool beside_apart;
	/* Room left of the battery for the time left ("2h 15m"), "On hold" or
	 * "Charged", in units: 0 for none (MENU > Battery Icon > Bars or
	 * Percentage, or no time yet). The caller writes the text there, in the
	 * clock's font, as this file draws no text. */
	int  pct_w;
	/* File Transfer on behind the shelf (My pick, 2026-11-06): its mark,
	 * an arrow up and one down, left of the others; while files move a ring
	 * round it in **track**, filled clockwise from the top in **accent-ink**
	 * as far as the upload on its way (xfer_pct, 0 to 100). Off by default. */
	bool xfer;
	bool xfer_moving;
	int  xfer_pct;
	/* Sync (DESIGN.md 11.83, my pick: And After a Cut):
	 * two arrows round a circle, 24 wide, right of File Transfer's. While
	 * files move (STATUS_SYNC_RING) in **text-soft** in File Transfer's
	 * ring, swept as far as they have (`sync_pct`); after a sync cut short
	 * (STATUS_SYNC_WARN) in **warning**, with no ring, until it finishes.
	 * Never in a game; nothing at rest. */
	int  sync;
	int  sync_pct;
	/* Headphones in the jack (plat_headphones_present, the codec's
	 * SW_HEADPHONE_INSERT), mine, 2026-11-09: a headband and two cups,
	 * 30 wide, a 4-unit stroke as the rune's, in **text-soft**, between the
	 * rune and the fan. Where they are, Audio Channels' Auto plays stereo. */
	bool phones;
	/* Something on the USB port waits for an answer (What did you plug
	 * in?, src/usbpower.h), mine, 2026-11-10: a USB plug in **accent-ink**,
	 * 30 wide, left of the others, so a question answered wrong or put off
	 * shows it can be answered again (MENU > USB Device). */
	bool usb;
	/* System Update downloading or installing behind the screen (MENU >
	 * System Update, 2026-11-11): an arrow down into a tray, in File
	 * Transfer's ring, swept as far as the download, `update_pct` (0 to
	 * 100; 0 the ring's track alone). Right of the USB plug. */
	bool update;
	int  update_pct;
	/* Online through a phone's USB tethering (#481, my pick in the phone
	 * tethering lab, 2026-11-30): the route out to the internet with the
	 * lowest metric is the phone's link. Two links of a chain, 38 wide, a
	 * 4-unit stroke in **text-soft**, right of the fan. */
	bool tether;
	/* The Brick's side switch down (plat_muted), every output silent:
	 * a speaker crossed, 33 wide, a 4-unit stroke as the headphones', in
	 * **text-soft**, between the fan and the battery. #482: "no sound" from
	 * a switch nothing on the screen showed. */
	bool muted;
	/* The second card being read: cardslot reading or checking it, or its
	 * games being listed (DESIGN.md "A second card", 11.12): a microSD
	 * card, filled, its top right corner cut and a notch in its right side,
	 * 25 wide, in **text-soft**, between the mute switch and the battery.
	 * It pulses in steps as the calculating dots fill, a step every
	 * STATUS_CARD2_STEP_MS: `card2_step` 0 to 3 is it at full, two thirds,
	 * a third and two thirds again (status_card2_alpha). */
	bool card2;
	int  card2_step;
	/* Private Network (MENU > Connections, DESIGN.md 11.98), my pick of
	 * three, 2026-12-23: three devices, each joined to both others, 30
	 * wide, directly left of the fan. In **text-soft** connected; in
	 * **track**, as the fan's unlit arcs, while it connects or waits; in
	 * **warning** when it could not or the sign-in ended. */
	int  mesh;
} status_marks;

#define STATUS_MESH_NONE 0
#define STATUS_MESH_WAIT 1
#define STATUS_MESH_LOST 2
#define STATUS_MESH_UP   3

#define STATUS_SYNC_NONE 0
#define STATUS_SYNC_RING 1
#define STATUS_SYNC_WARN 2

/* The card's pulse: a step every 400 ms, as the calculating dots' were */
#define STATUS_CARD2_STEP_MS 400
#define STATUS_CARD2_STEPS   4
/* Its strength at a step, 0 to 1 */
float status_card2_alpha(int step);

/* The battery mark's width and the space between the time left and it */
#define STATUS_BATT_W   55
#define STATUS_PCT_GAP  10
/* The most room the time left may take, in units: "9h 55m" and
 * "9小时55分" are the widest of it, "On hold" and "Charged" in every
 * language under it */
#define STATUS_PCT_MAX  200
/* The charge in the cell: the body is as wide as the digits' advance and
 * this much more (its outline, the fill 1 in from it, and air either side),
 * and never under 50; the cell grows only for "100" */
#define STATUS_NUM_AIR  12
/* ...and on the cable the bolt (or, held at the charge limit, the plug)
 * beside it: this much more room right of the tip, the bolt 16.5 wide in
 * it, at its right end */
#define STATUS_BESIDE   21

/* The battery mark's width in units: STATUS_BATT_W, or with its charge in it
 * the cell grown to its digits and the bolt's room beside it on the cable */
int status_batt_width(const status_marks *m);

/* The fill's width in a cell `body` units wide, its charge in it: 0 when
 * there is none, else (body - 10) * pct / 100, rounded, at least 5 */
int status_cell_fill(int pct, int body);

/* The marks' width in units, gaps between them included: 0 for none, 150
 * for all three, 195 with File Transfer's 30, 45 more with headphones', 45
 * more with a USB plug waiting, 48 more muted, 53 more online through a
 * phone, 45 more with Private Network, and 40 more with the second card being
 * read. */
int status_marks_width(const status_marks *m);
/* The most it can be, for a buffer: 378 for a plug waiting, System Update,
 * File Transfer, the rune, headphones, the fan, the mute switch down and the
 * battery with seven gaps, 45 for Sync's arrows, 45 for Private Network, 53
 * for the phone's link and 40 for the second card with their gaps, the
 * battery's cell grown for its digits (up to 30 more, where "100" takes 4)
 * and the bolt's room beside it, and the room of the time left and its gap */
#define STATUS_MARKS_MAX (378 + 45 + 45 + 53 + 40 + 30 + STATUS_BESIDE + STATUS_PCT_GAP + STATUS_PCT_MAX)

/* The buffer for the marks at `scale` pixels a unit, margin and all. */
void status_marks_size(const status_marks *m, float scale, int *w, int *h);

/* Draws the marks into px, w x h from status_marks_size, `stride` pixels a
 * row, clearing what is there: 0xAARRGGBB, straight alpha, as SDL's blending
 * wants. `theme` is DS_LIGHT or DS_DARK; anything else draws DS_LIGHT. */
void status_marks_render(uint32_t *px, int w, int h, int stride, float scale,
                         int theme, const status_marks *m);

/* The bolt beside the cell with its charge in it, on the cable, or held at
 * the charge limit the plug (`held`), alone: its room, STATUS_BESIDE wide,
 * with STATUS_PAD round it, drawn as status_marks_render draws it there,
 * cleared first. For a caller that draws it apart (beside_apart). */
void status_beside_size(float scale, int *w, int *h);
void status_beside_render(uint32_t *px, int w, int h, int stride, float scale,
                          int theme, bool held);

/* The song's mark, which the top bar draws before the name of the menu
 * music or MP4's song while one plays (src/home.c's home_header): drawn as
 * the marks are, by signed distance at `scale` pixels a unit, into px,
 * STATUS_NOTE x STATUS_ROW units with STATUS_PAD round it, cleared first.
 * Playing, two eighth notes on one beam: heads of radius 3.5, stems and the
 * beam a 3-unit stroke as File Transfer's arrows; paused, the two bars of
 * a pause, 5.5 wide. In **accent-ink** (DESIGN.md 11.12). Mine, 2026-11-09:
 * the filled rectangles and discs it was before looked bad. */
#define STATUS_NOTE 30
void status_note_size(float scale, int *w, int *h);
void status_note_render(uint32_t *px, int w, int h, int stride, float scale,
                        int theme, bool paused);

#endif
