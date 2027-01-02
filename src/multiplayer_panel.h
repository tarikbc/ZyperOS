/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MULTIPLAYER_PANEL_H
#define ZYPEROS_MULTIPLAYER_PANEL_H

#include "app.h"
#include "menumotion.h"
#include "menu.h"

/* The room and the list of games share File Transfer's page geometry.
 * Carry all content, including the art state, in the closing snapshot. What is
 * above MP_TIME_SHIFT is the ring's time (COUNT) or the bar's part of
 * MP_BAR_FULL (BAR). LOST is the other handheld gone: MP_ART says by which way,
 * the rows from MP_FIRST are the answers, each with its drawing's name. HELD is
 * this game standing still for the other one, which is lit with LIVE; with LOST
 * too it stands still for the link. */
enum {
	MP_PAGE_ROOMS = 1, MP_PAGE_LIVE = 2, MP_PAGE_WARN = 4, MP_PAGE_PHONE = 8,
	MP_PAGE_WAIT = 16, MP_PAGE_PRIVATE = 32, MP_PAGE_COUNT = 64, MP_PAGE_SINGLE = 128,
	MP_PAGE_BAR = 256, MP_PAGE_LOST = 512, MP_PAGE_HELD = 1024, MP_TIME_SHIFT = 11
};
enum { MP_BAR_FULL = 1000 };
enum { MP_HEAD, MP_GAME, MP_NOTE, MP_ART, MP_GUEST, MP_FIRST };
void multiplayer_panel(app *a, const char *heading, const menu_row *rows, int n,
                       int sel, unsigned look, mm_pose pose);
void multiplayer_panel_fresh(void);
/* This game stands still for the other handheld, and goes on by itself:
 * `status` says so and `line` what lets it go on, and X is Quit. `there`: its
 * game is in the match too, and paused. */
void multiplayer_panel_held(app *a, const char *status, const char *line, bool cable, bool there);
/* And while the link between the two is broken, which can mend by itself: what
 * was between them, as on the page that asks (MP_PAGE_LOST), what to do, and no
 * answers. `left`: the seconds that the match waits for it. */
void multiplayer_panel_away(app *a, bool cable, unsigned left);
/* "Link lost", and how long the match waits for it yet */
void multiplayer_lost_line(char *out, size_t n, unsigned left);
#ifdef ZYPEROS_DESK
/* For a shot, whose clock stands: the page as it is `ms` after it came */
void multiplayer_panel_aged(unsigned ms);
#endif
#endif
