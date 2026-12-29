/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * The AXP717's battery status in Linux 7.2, before ZyperOS's patches:
 * drivers/power/supply/axp20x_battery.c's lines 36 to 43 and 425 to 468 as
 * they stand there, cut after the status. plastron's `make
 * charge-full-check` puts patches/linux/0166-...patch on this file and runs
 * the function that comes out, so its test is of the whole choice of a
 * status and not of the patch's rule alone.
 *
 * Copyright 2016 Free Electrons NextThing Co.
 *	Quentin Schulz <quentin.schulz@free-electrons.com>
 */
#define AXP717_PWR_STATUS_MASK		GENMASK(6, 5)
#define AXP717_PWR_STATUS_BAT_STANDBY	0
#define AXP717_PWR_STATUS_BAT_CHRG	1
#define AXP717_PWR_STATUS_BAT_DISCHRG	2

#define AXP20X_PWR_OP_BATT_PRESENT	BIT(5)
#define AXP20X_PWR_OP_BATT_ACTIVATED	BIT(3)
#define AXP717_PWR_OP_BATT_PRESENT	BIT(3)

static inline int cut_here(void)
{
	return 0;
}

static int axp717_battery_get_prop(struct power_supply *psy,
				   enum power_supply_property psp,
				   union power_supply_propval *val)
{
	struct axp20x_batt_ps *axp20x_batt = power_supply_get_drvdata(psy);
	int ret = 0, reg;

	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
	case POWER_SUPPLY_PROP_ONLINE:
		ret = regmap_read(axp20x_batt->regmap, AXP717_ON_INDICATE,
				  &reg);
		if (ret)
			return ret;

		val->intval = FIELD_GET(AXP717_PWR_OP_BATT_PRESENT, reg);
		return 0;

	case POWER_SUPPLY_PROP_STATUS:
		ret = regmap_read(axp20x_batt->regmap, AXP717_PMU_STATUS_2,
				  &reg);
		if (ret)
			return ret;

		switch (FIELD_GET(AXP717_PWR_STATUS_MASK, reg)) {
		case AXP717_PWR_STATUS_BAT_STANDBY:
			val->intval = POWER_SUPPLY_STATUS_NOT_CHARGING;
			return 0;

		case AXP717_PWR_STATUS_BAT_CHRG:
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
			return 0;

		case AXP717_PWR_STATUS_BAT_DISCHRG:
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
			return 0;

		default:
			val->intval = POWER_SUPPLY_STATUS_UNKNOWN;
			return 0;
		}

	default:
		return -EINVAL;
	}
}
