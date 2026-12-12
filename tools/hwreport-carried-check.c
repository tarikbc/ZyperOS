/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-carried (tools/carried-check.sh): the log pack's panel line for
 * each handheld an image runs as, its own and the ones it carries
 * (config/handhelds), where the device's hardware report names a panel of
 * its own (src/device/<id>_hw.c, hwf_builtin_panel): the worn profile's
 * panel size, so a handheld another image carries names its own panel (an
 * R36S Plus's log pack said the R36S's 640x480 on its 720x720 panel). Built
 * as tools/carried-check.c is, with the device's report beside it. argv: the
 * ids. No SDL. */
#include "device/profile.h"
#include "hwreport.h"

#include <stdio.h>
#include <string.h>

static int fails;

/* The GL the launcher was given: none here */
const char *hw_gl(void) { return ""; }

int main(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++) {
		const device_profile *p;
		hw_facts f;
		char want[48];

		if (!plat_profile_select(argv[i])) {
			printf("  FAIL %s: no profile of that id to wear\n", argv[i]);
			fails++;
			continue;
		}
		p = plat_profile();
		memset(&f, 0, sizeof f);
		plat_hw_facts(&f);
		snprintf(want, sizeof want, "built-in, %dx%d", p->screen.panel_w, p->screen.panel_h);
		if (strncmp(f.panel, want, strlen(want))) {
			printf("  FAIL %s: the log pack's panel line is \"%s\", not its own panel's \"%s\"\n", argv[i],
			       f.panel, want);
			fails++;
		} else {
			printf("  ok   %s: the log pack's panel line is its own panel's (%s)\n", argv[i], f.panel);
		}
	}
	return fails ? 1 : 0;
}
