/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * What is at the far end of a port that is a host, when no device answers on
 * it: nothing, a computer, or a charger.
 *
 * The R36S's OTG port has no ID pin, no VBUS sense and no Type-C controller,
 * and to the USB controller a computer's port looks as an empty one does:
 * both ends are hosts, both pull D+ and D- down, so the lines stay low
 * (docs/devices/r36s.md, "What the port can tell"). The RK3326's USB2 PHY can
 * tell them apart with its battery charging detection (BC1.2), which the
 * kernel's phy-rockchip-inno-usb2 runs on a port that waits as a device, and
 * which this runs on the host port: with the port's own pull-downs off and
 * the PHY's 10 uA into D+ (data contact detection), D+ rises on open lines
 * and stays low against a computer's pull-down. A wall charger ties D+ to
 * D-, which the PHY's own pull-down on D- keeps low too, so a contact is
 * asked once more (secondary detection): 0.6 V on D- comes back on D+ through
 * a charger and never through a computer's port.
 *
 * On an R36S-V21 (2026-12-28), a Mac on the cable: contact in 100 of 100
 * looks, in 0.7 ms at most, in the device role and in the host role with the
 * port's 5 V on; no charger seen on D+; and no contact with D+ pulled up.
 *
 * The role is not touched, and the port's 5 V are on for whatever comes next.
 * They go off in one case alone (uc_power): a computer there and the battery
 * full. A computer's own 5 V come back through the port's switch into the
 * battery, past the RK817's charger, and nothing else on the board ends that
 * at a full one (docs/devices/r36s.md, "What the port can tell"). The
 * detection runs on the PHY's own supply and reads the same without them. A
 * device on the port is never disturbed: with one connected, or a line pulled
 * up by one that is about to, there is no look (uc_may).
 */
#ifndef USBROLE_CONTACT_H
#define USBROLE_CONTACT_H

/* there= in the state line, for the launcher (src/usbpower.h) */
enum {
	UC_UNTOLD,      /* "-": not a host, no such detection on this board, or not looked at yet */
	UC_NOTHING,     /* "nothing": open lines, or a device of its own on the port */
	UC_CONTACT,     /* "-" too: D+ held low at one look, by a computer or by an accessory
	                 * that asks its own charging detection before it connects. Not
	                 * "nothing", or the computer that File Transfer had would be a new
	                 * plug at the second look */
	UC_COMPUTER,    /* "computer" */
	UC_CHARGER      /* "charger" */
};
const char *uc_word(int there);

/* The PHY's registers, at their offsets in the GRF (0x100, 0x108, 0x120), and
 * the clock: the board's in usbrole, a stand-in's in the check. A write goes
 * to the bits of `mask` alone (the GRF's own write mask, in one store), so
 * the kernel's bits beside them are never touched. */
typedef struct {
	void *ctx;
	unsigned (*rd)(void *ctx, unsigned off);
	void (*wr)(void *ctx, unsigned off, unsigned mask, unsigned val);
	void (*wait_us)(void *ctx, unsigned us);
} uc_io;

/* Whether the port is a host yet, its power on (HPRT0): before that nothing
 * is known of it, not even that nothing is there */
int uc_ready(unsigned gintsts, unsigned hprt0);
/* Whether the port may be looked at: the controller in host mode with
 * nothing connected (HPRT0), its 5 V on or not, and both lines low (the PHY's
 * status), as neither is once a device has pulled one up. `gintsts` and
 * `hprt0` as the controller reads them. */
int uc_may(unsigned gintsts, unsigned hprt0, unsigned status);

/* One look, from what the last one said (`was`): open lines are left as soon
 * as D+ is up, about a millisecond; a contact must hold for UC_CONTACT_US;
 * it is UC_CONTACT at the first look, and at the next, UC_AGAIN_MS later or
 * more, is asked once whether it is a charger, for UC_CHARGER_US: an accessory
 * that ran its own detection has connected by then, as the specification
 * gives it 1 s from the port's power to that (TSVLD_CON_PWD). The registers
 * are at rest after it. */
int uc_look(const uc_io *io, int was);
#define UC_HPRT0_PWR  (1u << 12)

/* The port's 5 V, a look at a time: whether they are on from now on. `there`
 * is the look's answer, and is made UC_NOTHING where the contact is a device
 * of the port's own; `device` that one is connected; `mv` the battery's
 * voltage and `end_mv` the one it is full at, 0 for not read, which is never
 * full.
 *
 * Off only for a contact that reads as a computer with the battery full:
 * both for UC_FULL_LOOKS looks in a row, `end_mv` or more the battery. So a
 * sleeping handheld, whose lines read as a computer's, has the 5 V it wakes
 * and connects with, on a full battery too. On again once the contact
 * is gone, or the battery UC_RECHARGE_MV under full for as many looks.
 *
 * A contact gone at the first look after they went off was held by them: a
 * phone, an accessory. A computer's pull-downs are its own. It is a device of
 * the port's own then (`ours`) and keeps its 5 V for as long as it is in:
 * until the lines are open at two looks in a row with the 5 V on, the time a
 * device has to come up. One gone at a later look was a computer, taken out
 * or missed for a look. */
typedef struct {
	int off, ours, open, held;
	int fresh;          /* off since the last look alone */
	int full, looks;    /* the battery full, and the looks in a row that say otherwise */
} uc_supply;
int uc_power(uc_supply *s, int *there, int device, int mv, int end_mv);
/* The kernel's gauge takes three 8 s updates in a row for a full charge
 * (9-px2-rk817-wear5-external-charger.patch); a look a second */
#define UC_FULL_LOOKS   24
/* Where the R36S's own charger starts again, a Microne ME4057: 150 mV under
 * its end (its datasheet's VFLOAT - VRECHRG, 70 to 240) */
#define UC_RECHARGE_MV  150

/* Which computer is on the port, for a launcher that starts again with it
 * still there (contact= in the state line): a number that is a new one at
 * each new plug alone. `there` is a look's answer (UC_UNTOLD and UC_CONTACT
 * change nothing, so File Transfer and a look cut short do not either),
 * `device` that a device is on the port.
 *
 * A contact straight after a device, with no open lines between, has no new
 * number: it is what a Wi-Fi chip soldered on the port's lines reads as when
 * it is turned off, which nothing tells from a computer. So a board nobody
 * knows to have one says one computer in a start at most. A person who
 * changes an adapter for a computer leaves the port open for longer than a
 * look. */
typedef struct {
	unsigned plug;      /* the number, 0 none yet */
	int      known;     /* UC_COMPUTER while it is there, else what the port had last */
	int      device;    /* a device was the last thing on it */
} uc_plugs;
void uc_plug(uc_plugs *p, int there, int device);
/* A computer took the gadget while the port was a device: it is known, and
 * no new plug when the port is a host again */
void uc_plug_took(uc_plugs *p);
/* The last usbrole's, from its state line: the same computer is no new plug
 * to the next one. A line with no contact= leaves `p` as it is. */
void uc_plug_from(uc_plugs *p, const char *state_line);

/* Whether one of `names` (words with spaces between) is a word of `have` */
int uc_named(const char *names, const char *have);

/* The registers at rest, whatever is in them: the detection off and the
 * port's lines the controller's (UC_REST, the value they have from the reset,
 * which nothing else writes with the PHY's otg-port disabled). Each look
 * begins and ends with it, and usbrole's start does it, in either role: one
 * killed in the middle of a look left the lines driven by nobody. */
void uc_rest(const uc_io *io);
#define UC_REST  0x2u

/* The specification's own times: TDCD_DBNC and TVDMSRC_ON, their minimum.
 * UC_RISE_US is what D+ gets to rise before it is read. */
#define UC_RISE_US       1000u
#define UC_CONTACT_US   10000u
#define UC_CHARGER_US   40000u
/* Never two looks closer than this: the look each second, less a rounding */
#define UC_AGAIN_MS       990u

#endif
