/* SPDX-License-Identifier: GPL-2.0 */
/* make check-brick-pad's run of brick-pad.c itself (the Brick kernel's
 * patches 0009, 0010, 0039, 0043 and 0057, applied by
 * plastron/scripts/brick-pad-check.py) on a computer: its probe on the
 * Brick's and the Brick Pro's device tree nodes as dtc compiles them
 * (nodes.h, which the script writes), its keys and sticks polls against a
 * stand-in for the pins and the I2C bus, its gains in sysfs, its suspend and
 * resume. The kernel's API is kstub.h's; each call lands here. */
#include "world.c"

/* ---- the driver ---- */
#include "brick-pad.c"

static struct platform_device g_pdev;

static void reset(const struct knode *node)
{
	int i;

	for (i = 0; i < g_nmem; i++) free(g_mem[i]);
	g_nmem = 0;
	g_node = node;
	for (i = 0; i < 256; i++) g_level[i] = 1;
	memset(g_requested, 0, sizeof g_requested);
	memset(g_pio, 0, sizeof g_pio);
	memset(g_key_cap, 0, sizeof g_key_cap);
	memset(g_evbit, 0, sizeof g_evbit);
	g_other_caps = 0;
	memset(g_abs, 0, sizeof g_abs);
	memset(g_key, 0, sizeof g_key);
	memset(g_absv, 0, sizeof g_absv);
	memset(g_abs_seen, 0, sizeof g_abs_seen);
	memset(g_key_seen, 0, sizeof g_key_seen);
	g_syncs = 0;
	g_registered = false;
	g_group = NULL;
	g_nwork = 0;
	g_bus_got = g_bus_put = false;
	g_bus_there = true;
	g_bad_msgs = 0;
	g_log[0] = '\0';
	g_action = NULL;
	for (i = 0; i < 2; i++) {
		g_conv[i].fail = false;
		g_conv[i].reads = 0;
	}
	memset(&g_pdev, 0, sizeof g_pdev);
	g_pdev.dev.of_node = &g_np;
}

/* The sysfs file `name`'s show and store */
static struct device_attribute *attr(const char *name)
{
	int i;

	for (i = 0; g_group && g_group->attrs[i]; i++)
		if (!strcmp(g_group->attrs[i]->name, name))
			return container_of(g_group->attrs[i], struct device_attribute, attr);
	return NULL;
}

static int show(const char *name)
{
	char buf[64] = "";
	struct device_attribute *a = attr(name);

	return a && a->show(&g_pdev.dev, a, buf) > 0 ? atoi(buf) : -1;
}

static long store(const char *name, const char *text)
{
	struct device_attribute *a = attr(name);

	return a ? a->store(&g_pdev.dev, a, text, strlen(text)) : -999;
}

/* One stick frame through the poll: the left and the right converters' X
 * and Y, then the sticks' work run once */
static void frame(unsigned lx, unsigned ly, unsigned rx, unsigned ry)
{
	reading(0, lx, ly);
	reading(1, rx, ry);
	memset(g_abs_seen, 0, sizeof g_abs_seen);
	run_work();
}

static void the_brick(void)
{
	int i, codes = 0, err;
	unsigned long delay[4];
	bool freezable[4];

	printf("the Brick's node:\n");
	reset(&NODE_BRICK);
	err = kstub_driver->probe(&g_pdev);
	CK(err == 0, "it probes (%d: %s)", err, g_log);
	CK(g_registered && !strcmp(g_input.name, "Brick Gamepad") && !strcmp(g_input.phys, "brick-pad/input0") &&
	   g_input.id.bustype == BUS_HOST, "the same input device as before: Brick Gamepad, brick-pad/input0, BUS_HOST");
	for (i = 0; i < 0x300; i++) codes += g_key_cap[i];
	CK(codes == BRICK_N, "its %d keys' codes and no other (%d)", BRICK_N, codes);
	for (i = 0; i < BRICK_N; i++) {
		CK(g_key_cap[BRICK_KEYS[i].code] && g_requested[BRICK_KEYS[i].gpio], "%s: pin %d, code 0x%x",
		   BRICK_KEYS[i].name, BRICK_KEYS[i].gpio, BRICK_KEYS[i].code);
		CK(pull_of(BRICK_KEYS[i].gpio) == 1, "%s: pin %d pulled up", BRICK_KEYS[i].name, BRICK_KEYS[i].gpio);
	}
	for (i = 0; i < 8; i++) CK(!g_abs[i].set, "no axis (%d)", i);
	CK(!g_group && !g_bus_got, "no sticks: no gain files, no I2C bus");
	CK(pending(delay, freezable) == 1 && delay[0] == 0 && freezable[0], "the keys' poll queued, freezable, now");
	run_work();
	CK(g_syncs == 1 && pending(delay, freezable) == 1 && delay[0] == 10 && freezable[0],
	   "a poll reports a frame and comes again in 10 ms, freezable");
	for (i = 0; i < BRICK_N; i++) CK(g_key_seen[BRICK_KEYS[i].code] && g_key[BRICK_KEYS[i].code] == 0, "%s up", BRICK_KEYS[i].name);
	g_level[BRICK_KEYS[0].gpio] = 0;
	run_work();
	CK(g_key[BRICK_KEYS[0].code] == 1 && g_key[BRICK_KEYS[1].code] == 0, "%s's pin low: its press", BRICK_KEYS[0].name);
	g_level[BRICK_KEYS[0].gpio] = 1;
	run_work();
	CK(g_key[BRICK_KEYS[0].code] == 0, "and up again");
	CK(kstub_driver->driver.pm->suspend(&g_pdev.dev) == 0 && pending(NULL, NULL) == 0, "suspend: no poll left");
	CK(kstub_driver->driver.pm->resume(&g_pdev.dev) == 0 && pending(delay, freezable) == 1 && delay[0] == 0 &&
	   freezable[0], "resume: the keys' poll again, now");
	CK(kstub_driver->remove(&g_pdev) == 0 && pending(NULL, NULL) == 0, "removed: no poll left");
	CK(!strcmp(kstub_driver->driver.name, "brick-pad") &&
	   !strcmp(kstub_driver->driver.of_match_table[0].compatible, "zyperos,brick-pad"),
	   "the driver brick-pad, for compatible zyperos,brick-pad");
}

static void the_brick_pro(void)
{
	int i, codes = 0, err;
	unsigned long delay[4];
	bool freezable[4];
	static const unsigned AX[4] = { ABS_X, ABS_Y, ABS_RX, ABS_RY };

	printf("the Brick Pro's node:\n");
	reset(&NODE_BRICKPRO);
	/* Where the sticks rest as the driver starts: the left at 2048 both
	 * ways, the right a little off */
	reading(0, 2048, 2048);
	reading(1, 2000, 2100);
	err = kstub_driver->probe(&g_pdev);
	CK(err == 0, "it probes (%d: %s)", err, g_log);
	for (i = 0; i < 0x300; i++) codes += g_key_cap[i];
	CK(codes == BRICKPRO_N, "its %d keys' codes and no other (%d)", BRICKPRO_N, codes);
	for (i = 0; i < BRICKPRO_N; i++)
		CK(g_key_cap[BRICKPRO_KEYS[i].code] && g_requested[BRICKPRO_KEYS[i].gpio] && pull_of(BRICKPRO_KEYS[i].gpio) == 1,
		   "%s: pin %d pulled up, code 0x%x", BRICKPRO_KEYS[i].name, BRICKPRO_KEYS[i].gpio, BRICKPRO_KEYS[i].code);
	for (i = 0; i < 4; i++)
		CK(g_abs[AX[i]].set && g_abs[AX[i]].min == -1800 && g_abs[AX[i]].max == 1800 && g_abs[AX[i]].fuzz == 7 &&
		   g_abs[AX[i]].flat == 0, "axis %u: -1800..1800, fuzz 7, no flat", AX[i]);
	CK(g_bus_got && g_conv[0].reads == 1 && g_conv[1].reads == 1 && !g_bad_msgs,
	   "each converter read once at the start, for its middle, as TrimUI's daemon reads it");
	CK(g_group != NULL, "the gain files");
	CK(pending(delay, freezable) == 2 && delay[0] == 0 && delay[1] == 0 && freezable[0] && freezable[1],
	   "both polls queued, freezable, now");
	run_work();
	CK(pending(delay, freezable) == 2 && freezable[0] && freezable[1] &&
	   ((delay[0] == 10 && delay[1] == 16) || (delay[0] == 16 && delay[1] == 10)),
	   "the keys again in 10 ms, the sticks in 16");
	CK(g_abs_seen[ABS_X] && g_absv[ABS_X] == 0 && g_absv[ABS_Y] == 0 && g_absv[ABS_RX] == 0 && g_absv[ABS_RY] == 0,
	   "at rest: the middle");

	/* TrimUI's defaults: 2750 (702 over the middle) and 1450 (598 under)
	 * are full scale, the reading's positive side reported negative */
	frame(2750, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -1800 && g_absv[ABS_Y] == 0, "left at 2750: full left (%d)", g_absv[ABS_X]);
	frame(1450, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == 1800, "left at 1450: full right (%d)", g_absv[ABS_X]);
	frame(2048, 2750, 2000, 2100);
	CK(g_absv[ABS_Y] == -1800 && g_absv[ABS_X] == 0, "up: Y at 2750, full up (%d)", g_absv[ABS_Y]);
	frame(2048 + 351, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -(351 * 257 / 100), "half way: %d", g_absv[ABS_X]);
	/* The dead middle, round, 180 of 1800 after the gains */
	frame(2048 + 40, 2048 - 35, 2000, 2100);
	CK(g_absv[ABS_X] == 0 && g_absv[ABS_Y] == 0, "inside the dead middle (102, -105: 146 out): still (%d %d)",
	   g_absv[ABS_X], g_absv[ABS_Y]);
	frame(2048 + 80, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -(80 * 257 / 100), "past it: as it is, no step taken out (%d)", g_absv[ABS_X]);
	frame(2048 + 60, 2048 + 60, 2000, 2100);
	CK(g_absv[ABS_X] == -154 && g_absv[ABS_Y] == -154,
	   "round, not square: 154 each way is 218 out, past it (%d %d)", g_absv[ABS_X], g_absv[ABS_Y]);
	/* The right stick from its own middle */
	frame(2048, 2048, 2000 + 100, 2100 - 100);
	CK(g_absv[ABS_RX] == -257 && g_absv[ABS_RY] == 302, "the right stick from its own middle (%d %d)",
	   g_absv[ABS_RX], g_absv[ABS_RY]);
	/* More than 12 bits: clamped, as the daemon clamps */
	frame(0xffff, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -1800, "a reading over 4095 is 4095: full scale (%d)", g_absv[ABS_X]);

	/* The gains in sysfs, named by the reported direction: an inverted
	 * axis's negative is the reading's positive side */
	CK(show("abs_x_neg_tuning") == 257 && show("abs_x_pos_tuning") == 302 && show("abs_ry_neg_tuning") == 257 &&
	   show("abs_ry_pos_tuning") == 302, "the tree's gains, by the reported direction");
	CK(store("abs_x_neg_tuning", "100\n") > 0 && show("abs_x_neg_tuning") == 100, "a gain written");
	frame(2750, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -702, "...taken at the next poll (%d)", g_absv[ABS_X]);
	frame(1450, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == 1800, "the other way's own (%d)", g_absv[ABS_X]);
	CK(store("abs_x_neg_tuning", "0") == -EINVAL && store("abs_x_neg_tuning", "1001") == -EINVAL &&
	   store("abs_x_neg_tuning", "x") == -EINVAL && show("abs_x_neg_tuning") == 100, "1 to 1000 only");
	{
		static const char *const names[8] = { "abs_x_neg_tuning", "abs_x_pos_tuning", "abs_y_neg_tuning",
		                                       "abs_y_pos_tuning", "abs_rx_neg_tuning", "abs_rx_pos_tuning",
		                                       "abs_ry_neg_tuning", "abs_ry_pos_tuning" };

		for (i = 0; i < 8; i++) CK(store(names[i], "100") > 0, "%s written", names[i]);
	}
	frame(2750, 1450, 2000 - 300, 2100 + 300);
	CK(g_absv[ABS_X] == -702 && g_absv[ABS_Y] == 598 && g_absv[ABS_RX] == 300 && g_absv[ABS_RY] == -300,
	   "at 100 everywhere, the calibration's measure: the distance from the middle, inverted (%d %d %d %d)",
	   g_absv[ABS_X], g_absv[ABS_Y], g_absv[ABS_RX], g_absv[ABS_RY]);

	/* A converter that does not answer: that stick not reported, said,
	 * the other and the keys go on */
	g_conv[1].fail = true;
	g_log[0] = '\0';
	frame(2048 + 400, 2048, 2000, 2100);
	CK(g_abs_seen[ABS_X] && !g_abs_seen[ABS_RX] && !g_abs_seen[ABS_RY] && strstr(g_log, "0x28") != NULL,
	   "the right converter failing: the left reported, the right not, and said (%s)", g_log);
	g_conv[1].fail = false;

	/* Sleep: no poll left to read a pin or the bus; both again after */
	CK(kstub_driver->driver.pm->suspend(&g_pdev.dev) == 0 && pending(NULL, NULL) == 0, "suspend: no poll left");
	CK(kstub_driver->driver.pm->resume(&g_pdev.dev) == 0 && pending(delay, freezable) == 2 && delay[0] == 0 &&
	   delay[1] == 0 && freezable[0] && freezable[1], "resume: both polls again, now");
	CK(kstub_driver->remove(&g_pdev) == 0 && pending(NULL, NULL) == 0 && !g_group, "removed: no poll, no files");
	if (g_action) g_action(g_action_data);
	CK(g_bus_put, "the bus given back");
	CK(!g_bad_msgs, "every transfer the register, then four bytes");
}

static void refusals(void)
{
	printf("a node it cannot read:\n");
	reset(&NODE_BRICKPRO);
	g_bus_there = false;
	CK(kstub_driver->probe(&g_pdev) == -EPROBE_DEFER && !g_registered, "the sticks' bus not there yet: later");
	reset(&NODE_MISMATCH);
	CK(kstub_driver->probe(&g_pdev) == -EINVAL && !g_registered, "a code fewer than pins: refused");
	reset(&NODE_NOADDRS);
	CK(kstub_driver->probe(&g_pdev) == -EINVAL && !g_registered, "a sticks bus without addresses: refused");
}

int main(void)
{
	the_brick();
	the_brick_pro();
	refusals();
	if (fails) {
		printf("brick-pad: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("brick-pad: %d checks passed\n", checks);
	return 0;
}
