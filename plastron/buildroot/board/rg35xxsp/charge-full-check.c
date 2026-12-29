/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the RG35XX SP's battery status at the end of a charge:
 * the driver's own choice of a status (charge-full-driver.c) with the kernel
 * patch on it (patches/linux/0166-...-a-finished-charge-reads-full-on-
 * the-axp717.patch), as driver.c, run here on every value PMU status 2
 * (register 0x01) can hold and on those it held on a unit through the end
 * of a charge. plastron's `make charge-full-check` builds driver.c and runs
 * this; no Docker, no kernel, no device. Every check states the rule it
 * holds, so a failure says which one broke.
 */
#include <errno.h>
#include <stdio.h>

/* linux/bits.h and linux/bitfield.h, for a 32-bit register value */
#define GENMASK(h, l)        ((~0u >> (31 - (h))) & (~0u << (l)))
#define FIELD_GET(mask, reg) (((reg) & (mask)) / ((mask) & -(mask)))
#define BIT(n)               (1u << (n))

/* include/linux/power_supply.h's order */
enum {
	POWER_SUPPLY_STATUS_UNKNOWN = 0,
	POWER_SUPPLY_STATUS_CHARGING,
	POWER_SUPPLY_STATUS_DISCHARGING,
	POWER_SUPPLY_STATUS_NOT_CHARGING,
	POWER_SUPPLY_STATUS_FULL,
};

enum power_supply_property {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_ONLINE,
};

union power_supply_propval { int intval; };

/* The chip: its two registers the driver's part reads, and a read that fails */
enum { AXP717_ON_INDICATE, AXP717_PMU_STATUS_2 };
struct regmap { int regs[2], error; };
struct axp20x_batt_ps { struct regmap *regmap; };
struct power_supply { struct axp20x_batt_ps drv; };

static struct axp20x_batt_ps *power_supply_get_drvdata(struct power_supply *psy)
{
	return &psy->drv;
}

static int regmap_read(struct regmap *map, int reg, int *val)
{
	if (map->error) return map->error;
	*val = map->regs[reg];
	return 0;
}

#include "driver.c"

/* What the battery's `status` says with this in PMU status 2 */
static int status_of(int reg)
{
	struct regmap map = { .regs = { 0, reg } };
	struct power_supply psy = { { &map } };
	union power_supply_propval val = { -1 };

	return axp717_battery_get_prop(&psy, POWER_SUPPLY_PROP_STATUS, &val) ? -1 : val.intval;
}

static int checks, failed;

static void check(int ok, const char *rule)
{
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAIL: %s\n", rule);
	}
}

int main(void)
{
	unsigned int state;

	/* The unit's own readings, 24 December 2026, charging to 4.1 V */
	check(axp717_standby_status(0x94) == POWER_SUPPLY_STATUS_FULL,
	      "0x94, standby with the charge done, is Full");
	check(axp717_standby_status(0x95) == POWER_SUPPLY_STATUS_NOT_CHARGING,
	      "0x95, standby and not charging, is Not charging");

	/* Of the charger's eight states only 4 is a finished charge */
	for (state = 0; state < 8; state++)
		check((axp717_standby_status(0x90 | state) == POWER_SUPPLY_STATUS_FULL) == (state == 4),
		      "only the charger's state 4 is Full");

	/* The register's other bits change nothing */
	check(axp717_standby_status(0x04) == POWER_SUPPLY_STATUS_FULL,
	      "state 4 is Full whatever bits 7:3 hold");
	check(axp717_standby_status(0xfc) == POWER_SUPPLY_STATUS_FULL,
	      "state 4 is Full with every other bit set");
	check(axp717_standby_status(0xf8) == POWER_SUPPLY_STATUS_NOT_CHARGING,
	      "state 0 is Not charging with every other bit set");

	/* The whole choice. Bits 6:5 say which way the current goes, and the
	 * charger's state counts in standby alone: with the same low bits a
	 * battery that charges, or runs the handheld with the cable out, says so */
	check(status_of(0x94) == POWER_SUPPLY_STATUS_FULL, "0x94, standby with the charge done, reads Full");
	check(status_of(0x95) == POWER_SUPPLY_STATUS_NOT_CHARGING, "0x95, standby and not charging, reads Not charging");
	check(status_of(0xb3) == POWER_SUPPLY_STATUS_CHARGING, "0xb3, constant voltage, reads Charging");
	check(status_of(0xb4) == POWER_SUPPLY_STATUS_CHARGING, "0xb4, charging with state 4, reads Charging and not Full");
	check(status_of(0xd4) == POWER_SUPPLY_STATUS_DISCHARGING, "0xd4, discharging with state 4, reads Discharging and not Full");
	check(status_of(0xf4) == POWER_SUPPLY_STATUS_UNKNOWN, "0xf4, a direction that is none, reads Unknown");
	for (state = 0; state < 256; state++) {
		static const int way[] = { POWER_SUPPLY_STATUS_NOT_CHARGING, POWER_SUPPLY_STATUS_CHARGING,
		                           POWER_SUPPLY_STATUS_DISCHARGING, POWER_SUPPLY_STATUS_UNKNOWN };
		int dir = (state >> 5) & 3, want = !dir && (state & 7) == 4 ? POWER_SUPPLY_STATUS_FULL : way[dir];

		check(status_of((int)state) == want, "each value reads as bits 6:5 say, Full in standby with state 4 alone");
	}
	{
		struct regmap map = { .regs = { 0, 0x94 }, .error = -EIO };
		struct power_supply gone = { { &map } };
		union power_supply_propval val = { -1 };

		check(axp717_battery_get_prop(&gone, POWER_SUPPLY_PROP_STATUS, &val) == -EIO && val.intval == -1,
		      "a register that cannot be read is an error, no status");
	}

	printf("rg35xxsp charge-full-check: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
