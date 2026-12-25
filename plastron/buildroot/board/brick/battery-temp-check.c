/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the battery's temperature on the TrimUI Brick, Brick Pro and
 * Smart Pro: the functions axp2202_ts_*, taken out of their kernel patch as
 * they stand (linux/patches/0086-*.patch) into ts-rule.c, and every pmu_ line
 * of the two device trees (the Brick Pro's includes the Brick's) into
 * ts-trees.c, run here against a PMIC of registers that charges, or not, by
 * the AXP717's data sheet. The end of the driver's start, from that call on, is
 * in ts-init.c. plastron's `make battery-temp-check` builds it; no
 * Docker, no kernel, no device. Every check states the rule it holds, so a
 * failure says which one broke.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t u32;
typedef uint8_t u8;

#define BIT(n)                  (1u << (n))
#define GENMASK(h, l)           (((~0u) << (l)) & (~0u >> (31 - (h))))
#define ARRAY_SIZE(a)           ((int)(sizeof(a) / sizeof((a)[0])))
#define EIO                     5

/* The kernel's names for the PMIC's registers (linux/mfd/axp2101.h) */
#define AXP2202_TS_CFG          0x50
#define AXP2202_VLTF_CHG        0x54
#define AXP2202_VHTF_CHG        0x55
#define AXP2202_VLTF_WORK       0x56
#define AXP2202_VHTF_WORK       0x57
#define AXP2202_JEITA_CFG       0x58
#define AXP2202_JEITA_CV_CFG    0x59
#define AXP2202_JEITA_COOL      0x5a
#define AXP2202_JEITA_WARM      0x5b
#define AXP2202_ADC_CH_EN0      0xc0
#define AXP2202_ADC_DATA_SEL    0xcd
#define AXP2202_ADC_DATA_H      0xce

static int fails, checks;
#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* A device tree's node: its lines, by name */
struct prop { const char *name; u32 value; };
struct device_node { const struct prop *lines; int n; };

static int of_property_read_u32(const struct device_node *np, const char *name, u32 *out)
{
	int i;

	for (i = 0; i < np->n; i++)
		if (!strcmp(np->lines[i].name, name)) {
			*out = np->lines[i].value;
			return 0;
		}
	return -22;
}

#include "ts-trees.c"

/* The PMIC: its registers, and the thermistor's millivolts at 50 uA */
struct regmap { u8 reg[256]; int pin_mv; int fail_reg; bool charging; bool paused; bool blind_watch; };

/* What the pin shows: with no measuring current, or with the current only
 * for the ADC's TS channel and that channel off, nothing */
static int pin(const struct regmap *m)
{
	static const int uA[4] = { 20, 40, 50, 60 };
	int mode = m->reg[AXP2202_TS_CFG] >> 2 & 3;

	if (!mode || (mode != 3 && !(m->reg[AXP2202_ADC_CH_EN0] & BIT(1)))) return 0;
	return m->pin_mv * uA[m->reg[AXP2202_TS_CFG] & 3] / 50;
}

/* REG 50, bit 4: 0 = the thermistor "will affect the charger". Then it
 * charges between REG 55 (hot, 2 mV a step) and REG 54 (cold, 32 mV) */
static bool charges(const struct regmap *m)
{
	if (m->reg[AXP2202_TS_CFG] & BIT(4)) return true;
	return pin(m) >= m->reg[AXP2202_VHTF_CHG] * 2 && pin(m) <= m->reg[AXP2202_VLTF_CHG] * 32;
}

/* REG 58, 5a, 5b, 59: the charge current's part in the cool and the warm range, in % */
static int part(const struct regmap *m)
{
	static const int fall[4] = { 100, 50, 25, 0 };

	if (!charges(m)) return 0;
	if (!(m->reg[AXP2202_JEITA_CFG] & 1) || m->reg[AXP2202_TS_CFG] & BIT(4)) return 100;
	if (pin(m) > m->reg[AXP2202_JEITA_COOL] * 16) return fall[m->reg[AXP2202_JEITA_CV_CFG] >> 4 & 3];
	if (pin(m) < m->reg[AXP2202_JEITA_WARM] * 8) return fall[m->reg[AXP2202_JEITA_CV_CFG] >> 6 & 3];
	return 100;
}

static int regmap_write(struct regmap *m, unsigned int reg, unsigned int v)
{
	if ((int)reg == m->fail_reg) return -EIO;
	m->reg[reg] = (u8)v;
	if (m->charging && !charges(m)) m->paused = true;
	return 0;
}

static int regmap_update_bits_check(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v, bool *changed)
{
	unsigned int now = (m->reg[reg] & ~mask) | (v & mask);

	*changed = now != m->reg[reg];
	return *changed || (int)reg == m->fail_reg ? regmap_write(m, reg, now) : 0;
}

static int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v)
{
	bool changed;

	return regmap_update_bits_check(m, reg, mask, v, &changed);
}

/* The ADC's data: the channel that REG CD chose, 0.5 mV a step */
static int regmap_bulk_read(struct regmap *m, unsigned int reg, u8 *to, int n)
{
	int raw = m->reg[AXP2202_ADC_DATA_SEL] & 3 ? 0x1234 : pin(m) * 2;

	if ((int)reg == m->fail_reg) return -EIO;
	if (reg != AXP2202_ADC_DATA_H || n != 2) { fails++; printf("FAIL: the ADC's data read from 0x%x, %d bytes\n", reg, n); }
	to[0] = (u8)(0xc0 | raw >> 8);   /* bits 7:6 are not the reading's */
	to[1] = (u8)raw;
	return 0;
}

static void usleep_range(int from, int to) { (void)from; (void)to; }

#include "ts-rule.c"

static struct regmap pmic;
static struct axp2202_ts ts;

/* The end of axp2202_init_chip: under 0 the probe stops, and with it the
 * level, the cable and the shut-down at an empty battery */
struct device { const struct device_node *of_node; };
struct axp2202_device_info { struct regmap *regmap; struct device *dev; struct axp2202_ts ts; };
static int errors;
#define dev_err(dev, ...) ((void)(dev), errors++)
static int init_end(struct axp2202_device_info *di)
{
	int ret = 0, ts = 0;

	(void)ts;
#include "ts-init.c"

/* What a start may find: the chip's own values after it had no power (data
 * sheet, REG 50 to 5b, c0), but for REG 50 */
static void chip(u8 cfg, int mv)
{
	memset(&pmic, 0, sizeof pmic);
	memset(&ts, 0, sizeof ts);
	pmic.fail_reg = -1;
	pmic.pin_mv = mv;
	pmic.reg[AXP2202_TS_CFG] = cfg;
	pmic.reg[AXP2202_VLTF_CHG] = 0x29;
	pmic.reg[AXP2202_VHTF_CHG] = 0x58;
	pmic.reg[AXP2202_VLTF_WORK] = 0x3e;
	pmic.reg[AXP2202_VHTF_WORK] = 0x4c;
	pmic.reg[AXP2202_JEITA_CV_CFG] = 0x14;
	pmic.reg[AXP2202_JEITA_COOL] = 0x37;
	pmic.reg[AXP2202_JEITA_WARM] = 0x1e;
	pmic.reg[AXP2202_ADC_CH_EN0] = 0x03;
	pmic.charging = charges(&pmic);
}

static int temp(void)
{
	int tenths = 9999;

	CHECK(axp2202_ts_read(&pmic, &ts, &tenths) == 0, "the temperature read");
	return tenths;
}

/* The millivolts of the tree's own table, and the temperature of each */
static int table(const struct device_node *np, int i)
{
	char name[32];
	u32 v = 0;

	snprintf(name, sizeof name, "pmu_bat_temp_para%d", i + 1);
	of_property_read_u32(np, name, &v);
	return (int)v;
}
static const int celsius[16] = { -25, -15, -10, -5, 0, 5, 10, 20, 30, 40, 45, 50, 55, 60, 70, 80 };

static void tree(const char *who, const struct device_node *np)
{
	/* Left there by: the chip itself, ZyperOS before this rule, TrimUI's
	 * kernel after ZyperOS, TrimUI's boot loader, nobody */
	static const u8 left[] = { 0x06, 0x10, 0x02, 0x0e, 0x1f, 0x00 };
	unsigned int k;
	int i;

	for (k = 0; k < sizeof left; k++) {
		chip(left[k], table(np, 7));   /* 20 C */
		CHECK(axp2202_ts_start(&pmic, np, &ts) == 0, "%s: set up", who);
		CHECK(pmic.reg[AXP2202_TS_CFG] == 0x0e,
		      "%s: from 0x%02x the charger looks at the thermistor, its current on at 50 uA: 0x0e, not 0x%02x",
		      who, left[k], pmic.reg[AXP2202_TS_CFG]);
		CHECK(charges(&pmic) && part(&pmic) == 100, "%s: from 0x%02x it charges at 20 C, with its whole current", who, left[k]);
		CHECK(!pmic.paused, "%s: from 0x%02x a charge that ran does not stop on the way", who, left[k]);
		CHECK(temp() == 200, "%s: from 0x%02x 20.0 C is read, not %d", who, left[k], temp());
	}

	/* The tree's limits, which are TrimUI's */
	chip(0x10, 500);
	pmic.reg[AXP2202_ADC_CH_EN0] = 0x01;
	axp2202_ts_start(&pmic, np, &ts);
	CHECK(pmic.reg[AXP2202_VLTF_CHG] == 0x2b && pmic.reg[AXP2202_VHTF_CHG] == 0x67,
	      "%s: the charge's cold and hot limits 0x2b and 0x67, not 0x%02x and 0x%02x", who,
	      pmic.reg[AXP2202_VLTF_CHG], pmic.reg[AXP2202_VHTF_CHG]);
	CHECK(pmic.reg[AXP2202_VLTF_WORK] == 0x44 && pmic.reg[AXP2202_VHTF_WORK] == 0x4b,
	      "%s: the battery's cold and hot limits 0x44 and 0x4b, not 0x%02x and 0x%02x", who,
	      pmic.reg[AXP2202_VLTF_WORK], pmic.reg[AXP2202_VHTF_WORK]);
	CHECK(pmic.reg[AXP2202_JEITA_CFG] == 0x01 && pmic.reg[AXP2202_JEITA_COOL] == 0x2d &&
	      pmic.reg[AXP2202_JEITA_WARM] == 0x18 && pmic.reg[AXP2202_JEITA_CV_CFG] == 0x54,
	      "%s: half the current when cool or warm, from 0x2d and 0x18: %02x %02x %02x %02x", who,
	      pmic.reg[AXP2202_JEITA_CFG], pmic.reg[AXP2202_JEITA_COOL], pmic.reg[AXP2202_JEITA_WARM],
	      pmic.reg[AXP2202_JEITA_CV_CFG]);
	CHECK(pmic.reg[AXP2202_ADC_CH_EN0] == 0x03, "%s: the ADC's thermistor channel on, the others left alone", who);

	/* The next start, a charge running since the last one: at any temperature
	 * that it may run at, it goes on */
	for (i = 5; i < 11; i++) {
		chip(0x0e, table(np, i));
		axp2202_ts_start(&pmic, np, &ts);
		pmic.charging = charges(&pmic);
		pmic.paused = false;
		CHECK(axp2202_ts_start(&pmic, np, &ts) == 0 && pmic.charging && !pmic.paused,
		      "%s: the next start does not stop a charge at %d C", who, celsius[i]);
	}

	/* By temperature, over the tree's own table. The two limits themselves,
	 * 0 and 50 C, are left out: the registers' steps move them by a hair */
	for (i = 0; i < 16; i++) {
		bool want = celsius[i] >= 0 && celsius[i] <= 50;

		pmic.pin_mv = table(np, i);
		CHECK(charges(&pmic) == want || celsius[i] == 0 || celsius[i] == 50, "%s: at %d C it %s", who, celsius[i], want ? "charges" : "does not charge");
		CHECK(!charges(&pmic) || part(&pmic) == (celsius[i] < 16 ? 50 : 100), "%s: at %d C with %d%% of its current", who,
		      celsius[i], part(&pmic));
		CHECK(temp() == celsius[i] * 10, "%s: %d.0 C is read, not %d", who, celsius[i], temp());
	}
	pmic.pin_mv = (table(np, 7) + table(np, 8)) / 2;
	CHECK(temp() >= 245 && temp() <= 255, "%s: between 20 and 30 C, about 25: %d", who, temp());
	pmic.pin_mv = 0;
	CHECK(temp() == 800, "%s: past the table's hot end, its last value: %d", who, temp());
	pmic.pin_mv = 8000;
	CHECK(temp() == -250, "%s: past its cold end, its first: %d", who, temp());
	pmic.pin_mv = table(np, 8);
	pmic.reg[AXP2202_ADC_DATA_SEL] = 0xa1;
	CHECK(temp() == 300, "%s: the ADC shows the thermistor whatever it showed before: %d", who, temp());
	CHECK(pmic.reg[AXP2202_ADC_DATA_SEL] == 0xa0, "%s: and only its two bits change", who);
}

int main(void)
{
	static const struct prop none[] = { { "pmu_bat_charge_ltf", 1390 }, { "pmu_bat_charge_htf", 206 } };
	static const struct prop off[] = { { "pmu_bat_temp_enable", 0 }, { "pmu_bat_charge_ltf", 1390 } };
	static const struct prop plain[] = { { "pmu_bat_temp_enable", 1 }, { "pmu_bat_charge_ltf", 1390 },
	                                     { "pmu_bat_charge_htf", 206 } };
	const struct device_node trees[] = { { none, 2 }, { off, 2 } };
	const struct device_node bare = { plain, 3 };
	int i, was;

	tree("Brick", &brick_node);
	tree("Smart Pro", &smartpro_node);

	/* A board with no thermistor says so: nothing watched, as before */
	for (i = 0; i < 2; i++) {
		chip(0x0e, 0);
		CHECK(axp2202_ts_start(&pmic, &trees[i], &ts) == 0 && pmic.reg[AXP2202_TS_CFG] == 0x10,
		      "a tree without a thermistor: it stays out of the charger, 0x10 and not 0x%02x", pmic.reg[AXP2202_TS_CFG]);
		CHECK(charges(&pmic) && pmic.reg[AXP2202_VLTF_CHG] == 0x29, "it charges, and the chip's limits stay");
		CHECK(temp() == 0, "and no temperature is made up: %d", temp());
	}

	/* A tree with the limits alone: no cool and warm range, no table */
	chip(0x10, 500);
	pmic.reg[AXP2202_JEITA_CFG] = 1;
	CHECK(axp2202_ts_start(&pmic, &bare, &ts) == 0 && pmic.reg[AXP2202_TS_CFG] == 0x0e && charges(&pmic),
	      "the limits alone are enough to charge by");
	CHECK(pmic.reg[AXP2202_JEITA_CFG] == 0, "no cool and warm range in the tree: none in the chip");
	was = temp();
	CHECK(was == 0, "with no table no temperature is made up: %d", was);

	/* The bus fails */
	for (i = 0; i < 2; i++) {
		static const int reg[2] = { AXP2202_VHTF_CHG, AXP2202_TS_CFG };

		chip(0x10, 500);
		pmic.fail_reg = reg[i];
		CHECK(axp2202_ts_start(&pmic, &brick_node, &ts) == -EIO, "a write that fails is said (0x%02x)", (unsigned)reg[i]);
		CHECK(pmic.reg[AXP2202_TS_CFG] & BIT(4), "and the charger does not go by limits that are not there");
	}
	chip(0x10, 500);
	axp2202_ts_start(&pmic, &brick_node, &ts);
	pmic.fail_reg = AXP2202_ADC_DATA_H;
	CHECK(axp2202_ts_read(&pmic, &ts, &was) == -EIO, "a read that fails is said");

	/* A thermistor that cannot be set up is said once, and the driver starts */
	for (i = -1; i < 10; i++) {
		static const int reg[10] = { AXP2202_ADC_CH_EN0, AXP2202_TS_CFG, AXP2202_VLTF_CHG, AXP2202_VHTF_CHG,
			AXP2202_VLTF_WORK, AXP2202_VHTF_WORK, AXP2202_JEITA_COOL, AXP2202_JEITA_WARM,
			AXP2202_JEITA_CV_CFG, AXP2202_JEITA_CFG };
		struct device dev = { &smartpro_node };
		struct axp2202_device_info di = { .regmap = &pmic, .dev = &dev };

		chip(0x10, 500);
		pmic.fail_reg = i < 0 ? -1 : reg[i];
		errors = 0;
		was = init_end(&di);
		CHECK(was == 0, "the driver starts with an error at 0x%02x: %d", (unsigned)pmic.fail_reg & 0xff, was);
		CHECK(errors == (i >= 0) && di.ts.table == (i < 0), "said once (%d), and no temperature from it", errors);
	}

	printf("battery-temp-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
