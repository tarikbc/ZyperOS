/* SPDX-License-Identifier: GPL-3.0-only */
/* The GKD Pixel 2's facts for the log pack's hardware report
 * (src/hwreport.h): its one panel, its inputs, Panfrost's line about the Mali
 * GPU and the GL it gave the launcher, the Wi-Fi adapter's driver when one is
 * in, and the start's marks. It has no closed files. */
#include "hwfacts.h"
#include "bootread.h"    /* the setup record (plastron's setuplog) is on its boot partition */
#include "rk3326_ddr.h"

void plat_hw_facts(hw_facts *f)
{
	static char klog[1 << 18];
	char line[160];

	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	hwf_builtin_panel(f, NULL);
	hwf_common(f);
	rk3326_ddr_text(f->memory_type, sizeof f->memory_type);
	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "panfrost", line, sizeof line))
		hwf_copy(f->gpu_kernel, sizeof f->gpu_kernel, line);
}
