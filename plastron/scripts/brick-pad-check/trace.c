/* SPDX-License-Identifier: GPL-2.0 */
/* What brick-pad does on the Brick, as lines a script compares: built once
 * from the driver as patch 0057 leaves it, started on the Brick's device
 * tree node, and once from the driver before it (patches 0009, 0010, 0039
 * and 0043), which starts itself with its built-in table; the same world
 * (world.c) under both. make check-brick-pad holds the two records to be
 * the same, line for line, but the poll's workqueue, which it names.
 *
 *   name, phys, bus      the input device as SDL and the launcher find it
 *   ev                   each event type it sends (EV_SYN is the input
 *                        core's, on every device)
 *   key                  each EV_KEY bit, in order
 *   abs                  each EV_ABS axis set up (none on the Brick)
 *   pin                  each pin requested, its pull's two bits
 *   i2c, sysfs           any bus taken or file made (none on the Brick)
 *   poll                 the first poll's delay, then the next's, in ms
 *   press                each pin pulled low alone for one poll: the codes
 *                        that report 1 (one), then that all are 0 again
 *   wq                   the poll's workqueue */
#include "world.c"

#include DRIVER

static void line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void line(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
}

int main(void)
{
	int i, err, pins[256], npins = 0;

	g_node = &NODE_BRICK;
	for (i = 0; i < 256; i++) g_level[i] = 1;
#ifdef OLD_DRIVER
	/* No lock in the driver before patch 0057: one poll */
	g_lock_rule = false;
	err = kstub_init();
#else
	{
		static struct platform_device pdev;

		pdev.dev.of_node = &g_np;
		err = kstub_driver->probe(&pdev);
	}
#endif
	line("start %d", err);
	line("name %s", g_input.name ? g_input.name : "-");
	line("phys %s", g_input.phys ? g_input.phys : "-");
	line("bus 0x%x", g_input.id.bustype);
	line("registered %d", g_registered);
	for (i = 0; i < 32; i++)
		if (g_evbit[i]) line("ev %d", i);
	line("other codes %d", g_other_caps);
	for (i = 0; i < 0x300; i++)
		if (g_key_cap[i]) line("key 0x%x", i);
	for (i = 0; i < 8; i++)
		if (g_abs[i].set) line("abs %d %d..%d", i, g_abs[i].min, g_abs[i].max);
	for (i = 0; i < 256; i++)
		if (g_requested[i]) {
			pins[npins++] = i;
			line("pin %d pull %u", i, pull_of(i));
		}
	line("i2c %d", (int)g_bus_got + g_conv[0].reads + g_conv[1].reads + g_bad_msgs);
	line("sysfs %d", g_group != NULL);
	{
		unsigned long first = (unsigned long)-1, next = (unsigned long)-1;

		for (i = 0; i < g_nwork; i++)
			if (g_work[i]->pending) first = g_work[i]->delay;
		run_work();
		for (i = 0; i < g_nwork; i++)
			if (g_work[i]->pending) next = g_work[i]->delay;
		line("poll %ld then %ld", (long)first, (long)next);
		line("works %d", g_nwork);
		for (i = 0; i < g_nwork; i++)
			if (g_work[i]->pending) line("wq %s", g_work[i]->wq ? g_work[i]->wq->name : "-");
	}
	for (i = 0; i < npins; i++) {
		char codes[128] = "";
		int c, up = 1;

		g_level[pins[i]] = 0;
		memset(g_key_seen, 0, sizeof g_key_seen);
		run_work();
		for (c = 0; c < 0x300; c++)
			if (g_key_seen[c] && g_key[c] == 1)
				snprintf(codes + strlen(codes), sizeof codes - strlen(codes), " 0x%x", c);
		g_level[pins[i]] = 1;
		run_work();
		for (c = 0; c < 0x300; c++) up &= g_key[c] == 0;
		line("press %d ->%s, up %d", pins[i], codes, up);
	}
	line("log %s", g_log[0] ? "said something" : "quiet");
	return 0;
}
