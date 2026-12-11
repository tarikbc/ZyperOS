/* MENU+START, the way out of anything (tools/zyhome.c): the chord, apart
 * from the device, so tools/zyhome-check.c can drive it with made-up times.
 *
 * Both held together for ZYCHORD_HOLD_MS, in either order, fires once. It
 * fires again only after both are let go: a hand still on the buttons while
 * the home comes back is not a second press.
 *
 * MENU is also the player's MENU Button (src/menubutton.h, which the
 * launcher leaves in src/ctl.h's CTL_MENU_NAME for zyhome): R3's or L3's
 * press (zychord_btn_of_as), or SELECT alone held MB_HOLD_MS (zychord_select),
 * as the launcher reads it (src/inengine.c): START or any other button
 * pressed under SELECT first makes it their chord and no MENU (SELECT+START
 * together is the lock's Hold to Unlock), so SELECT held a second, then
 * START, is Home.
 *
 * HOME, on a handheld with a key of its own for it (the Brick Pro's,
 * IN_HOME in its table), fires as it goes down, once, and again only after
 * it is let go; MENU+START still works beside it. */
#ifndef ZYCHORD_H
#define ZYCHORD_H

#include <stdbool.h>

#include "../src/device/devinput.h"

#define ZYCHORD_HOLD_MS 1000

/* Which of the chord's two buttons a key code is on a handheld, by its
 * input table (src/device/<id>_input.h): the codes it maps to IN_MENU and
 * IN_START, whatever they are there; and HOME, the code it maps to IN_HOME */
typedef enum { ZC_NONE, ZC_MENU, ZC_START, ZC_SELECT, ZC_OTHER, ZC_HOME } zychord_btn;

/* As zychord_btn_of, with the MENU Button `as` (src/menubutton.h's
 * mb_stand_in: IN_NONE, IN_R3, IN_L3, IN_SELECT): its stick's press is
 * MENU; SELECT, where SELECT held is MENU, ZC_SELECT; every other button
 * there ZC_OTHER, which makes SELECT their chord */
static inline zychord_btn zychord_btn_of_as(const dev_input *in, int code, in_button as)
{
	const in_button b = dev_button_of_code(in, code);

	if (b == IN_NONE) return ZC_NONE;
	if (b == IN_MENU || (b == as && (b == IN_R3 || b == IN_L3))) return ZC_MENU;
	if (b == IN_START) return ZC_START;
	if (b == IN_HOME) return ZC_HOME;
	if (as != IN_SELECT) return ZC_NONE;
	if (b == IN_SELECT) return ZC_SELECT;
	return b == IN_POWER || b == IN_VOLUP || b == IN_VOLDN || b == IN_BRIGHTUP || b == IN_BRIGHTDN
	       ? ZC_NONE : ZC_OTHER;
}

static inline zychord_btn zychord_btn_of(const dev_input *in, int code)
{
	return zychord_btn_of_as(in, code, IN_NONE);
}

typedef struct {
	bool menu, start;          /* down now */
	long since;                /* when both went down, or -1 */
	bool fired;                /* until both are up again */
	bool home, home_due;       /* HOME down now; its press not yet fired */
	/* SELECT as the MENU Button: waiting alone since sel_at, a chord made
	 * under it, and MENU for this hold */
	bool sel_wait, sel_chorded, sel_menu;
	long sel_at;
} zychord;

static inline void zychord_init(zychord *c)
{
	c->menu = c->start = false;
	c->since = -1;
	c->fired = false;
	c->home = c->home_due = false;
	c->sel_wait = c->sel_chorded = c->sel_menu = false;
	c->sel_at = -1;
}

/* One button changed: MENU (is_menu) or START, down or up, at `now` */
static inline void zychord_key(zychord *c, bool is_menu, bool down, long now)
{
	/* START under a waiting SELECT: their chord (Hold to Unlock), no MENU */
	if (!is_menu && down && c->sel_wait) c->sel_chorded = true;
	if (is_menu) c->menu = down;
	else c->start = down;
	if (c->menu && c->start) {
		if (c->since < 0) c->since = now;
	} else {
		c->since = -1;
		if (!c->menu && !c->start) c->fired = false;
	}
}

/* SELECT, where SELECT held is the MENU Button: down it waits; held
 * ZYCHORD_HOLD_MS alone (MB_HOLD_MS, zychord_due) it is MENU; let go, MENU
 * is let go too */
static inline void zychord_select(zychord *c, bool down, long now)
{
	if (down) {
		if (c->sel_wait || c->sel_menu) return;
		c->sel_wait = !c->start;
		c->sel_chorded = false;
		c->sel_at = now;
		return;
	}
	c->sel_wait = false;
	if (c->sel_menu) {
		c->sel_menu = false;
		zychord_key(c, true, false, now);
	}
}

/* Another button down under a waiting SELECT: its chord, no MENU */
static inline void zychord_other(zychord *c)
{
	if (c->sel_wait) c->sel_chorded = true;
}

/* HOME went down or up: its press is due once, until it is let go */
static inline void zychord_home(zychord *c, bool down)
{
	if (down && !c->home) c->home_due = true;
	c->home = down;
}

/* Whether the chord fires at `now`: true once per hold, and once per press
 * of HOME. SELECT's hold becomes MENU here first */
static inline bool zychord_due(zychord *c, long now)
{
	if (c->home_due) {
		c->home_due = false;
		return true;
	}
	if (c->sel_wait && !c->sel_chorded && now - c->sel_at >= ZYCHORD_HOLD_MS) {
		c->sel_wait = false;
		c->sel_menu = true;
		zychord_key(c, true, true, now);
	}
	if (c->fired || c->since < 0 || now - c->since < ZYCHORD_HOLD_MS) return false;
	c->fired = true;
	return true;
}

/* How long a poll may sleep before the chord can be due: -1 for no limit */
static inline int zychord_wait(const zychord *c, long now)
{
	long left;

	if (c->home_due) return 0;
	if (c->sel_wait && !c->sel_chorded) {
		left = ZYCHORD_HOLD_MS - (now - c->sel_at);
		return left < 0 ? 0 : (int)left;
	}
	if (c->fired || c->since < 0) return -1;
	left = ZYCHORD_HOLD_MS - (now - c->since);
	return left < 0 ? 0 : (int)left;
}

#endif
