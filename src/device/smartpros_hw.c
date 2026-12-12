/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's facts for the log pack's hardware report
 * (src/hwreport.h): its panel, with which of TrimUI's nine modules the
 * kernel found on it (plastron's board/smartpros kernel patch 0002 says it
 * in the kernel's log), its inputs, the Mali driver's own line and the GL it
 * gave the launcher, its Wi-Fi chip, whether its closed file, ARM's Mali
 * library, is on the card (plastron's list of it, package/mali-g57, which its
 * start checks too), and the start's marks: U-Boot's own times, the root,
 * ZyperOS's first frame (/tmp/boot-times), so the first tester's log has the
 * boot's real numbers. */
#include "hwfacts.h"

#include <string.h>
#include <sys/stat.h>

#ifdef __linux__
/* The closed file: the image's list (plastron's
 * board/smartpros/closed-files.txt: size, name on the card, sum and URL a
 * line) against the boot partition's closed/, as the Brick's are counted
 * (src/device/brick_hw.c). A line is read whole, however long its URL */
static void closed_count(hw_facts *f)
{
	char line[512], name[128], path[200];
	long size;
	struct stat st;
	FILE *l = fopen("/usr/share/zyperos/closed/mali-g57.list", "r");

	f->closed_present = f->closed_total = 0;
	while (l && fgets(line, sizeof line, l)) {
		int c;

		if (!strchr(line, '\n'))
			while ((c = fgetc(l)) != EOF && c != '\n') {}
		if (sscanf(line, "%ld %127s", &size, name) != 2) continue;
		f->closed_total++;
		snprintf(path, sizeof path, "/boot/closed/%s", name);
		if (!stat(path, &st) && st.st_size == size) f->closed_present++;
	}
	if (l) fclose(l);
}
#endif

void plat_hw_facts(hw_facts *f)
{
	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	hwf_builtin_panel(f, NULL);
	hwf_common(f);
#ifdef __linux__
	static char klog[1 << 18];
	char line[160];

	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "panel module ", line, sizeof line))
		hwf_builtin_panel(f, line);
	if (hw_klog_line(klog, "mali", line, sizeof line))
		hwf_copy(f->gpu_kernel, sizeof f->gpu_kernel, line);
	closed_count(f);
#endif
}
