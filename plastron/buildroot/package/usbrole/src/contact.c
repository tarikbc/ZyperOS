/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A computer or a charger on a host port, by the PHY's charging detection
 * (contact.h) */
#include "contact.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The PX30's GRF, as phy-rockchip-inno-usb2 has it (rk3328_phy_cfgs, which
 * its "rockchip,px30-usb2phy" uses): the OTG port's control, the detection's
 * switches and the status */
#define CONTROL     0x100u
#define  CTL_MASK   0x000fu    /* the port's lines by this register, awake, ... */
#define  CTL_FREE   0x0007u    /* ...and driven by nobody, its pull-downs off */
#define DETECT      0x108u
#define  DET_MASK   0x1f80u    /* all six of its switches */
#define  IDP_SRC    (1u << 9)  /* the current into D+ */
#define  RDM_PDWN   (1u << 10) /* the pull-down on D- */
#define  IDP_SINK   (1u << 7)  /* a load on D+ */
#define  VDM_SRC    (1u << 12) /* 0.6 V on D- */
#define STATUS      0x120u
#define  LINES      (3u << 4)
#define  DCP_DET    (1u << 23) /* D- came back on D+ */
#define  DP_DET     (1u << 25) /* D+ held low against the current */

const char *uc_word(int there)
{
	return there == UC_NOTHING ? "nothing" : there == UC_COMPUTER ? "computer"
	     : there == UC_CHARGER ? "charger" : "-";
}

int uc_ready(unsigned gintsts, unsigned hprt0)
{
	return (gintsts & 1u) && (hprt0 & (1u << 12));
}

int uc_may(unsigned gintsts, unsigned hprt0, unsigned status)
{
	return (gintsts & 1u) && !(hprt0 & 1u) && !(status & LINES);
}

void uc_rest(const uc_io *io)
{
	io->wr(io->ctx, DETECT, DET_MASK, 0);
	io->wr(io->ctx, CONTROL, CTL_MASK, UC_REST);
}

int uc_backfeed(const char *current, const char *dc, const char *charger)
{
	char *end;
	long ua;

	if (strcmp(dc, "0") || strcmp(charger, "0")) return 0;
	errno = 0;
	ua = strtol(current, &end, 10);
	return !errno && !*end && ua > 0;
}

int uc_power(uc_supply *s, int there, int backfeed, int mv, int end_mv)
{
	const int known = mv > 0 && end_mv > 0;

	if (there == UC_NOTHING || there == UC_CHARGER) {
		s->off = s->looks = 0;
	} else if (!known || there != UC_COMPUTER ||
	           (s->off ? mv >= end_mv - UC_RECHARGE_MV : !backfeed || mv < end_mv)) {
		s->looks = 0;
	} else if (++s->looks >= UC_FULL_LOOKS) {
		s->off = !s->off;
		s->looks = 0;
	}
	return !s->off;
}

void uc_plug(uc_plugs *p, int there, int device)
{
	if (there == UC_UNTOLD || there == UC_CONTACT) return;
	if (there == UC_COMPUTER) {
		if (p->known != UC_COMPUTER && !p->device) p->plug++;
	} else {
		p->device = there == UC_NOTHING && device;
	}
	p->known = there;
}

void uc_plug_took(uc_plugs *p)
{
	p->known = UC_COMPUTER;
}

void uc_plug_from(uc_plugs *p, const char *state_line)
{
	const char *at = strstr(state_line, " contact=");
	unsigned n;

	if (!at || sscanf(at, " contact=%u", &n) != 1) return;
	p->plug = n;
	/* "-": the port was a device, or in the middle of a look, and the
	 * computer it had before is taken to be there still */
	if (strstr(state_line, " there=computer") || (n && strstr(state_line, " there=- "))) p->known = UC_COMPUTER;
}

int uc_named(const char *names, const char *have)
{
	while (*names) {
		const size_t n = strcspn(names, " ");
		const char *h = have;

		while (n && *h) {
			const size_t k = strcspn(h, " \n");

			if (k == n && !strncmp(h, names, n)) return 1;
			h += k + (h[k] != '\0');
		}
		names += n + (names[n] != '\0');
	}
	return 0;
}

int uc_left(const char *leave, const char *place, const char *have, int on)
{
	const size_t board = strcspn(place, " ");
	char word[64];

	if (board >= sizeof word) return uc_named(leave, have);
	memcpy(word, place, board);
	word[board] = '\0';
	on = on && board && uc_named(word, have);
	while (*leave) {
		const size_t n = strcspn(leave, " ");

		if (n >= sizeof word) return 1;
		memcpy(word, leave, n);
		word[n] = '\0';
		if (uc_named(word, have) && !(on && uc_named(word, place))) return 1;
		leave += n + (leave[n] != '\0');
	}
	return 0;
}

/* D+ held low for the whole of UC_CONTACT_US */
static int contact(const uc_io *io)
{
	unsigned t;
	int held;

	io->wr(io->ctx, DETECT, IDP_SRC | RDM_PDWN, IDP_SRC | RDM_PDWN);
	io->wait_us(io->ctx, UC_RISE_US);
	held = !!(io->rd(io->ctx, STATUS) & DP_DET);
	for (t = 0; held && t < UC_CONTACT_US; t += UC_RISE_US) {
		io->wait_us(io->ctx, UC_RISE_US);
		held = !!(io->rd(io->ctx, STATUS) & DP_DET);
	}
	io->wr(io->ctx, DETECT, IDP_SRC | RDM_PDWN, 0);
	return held;
}

/* D+ tied to D-, a wall charger's */
static int tied(const uc_io *io)
{
	int up;

	io->wr(io->ctx, DETECT, VDM_SRC | IDP_SINK, VDM_SRC | IDP_SINK);
	io->wait_us(io->ctx, UC_CHARGER_US);
	up = !!(io->rd(io->ctx, STATUS) & DCP_DET);
	io->wr(io->ctx, DETECT, VDM_SRC | IDP_SINK, 0);
	return up;
}

int uc_look(const uc_io *io, int was)
{
	int there = UC_NOTHING;

	uc_rest(io);
	io->wr(io->ctx, CONTROL, CTL_MASK, CTL_FREE);
	if (contact(io))
		there = was == UC_COMPUTER || was == UC_CHARGER ? was
		      : was != UC_CONTACT ? UC_CONTACT : tied(io) ? UC_CHARGER : UC_COMPUTER;
	uc_rest(io);
	return there;
}
