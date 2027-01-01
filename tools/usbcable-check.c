/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB cable's list (src/usbcable.h), as rules: when there is a cable to
 * choose about, what it does now, and which rows it has, over every set of
 * facts.
 *
 *   make check-usbcable */
#include <stdio.h>
#include <string.h>

#include "../src/usbcable.h"

static int checks, fails;

static void ck(bool ok, const char *what, unsigned bits)
{
	checks++;
	if (ok) return;
	fails++;
	printf("  FAIL %s (facts %u)\n", what, bits);
}

static usbcable_facts of(unsigned b)
{
	return (usbcable_facts){ b & 1, b & 2, b & 4, b & 8, b & 16, b & 32, b & 64, b & 128, b & 256, b & 512 };
}

static int row(const usbcable_choice *l, int n, usbcable_choice c)
{
	int i, at = -1;

	for (i = 0; i < n; i++)
		if (l[i] == c) at = at < 0 ? i : -2;
	return at;
}

int main(void)
{
	unsigned b;

	for (b = 0; b < 1024; b++) {
		const usbcable_facts f = of(b);
		usbcable_choice l[USBCABLE_CHOICES];
		const int n = usbcable_list(&f, l);
		const usbcable_choice now = usbcable_now(&f);
		const int at = usbcable_start(l, n);
		int i;

		if (usbcable_here(&f)) {
			ck(f.computer, "a list with no computer", b);
			ck(!f.handheld, "a list for another handheld that feeds this one", b);
			ck(!f.xfer_on || f.xfer_cable, "a list over File Transfer on the air", b);
		}
		ck(n >= 1 && n <= USBCABLE_CHOICES, "the number of rows", b);
		for (i = 1; i < n; i++) ck(l[i] > l[i - 1], "the rows' order", b);
		ck(at >= 0 && at < n && l[at] == USBCABLE_PORTAL, "the cursor not on Web Portal", b);
		ck((row(l, n, USBCABLE_DRIVE) >= 0) == f.drive, "Flash Drive where the image has it, and only there", b);
		ck((row(l, n, USBCABLE_DEV) >= 0) == (f.dev_image && !f.files_only),
		   "Developer only in the full list of a development image", b);
		ck(now != USBCABLE_DRIVE, "Flash Drive said while the launcher runs", b);
		ck((row(l, n, USBCABLE_SHARE) >= 0) == f.sharing, "Share Screen row must match the active cable share", b);
		if (f.sharing) {
			ck(row(l, n, USBCABLE_CHARGE) == -1, "Charge Only offered during a USB share", b);
			ck(now == (f.xfer_on && f.xfer_cable ? USBCABLE_PORTAL : USBCABLE_SHARE), "wrong active USB service", b);
		}
		/* A shipped image never says Developer, and Developer Mode of a
		 * development image that is off says nothing by itself */
		ck(now != USBCABLE_DEV || f.dev_image, "Developer said on a release image", b);
		/* A files-only list omits developer access, including a release
		 * image's first row that would otherwise say Developer (SSH). */
		const bool hidden = f.files_only && (now == USBCABLE_DEV || (now == USBCABLE_CHARGE && f.dev_mode));
		ck((row(l, n, now) >= 0) == !hidden, "the active row unless it is hidden developer access", b);
		if (f.sharing || (f.dev_image && f.dev_mode) ||
		    (f.files_only && (f.dev_mode || (f.dev_image && f.dev_answer))))
			ck(row(l, n, USBCABLE_CHARGE) == -1, "Charge Only cannot drop a held link", b);
		else
			ck(row(l, n, USBCABLE_CHARGE) == 0, "Charge Only is the first row", b);
		/* How the rows look, by whether the port charges and SSH runs */
		for (i = 0; i < n * 4; i++) {
			const usbcable_choice c = l[i / 4];
			const bool charges = i & 1, ssh = i & 2;
			const bool dev = c == USBCABLE_CHARGE && now == USBCABLE_CHARGE && !charges && ssh &&
			                 !f.dev_image && !f.files_only;

			ck(usbcable_face(&f, c, charges, ssh) == (dev ? USBCABLE_DEV : c),
			   dev ? "Off said while SSH runs on the cable" : "a row that looks like another", b);
		}
	}
	/* The plain ones by name */
	{
		usbcable_facts f = { .computer = true, .drive = true };
		usbcable_choice l[USBCABLE_CHOICES];

		ck(usbcable_here(&f) && usbcable_now(&f) == USBCABLE_CHARGE, "a computer: Charge Only", 0);
		ck(usbcable_list(&f, l) == 3, "a release image: three rows", 0);
		f.xfer_on = f.xfer_cable = true;
		ck(usbcable_here(&f) && usbcable_now(&f) == USBCABLE_PORTAL, "File Transfer on the cable: Web Portal", 0);
		f.xfer_cable = false;
		ck(!usbcable_here(&f), "File Transfer on the air: its own tile", 0);
	}
	printf("usbcable: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
