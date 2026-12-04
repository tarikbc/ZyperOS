/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The gadget's configurations other than c.1, set aside while the card is
 * the computer's and made again after, so the drive (c.1's one function, in
 * NCM's place) is the gadget's one configuration.
 *
 * The GKD Pixel 2's gadget has a second one, S40usbgadget's c.2 "Fed by a
 * handheld" (the same NCM at 450 mA, for the Link Cable). Left there
 * beside the drive, a Mac set it, not the drive (2026-12-03: the gadget's
 * configuration 2 two seconds after the enumeration): the computer got the
 * network and no drive, and usbrole held the Pixel 2's input to 450 mA as
 * for a handheld that feeds it. The Brick's gadget has c.1 alone: nothing
 * to set aside.
 *
 * A configuration as configfs keeps it: MaxPower and bmAttributes, its
 * strings/0x409/configuration, and its functions, links into functions/.
 * Set aside: its links and its 0x409 taken out, then the configuration
 * itself (configfs takes its attributes and its strings group with it).
 * Made again: the same name, attributes, string and links.
 */
#ifndef USBDRIVE_CFGASIDE_H
#define USBDRIVE_CFGASIDE_H

#include <stdbool.h>

#define CFG_ASIDE_MAX 7         /* the USB core takes 8 configurations at most */
#define CFG_FUNCS_MAX 8

typedef struct {
	char name[32];               /* "c.2" */
	bool has_label;              /* strings/0x409 was there */
	char label[128];             /* its configuration string */
	char max_power[16];          /* as configfs gave them, put back as they were */
	char attributes[16];
	char funcs[CFG_FUNCS_MAX][64];   /* each link's function, functions/<name> */
	int nfuncs;
} cfg_kept;

typedef struct {
	cfg_kept c[CFG_ASIDE_MAX];
	int n;
} cfg_aside_t;

/* Every configuration of the gadget at GADGET but c.1 set aside into *a,
 * the gadget unbound. 0; or -1, every one made again, when one would not go
 * (or there are more than CFG_ASIDE_MAX, or a function too many): then the
 * drive must not be offered beside it. */
int cfg_aside(const char *gadget, cfg_aside_t *a);

/* What cfg_aside set aside, made again, and *a emptied. 0; or -1 when one
 * did not come back whole (the rest are still made). Nothing set aside: 0. */
int cfg_back(const char *gadget, cfg_aside_t *a);

#endif
