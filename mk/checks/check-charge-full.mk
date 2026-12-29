CHECKS += check-charge-full
#| the RG35XX SP's battery status at the end of a charge (plastron's
#| `0166-power-supply-axp20x_battery-a-finished-charge-reads-full-on-the-axp717.patch`), as
#| plastron's `make charge-full-check` holds it: the patch in the series, put on the driver's own
#| choice of a status as Linux 7.2 has it, and the function that comes out run on every value of PMU
#| status 2; a unit's readings at the end of a charge to 4.1 V, 0x94 (standby, charge done) Full and
#| 0x95 (standby, not charging) Not charging; of the charger's eight states only 4 is Full, and in
#| standby alone: with the same low bits a battery that charges reads Charging (0xb4) and one that
#| runs the handheld reads Discharging (0xd4)
check-charge-full:
	@$(MAKE) --no-print-directory -C plastron charge-full-check
