/* SPDX-License-Identifier: GPL-3.0-only */
#include "usbcable.h"

bool usbcable_here(const usbcable_facts *f)
{
	if (!f->computer || f->handheld) return false;
	return !f->xfer_on || f->xfer_cable;
}

usbcable_choice usbcable_now(const usbcable_facts *f)
{
	if (f->xfer_on && f->xfer_cable) return USBCABLE_PORTAL;
	if (f->sharing) return USBCABLE_SHARE;
	if (f->dev_image && (f->dev_mode || f->dev_answer)) return USBCABLE_DEV;
	return USBCABLE_CHARGE;
}

int usbcable_list(const usbcable_facts *f, usbcable_choice out[USBCABLE_CHOICES])
{
	const bool dev_link = f->dev_mode || (f->dev_image && f->dev_answer);
	int n = 0;

	if (f->sharing) out[n++] = USBCABLE_SHARE;
	else if (!(f->dev_image && f->dev_mode) && !(f->files_only && dev_link))
		out[n++] = USBCABLE_CHARGE;
	out[n++] = USBCABLE_PORTAL;
	if (f->drive) out[n++] = USBCABLE_DRIVE;
	if (f->dev_image && !f->files_only) out[n++] = USBCABLE_DEV;
	return n;
}

usbcable_choice usbcable_face(const usbcable_facts *f, usbcable_choice c, bool charges, bool ssh)
{
	if (c == USBCABLE_CHARGE && usbcable_now(f) == c && ssh && !charges && !f->dev_image && !f->files_only)
		return USBCABLE_DEV;
	return c;
}

int usbcable_start(const usbcable_choice *list, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (list[i] == USBCABLE_PORTAL) return i;
	return 0;
}
