/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S's facts for the log pack's hardware report (src/hwreport.h): its
 * panel (the worn profile's: the handhelds its image carries have their
 * own), its inputs, Panfrost's line about the Mali GPU, and the kernel's
 * lines about the panel, which say which of the R36S's panels this one is
 * driven as (docs/devices/r36s.md, "Panels"). It has no closed files. */
#include "hwfacts.h"
#include "bootread.h"    /* the setup record (plastron's setuplog) is on its boot partition */
#include "rk3326_ddr.h"

void plat_hw_facts(hw_facts *f)
{
	static char klog[1 << 18];
	char line[160];

	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	/* The worn profile's panel: the R36S's 640x480, the R36S Plus's 720x720 */
	hwf_builtin_panel(f, NULL);
	hwf_common(f);
	rk3326_ddr_text(f->memory_type, sizeof f->memory_type);
	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "panel", line, sizeof line) || hw_klog_line(klog, "dsi", line, sizeof line))
		hwf_builtin_panel(f, line);
	if (hw_klog_line(klog, "panfrost", line, sizeof line))
		hwf_copy(f->gpu_kernel, sizeof f->gpu_kernel, line);
}
