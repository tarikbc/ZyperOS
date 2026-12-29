/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * A computer on a port that is a host (src/contact.h), on a stand-in of the
 * RK3326's PHY and of what the cable's far end does to the lines: open lines,
 * a computer's pull-downs, a charger that ties D+ to D-, a charger that holds
 * both lines up, and a device's own pull-up. The answers for a computer are
 * what an R36S-V21 read with a Mac on its cable (2026-12-28). After every
 * look the registers are at rest, one killed at any of its writes too once
 * the next begins, no bit outside the detection's was
 * written, and the looks take no longer than they say.
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "../src/contact.h"
#include "../src/rule.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

enum { OPEN, COMPUTER, TIED, HELD_UP, DEVICE };

typedef struct {
	int end;                 /* what is on the cable */
	int goes_after;          /* the computer is pulled out after so many us, 0 never */
	int bounces;             /* ...or its contacts are open once, at that time */
	unsigned control, detect, us, charger_asks, outside;
	int dies_at, writes;     /* killed after so many writes, 0 never */
} phy;

static jmp_buf g_killed;

#define CONTROL 0x0452u          /* as the R36S's reads, the port a host */

static int end_now(const phy *p)
{
	if (p->goes_after && p->us >= (unsigned)p->goes_after &&
	    (!p->bounces || p->us < (unsigned)p->goes_after + 1000u))
		return OPEN;
	return p->end;
}

static unsigned rd(void *ctx, unsigned off)
{
	phy *p = ctx;
	const int end = end_now(p), free_ = (p->control & 0xfu) == 7u;
	const int dcd = (p->detect & 0x600u) == 0x600u, sec = (p->detect & 0x1080u) == 0x1080u;
	unsigned st = 0x00080808u;

	if (off == 0x100u) return p->control;
	if (off == 0x108u) return p->detect;
	/* D+ stays low against a pull-down: a computer's, the PHY's own on D-
	 * through a charger's tie, or the port's own while they are not off */
	if (dcd && (!free_ || end == COMPUTER || end == TIED)) st |= 1u << 25;
	else if (dcd || end == HELD_UP || end == DEVICE) st |= 1u << 4;
	if (sec) st |= 1u << 5;
	if (sec && free_ && end == TIED) st |= 1u << 23;
	return st;
}

static void wr(void *ctx, unsigned off, unsigned mask, unsigned val)
{
	phy *p = ctx;
	unsigned *r = off == 0x100u ? &p->control : off == 0x108u ? &p->detect : NULL;

	if (!r || (val & ~mask) || (off == 0x100u && mask != 0xfu) || (off == 0x108u && (mask & ~0x1f80u))) {
		p->outside++;
		return;
	}
	*r = (*r & ~mask) | val;
	if (off == 0x108u && (val & 0x1000u)) p->charger_asks++;
	if (p->dies_at && ++p->writes == p->dies_at) longjmp(g_killed, 1);
}

static void wait_us(void *ctx, unsigned us) { ((phy *)ctx)->us += us; }

static int look(phy *p, int was)
{
	const uc_io io = { p, rd, wr, wait_us };
	int got;

	p->control = CONTROL;
	p->detect = 0x10u;            /* a bit that is not the detection's (the PHY's clock) */
	p->us = p->charger_asks = p->outside = 0;
	got = uc_look(&io, was);
	CHECK(p->control == CONTROL && p->detect == 0x10u, "the registers are not as before: 0x%x 0x%x", p->control, p->detect);
	CHECK(!p->outside, "%u writes outside the detection's bits", p->outside);
	return got;
}

/* A port with something in it, a look a second: its 5 V, what is told of it */
enum { IN_COMPUTER, IN_PHONE, IN_SLEEPER, IN_ADAPTER, IN_EMPTY };
typedef struct {
	uc_supply s;
	int on, was, there, lit;     /* the 5 V, the last look's answer, told, looks with the 5 V on */
	int offs, tells;             /* times they went off, times a computer was told of */
	int off_looks;
} port;

static void looks(port *p, int what, int n, int mv)
{
	for (; n > 0; n--) {
		/* a phone holds D+ low a look after it has power; a sleeping
		 * handheld holds it as it is, and wakes and connects with power */
		const int device = (what == IN_ADAPTER && p->on) || (what == IN_SLEEPER && p->lit > 3);
		const int held = !device && (what == IN_COMPUTER || what == IN_SLEEPER || (what == IN_PHONE && p->lit > 1));
		int there = !held ? UC_NOTHING : p->was == UC_CONTACT || p->was == UC_COMPUTER ? UC_COMPUTER : UC_CONTACT;
		int on;

		p->was = there;
		/* The Mac sent 352 mA into the battery. With the switch
		 * open the battery supplied the handheld instead. */
		on = uc_power(&p->s, there, uc_backfeed(what == IN_COMPUTER && p->on ?
		              "352000" : "-255000", "0", "0"), mv, 4100);
		p->offs += p->on && !on;
		p->off_looks += !on;
		p->lit = on ? p->lit + 1 : 0;
		p->on = on;
		p->tells += there == UC_COMPUTER && p->there != UC_COMPUTER;
		if (there != UC_CONTACT) p->there = there;
	}
}

static void port_power(void)
{
	port p = { .on = 1 };

	CHECK(uc_backfeed("352000", "0", "0"), "backfeed with both chargers offline");
	CHECK(!uc_backfeed("352000", "1", "0") && !uc_backfeed("352000", "0", "1") &&
	      !uc_backfeed("352000", "", "0") && !uc_backfeed("352000", "0", "?"),
	      "another source or an unread charger attributed to the port");
	CHECK(!uc_backfeed("", "0", "0") && !uc_backfeed("5?", "0", "0") &&
	      !uc_backfeed("0", "0", "0") && !uc_backfeed("-255000", "0", "0"),
	      "power cut without measured incoming current");

	/* Same lines and voltage in both directions. After the charger goes,
	 * a stale positive average must not qualify a phone. */
	for (int i = 0; i < UC_FULL_LOOKS * 2; i++)
		uc_power(&p.s, UC_COMPUTER, uc_backfeed("352000", "1", "0"), 4110, 4100);
	for (int i = 0; i < UC_FULL_LOOKS - 1; i++)
		CHECK(uc_power(&p.s, UC_COMPUTER, 1, 4110, 4100), "a partial run cut power");
	CHECK(uc_power(&p.s, UC_COMPUTER, 0, 4110, 4100), "no backfeed after a stale reading");
	CHECK(uc_power(&p.s, UC_COMPUTER, 1, 4110, 4100), "a new run inherited a stale reading");
	p = (port){ .on = 1 };
	looks(&p, IN_COMPUTER, 3600, 3850);
	CHECK(p.on && !p.offs && p.tells == 1, "a computer with the battery at 60%%: 5 V off %d times, told of %d times", p.offs, p.tells);
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS - 1, 4105);
	CHECK(p.on, "the 5 V off before the battery is full for long enough");
	looks(&p, IN_COMPUTER, 1, 4090);
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS - 1, 4105);
	CHECK(p.on, "one low reading does not begin the count again");
	looks(&p, IN_COMPUTER, 1, 4105);
	CHECK(!p.on && p.offs == 1, "the 5 V on with a computer as the battery becomes full");
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS, 0);
	CHECK(!p.on, "unread voltage restarted backfeed after cutoff");
	looks(&p, IN_COMPUTER, 3600, 3990);         /* the current gone, its voltage falls a little */
	CHECK(!p.on && p.offs == 1, "the 5 V on again just under full");
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS, 3950);
	CHECK(!p.on, "the 5 V on at the recharge boundary");
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS, 3949);
	CHECK(p.on && p.tells == 1, "no 5 V again where the charger starts again (told of %d times)", p.tells);
	looks(&p, IN_COMPUTER, 3600, 4000);
	CHECK(p.on && p.offs == 1, "the 5 V off again before full");

	p = (port){ .on = 1 };
	looks(&p, IN_EMPTY, 60, 4110);
	CHECK(p.on, "an empty port with no 5 V at a full battery");
	looks(&p, IN_COMPUTER, 60, 4110);
	CHECK(!p.on && p.offs == 1 && p.tells == 1, "a computer on a full battery: off %d times, told of %d times", p.offs, p.tells);
	looks(&p, IN_EMPTY, 1, 4110);
	CHECK(p.on, "no 5 V at the first look without the computer");
	looks(&p, IN_EMPTY, 3, 4110);
	looks(&p, IN_COMPUTER, 60, 4110);
	CHECK(!p.on && p.offs == 2 && p.tells == 2, "the next computer is not a computer: off %d times, told of %d times", p.offs, p.tells);
	looks(&p, IN_EMPTY, 3, 4110);
	looks(&p, IN_ADAPTER, 60, 4110);
	CHECK(p.on && p.offs == 2, "an adapter after a computer without its 5 V");

	/* The computer leaves at the very first sample after cutoff. Its
	 * return must qualify like any new plug, even after just one gap. */
	p = (port){ .on = 1 };
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS + 1, 4110);
	CHECK(!p.on && p.offs == 1, "first cutoff at full");
	looks(&p, IN_EMPTY, 1, 4110);
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS + 1, 4110);
	CHECK(!p.on && p.offs == 2 && p.tells == 2, "computer reconnected immediately after cutoff: %d cuts, %d plugs", p.offs, p.tells);

	/* The voltage fell during the gap. The first plug must not leave
	 * the next one marked full above the recharge threshold. */
	looks(&p, IN_EMPTY, 1, 0);
	looks(&p, IN_COMPUTER, 60, 4050);
	CHECK(p.on && p.offs == 2, "a new plug inherited the last plug's cutoff");
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS, 4100);
	CHECK(!p.on && p.offs == 3, "no cutoff at exactly the design voltage");

	/* minutes after the 5 V went off, a look that misses the computer, or
	 * its cable out and in between two looks: it is a computer still */
	p = (port){ .on = 1 };
	looks(&p, IN_COMPUTER, 300, 4110);
	CHECK(!p.on && p.offs == 1, "a computer on a full battery for five minutes");
	looks(&p, IN_EMPTY, 1, 4110);
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS + 1, 4110);
	CHECK(!p.on && p.offs == 2 && p.there == UC_COMPUTER, "one open look made the computer a device of the port's own");

	p = (port){ .on = 1 };
	looks(&p, IN_PHONE, 7200, 3850);
	CHECK(p.on && !p.offs, "a phone's 5 V off at 60%%");
	p = (port){ .on = 1 };
	looks(&p, IN_PHONE, 7200, 4110);
	CHECK(p.on && !p.offs && !p.off_looks, "a phone's 5 V went off %d times on a full battery, for %d looks", p.offs, p.off_looks);
	looks(&p, IN_EMPTY, 5, 4110);
	looks(&p, IN_COMPUTER, 60, 4110);
	CHECK(!p.on, "a computer after the phone taken for the phone");

	p = (port){ .on = 1 };
	looks(&p, IN_COMPUTER, UC_FULL_LOOKS, 4110);
	looks(&p, IN_ADAPTER, 60, 4110);
	CHECK(p.on && !p.offs, "a device that connected on the last sample lost power");

	p = (port){ .on = 1 };
	looks(&p, IN_SLEEPER, 60, 3850);
	CHECK(p.on && !p.offs && p.lit > 3, "a sleeping handheld without 5 V to wake with");
	p = (port){ .on = 1 };
	looks(&p, IN_SLEEPER, 60, 0);
	CHECK(p.on && !p.offs, "5 V off with the battery not read");
	p = (port){ .on = 1 };
	looks(&p, IN_EMPTY, 60, 4110);
	looks(&p, IN_SLEEPER, 60, 4110);
	CHECK(p.on && !p.offs && p.lit > 3, "a sleeping handheld without 5 V to wake with on a full battery");
}

int main(void)
{
	static const int was_all[] = { UC_UNTOLD, UC_NOTHING, UC_CONTACT, UC_COMPUTER, UC_CHARGER };
	phy p;
	volatile int i;

	for (i = 0; i < 5; i++) {
		const int was = was_all[i];

		p = (phy){ .end = OPEN };
		CHECK(look(&p, was) == UC_NOTHING, "open lines after %s", uc_word(was));
		CHECK(p.us <= UC_RISE_US && !p.charger_asks, "open lines held for %u us", p.us);
		p = (phy){ .end = HELD_UP };
		CHECK(look(&p, was) == UC_NOTHING, "a charger that holds its lines up after %s", uc_word(was));
		p = (phy){ .end = DEVICE };
		CHECK(look(&p, was) == UC_NOTHING, "a device's pull-up after %s", uc_word(was));
	}
	/* A computer's plug: held for two looks, as an accessory's own detection
	 * is over by the second; asked once whether it is a charger, and then
	 * only whether it is there */
	p = (phy){ .end = COMPUTER };
	CHECK(look(&p, UC_NOTHING) == UC_CONTACT && !p.charger_asks, "one look at a contact said more than that");
	CHECK(look(&p, UC_UNTOLD) == UC_CONTACT, "the first look of all at a contact said more than that");
	CHECK(look(&p, UC_CONTACT) == UC_COMPUTER && p.charger_asks == 1, "a computer's plug");
	CHECK(look(&p, UC_COMPUTER) == UC_COMPUTER && !p.charger_asks, "a computer that stays");
	CHECK(p.us >= UC_CONTACT_US && p.us <= UC_CONTACT_US + UC_RISE_US, "its look took %u us", p.us);
	p = (phy){ .end = TIED };
	CHECK(look(&p, UC_CONTACT) == UC_CHARGER, "a wall charger is no computer");
	CHECK(look(&p, UC_CHARGER) == UC_CHARGER && !p.charger_asks, "a charger that stays");
	/* In the middle of a plug or a pull the contact does not hold */
	p = (phy){ .end = COMPUTER, .goes_after = 3000 };
	CHECK(look(&p, UC_CONTACT) == UC_NOTHING, "a cable pulled out during the look");
	p = (phy){ .end = COMPUTER, .goes_after = 5000, .bounces = 1 };
	CHECK(look(&p, UC_CONTACT) == UC_NOTHING, "a plug that still bounces: the next look says it");

	/* Killed at each write of a look, the longest one (a new contact asked
	 * whether it is a charger): the next usbrole finds what it left, puts the
	 * lines back at its start, and tells right */
	for (i = 1; i < 40; i++) {
		static phy k;
		const uc_io io = { &k, rd, wr, wait_us };
		static int whole;

		k = (phy){ .end = COMPUTER, .control = CONTROL, .detect = 0x10u, .dies_at = i };
		whole = 0;
		if (!setjmp(g_killed)) {
			uc_look(&io, UC_CONTACT);
			whole = 1;
		}
		if (whole) break;
		k.dies_at = 0;
		uc_rest(&io);
		CHECK(k.control == CONTROL && k.detect == 0x10u, "killed at write %d: the start leaves 0x%x 0x%x", i, k.control, k.detect);
		k = (phy){ .end = COMPUTER, .control = CONTROL, .detect = 0x10u, .dies_at = i };
		if (!setjmp(g_killed)) uc_look(&io, UC_CONTACT);
		k.dies_at = 0;
		CHECK(uc_look(&io, UC_UNTOLD) == UC_CONTACT && uc_look(&io, UC_CONTACT) == UC_COMPUTER &&
		      k.control == CONTROL && k.detect == 0x10u,
		      "killed at write %d: the next looks leave 0x%x 0x%x", i, k.control, k.detect);
	}
	CHECK(i > 6 && i < 40, "a look killed at %d writes", i - 1);

	/* A port that becomes a host has its 5 V a moment later: until then it
	 * says nothing, or File Transfer's computer is a new plug after it */
	CHECK(uc_ready(1, 0x1000) && uc_ready(1, 0x1405), "a host port with its power on not told of");
	CHECK(!uc_ready(1, 0x0000) && !uc_ready(0, 0x1000), "a port told of before it is a host with its power on");

	/* Which computer it is: one number for as long as it is there */
	{
		uc_plugs n = { 0 };

		uc_plug(&n, UC_NOTHING, 0);
		uc_plug(&n, UC_CONTACT, 0);
		CHECK(n.plug == 0, "a contact seen once has a number");
		uc_plug(&n, UC_COMPUTER, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 1, "a computer's plug is number %u", n.plug);
		uc_plug(&n, UC_UNTOLD, 0);       /* File Transfer */
		uc_plug_took(&n);
		uc_plug(&n, UC_CONTACT, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 1, "the computer File Transfer had is number %u after it", n.plug);
		uc_plug(&n, UC_NOTHING, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 2, "out and in again is number %u", n.plug);
		uc_plug(&n, UC_CHARGER, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 3, "after a charger it is number %u", n.plug);
		/* a soldered Wi-Fi chip, on and off */
		uc_plug(&n, UC_NOTHING, 1);
		uc_plug(&n, UC_CONTACT, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		uc_plug(&n, UC_NOTHING, 1);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 3, "a contact straight after a device is number %u", n.plug);
		/* an adapter, then a computer: open lines between */
		uc_plug(&n, UC_NOTHING, 1);
		uc_plug(&n, UC_NOTHING, 0);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 4, "a computer in an adapter's place is number %u", n.plug);
		/* first met by File Transfer: known, and no plug to tell of */
		n = (uc_plugs){ 0 };
		uc_plug_took(&n);
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 0, "a computer that File Transfer met first is number %u", n.plug);
		/* usbrole's own restart */
		n = (uc_plugs){ 0 };
		uc_plug_from(&n, "plug=0 ask=0 role=host there=computer contact=4\n");
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 4, "the same computer after usbrole's restart is number %u", n.plug);
		n = (uc_plugs){ 0 };
		uc_plug_from(&n, "plug=0 ask=0 role=device there=- contact=4\n");
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 4, "...from while the port was a device: number %u", n.plug);
		n = (uc_plugs){ 0 };
		uc_plug_from(&n, "plug=0 ask=0 role=host there=nothing contact=4\n");
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 5, "a plug after usbrole's restart is number %u", n.plug);
		n = (uc_plugs){ 0 };
		uc_plug_from(&n, "plug=0 ask=0 role=host there=- contact=0\n");
		uc_plug(&n, UC_COMPUTER, 0);
		CHECK(n.plug == 1, "the first plug after a restart is number %u", n.plug);
	}
	/* The boards whose port is left alone: by the handheld's
	 * name on the kernel's line, or its rail in the tree */
	CHECK(uc_named("zyperos.handheld=r36splus vcc_wifi", "root=x zyperos.handheld=r36splus\n vcc_host") &&
	      uc_named("zyperos.handheld=r36splus vcc_wifi", "root=x\n vcc_host vcc_wifi") &&
	      !uc_named("zyperos.handheld=r36splus vcc_wifi", "root=x zyperos.handheld=r36sp vcc_wifi2 vcc_host") &&
	      !uc_named("", "root=x"), "a board's own chip by its names");

	port_power();

	/* Never a look with a device there, or one about to be */
	CHECK(uc_may(1, 0x1000, 0x00080888), "an empty host port, as the R36S's reads");
	CHECK(!uc_may(0, 0x1000, 0x00080808), "a look in the device role");
	CHECK(uc_may(1, 0x0000, 0x00080888), "no look with the 5 V off: the computer's going would not be seen");
	CHECK(!uc_may(1, 0x1001, 0x00080808) && !uc_may(1, 0x1405, 0x00080808), "a look with a device connected");
	CHECK(!uc_may(1, 0x1000, 0x00080898), "a look with D+ pulled up by a device");
	CHECK(!uc_may(1, 0x1000, 0x000808a8), "a look with D- pulled up by a device");

	/* The launcher's words, and the board that has it: the R36S's image and
	 * no other, whose ports tell a computer by their own means */
	CHECK(!strcmp(uc_word(UC_UNTOLD), "-") && !strcmp(uc_word(UC_CONTACT), "-") && !strcmp(uc_word(UC_NOTHING), "nothing") &&
	      !strcmp(uc_word(UC_COMPUTER), "computer") && !strcmp(uc_word(UC_CHARGER), "charger"), "the words");
	for (i = 0; i < 6; i++) {
		static const char *const boards[] = { "r36s", "px2", "g350", "brick", "rg35xxsp", "smartpros" };
		char path[200], text[UR_DEFAULTS_MAX + 1], v[64];
		size_t n;
		FILE *f;

		snprintf(path, sizeof path, "plastron/buildroot/board/%s/rootfs-overlay/etc/default/usbrole", boards[i]);
		f = fopen(path, "r");
		CHECK(f != NULL, "%s is there (run from the repository's top)", path);
		if (!f) continue;
		n = fread(text, 1, sizeof text - 1, f);
		text[n] = '\0';
		fclose(f);
		CHECK(ur_default(text, "CONTACT_PX30_USB2PHY", v, sizeof v) == (i == 0), "%s's detection", boards[i]);
		if (i != 0) CHECK(!ur_default(text, "CONTACT_DC", v, sizeof v), "%s inherited the power policy", boards[i]);
		if (i == 0) CHECK(!strcmp(v, "0xff2c0000") && ur_default(text, "FACTS_DWC2", v, sizeof v) &&
		                  ur_default(text, "CONTACT_LIGHT", v, sizeof v) && ur_default(text, "CONTACT_DC", v, sizeof v) &&
		                  !strcmp(v, "/sys/class/power_supply/dc-charger/online"), "the R36S's registers and its screen's light");
		if (i == 0) {
			char own[200], place[80] = "";

			CHECK(ur_default(text, "CONTACT_LEAVE", own, sizeof own) &&
			      uc_named(own, "zyperos.handheld=r36splus") && uc_named(own, "zyperos.handheld=r36hpromax") &&
			      uc_named(own, "zyperos.handheld=rgb20s") && uc_named(own, "zyperos.board=v30") &&
			      uc_named(own, "zyperos.board=r36xx-v21") && uc_named(own, "vcc_wifi") && uc_named(own, "vbus_otg") &&
			      !uc_named(own, "zyperos.handheld=r36ultrax zyperos.board=v21 vcc_host usb_midu otg_switch LDO_REG9"),
			      "the boards whose port is left alone");
			/* The R36S-V30, with only a place for a chip: looked at with that chip's
			 * rail on (its line and its regulators, from a V30's logs), left alone
			 * without it. Another reason on the same board counts still, and a board
			 * that is sold with its chip stays left alone */
#define V30 "root=/dev/mmcblk0p2 zybright=42      zyperos.board=v30\n vcc_host usb_midu otg_switch"
			CHECK(ur_default(text, "CONTACT_PLACE", place, sizeof place), "the board with a place for a chip");
			CHECK(!uc_left(own, place, V30 " vcc_wifi", 1), "a V30 whose chip's rail is on is left alone: no computer is told of there");
			CHECK(uc_left(own, place, V30 " vcc_wifi", 0), "a V30 whose chip's rail is off is looked at");
			CHECK(uc_left(own, place, V30 " LDO_REG9", 0), "a V30 with no such rail is looked at");
			CHECK(uc_left(own, place, V30 " vcc_wifi vbus_otg", 1), "a V30 whose 5 V have no switch (a motor) is looked at");
			CHECK(uc_left(own, place, "root=x zyperos.board=r36xx-v21\n vcc_host vcc_wifi", 1) &&
			      uc_left(own, place, "root=x\n vcc_host vcc_wifi", 1) &&
			      uc_left(own, place, "root=x zyperos.handheld=r36splus\n vcc_host vcc_wifi", 1) &&
			      uc_left(own, place, "root=x\n vcc_host vcc_cam", 1), "a board sold with its chip is looked at");
			CHECK(!uc_left(own, place, "root=x zyperos.board=v21\n vcc_host usb_midu otg_switch LDO_REG9", 0) &&
			      uc_left(own, "", V30 " vcc_wifi", 1), "a V21, or a file that names no place");
			CHECK(strlen(text) < UR_DEFAULTS_MAX, "a file longer than usbrole reads");
		}
	}
	if (fails) return 1;
	printf("usbrole's look at a host port: a computer, a charger and nothing told apart, a device never disturbed\n");
	return 0;
}
