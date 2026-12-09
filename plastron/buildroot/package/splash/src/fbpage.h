/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * fbpage.h: splash-fb.c's page of the framebuffer, and how what it writes
 * there reaches the panel.
 *
 * Where the display scans the framebuffer's memory (the TrimUI Brick's), a
 * write to the page is on the panel as it is made. Where the display driver
 * turns the framebuffer onto its panel, it does not: the TrimUI Smart Pro's
 * fb0 is 1280x720 on a 720x1280 panel, turned by Allwinner's G2D
 * (disp_rotation_used and degree0 in its device tree), and the display scans
 * a buffer of the driver's, which the G2D fills with a turned copy of the
 * page at each pan, and only then (the kernel's sunxi_fb_pan_display, its
 * one call of fb_g2d_rot_apply). The driver says so in the framebuffer's
 * rotate (fb_g2d_rot_create sets it to the G2D's turn; 0 where nothing
 * turns it). There every write is followed by a pan to the page, or the
 * panel holds whatever the page had at the last one.
 *
 * Pure, the pan the caller's, so ZyperOS's check-fbpage holds it with
 * stand-in framebuffers of both kinds.
 */
#ifndef SPLASH_FBPAGE_H
#define SPLASH_FBPAGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct fbpage {
	uint8_t *page;          /* the framebuffer's page this draws into */
	const uint8_t *pixels;  /* the whole picture the page should hold */
	size_t line;            /* bytes a row, in both */
	unsigned rows;          /* rows, in both */
	int turned;             /* the panel shows a copy made at each pan */
	/* The page shown again, 0 when it was: a pan to it. The caller's,
	 * which refuses while another page is shown (ZyperOS's, EGL's) */
	int (*pan)(void *ctx);
	void *ctx;
	unsigned repaired;      /* the page written again whole */
	unsigned panned;        /* pans that showed it */
};

/* A framebuffer whose fb_var_screeninfo has `rotate` shows its page on the
 * panel only through a pan: its driver turns it (above) */
static inline int fbpage_turned(uint32_t rotate)
{
	return rotate != 0;
}

/* The page still holds the picture: 64 pixels spread over it compared */
static inline int fbpage_intact(const struct fbpage *p)
{
	const uint32_t *page = (const uint32_t *)p->page, *pixels = (const uint32_t *)p->pixels;
	size_t words = p->line / 4 * p->rows;

	if (words < 64) return memcmp(p->page, p->pixels, p->line * p->rows) == 0;
	for (size_t i = 0; i < 64; i++) {
		size_t at = i * (words / 64) + (i * 7919) % (words / 64);

		if (page[at] != pixels[at]) return 0;
	}
	return 1;
}

/*
 * Rows [lo, hi) of the picture into the page; the whole page again if
 * anything else in it is gone (EGL's setup clears the framebuffer's pages);
 * and, when anything was written, the page shown on a turned framebuffer.
 * Returns 1 when anything was written.
 */
static inline int fbpage_put(struct fbpage *p, unsigned lo, unsigned hi)
{
	int wrote = 0;

	if (hi > p->rows) hi = p->rows;
	if (lo < hi) {
		memcpy(p->page + (size_t)lo * p->line, p->pixels + (size_t)lo * p->line,
		       (size_t)(hi - lo) * p->line);
		wrote = 1;
	}
	if (!fbpage_intact(p)) {
		memcpy(p->page, p->pixels, p->line * p->rows);
		p->repaired++;
		wrote = 1;
	}
	if (wrote && p->turned && p->pan && p->pan(p->ctx) == 0)
		p->panned++;
	return wrote;
}

#endif
