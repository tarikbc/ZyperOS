CHECKS += check-battery-temp
#| the battery's temperature on the TrimUI Brick, the Brick Pro and the Smart Pro (their kernel's
#| patch 0086), as plastron's `make battery-temp-check` holds it: the driver's rule out of the patch
#| and the numbers out of the two device trees, against a PMIC of registers that charges by the
#| AXP717's data sheet. The tree's limits (no charge under 0 and over 50 C, half the current under
#| 16 C) and the measuring current whatever a start finds in the register, the limits before the
#| watch, a charge that runs never stopped on the way; each temperature of the tree's table read as
#| it is, past its ends that end; a tree without a thermistor as before, and no temperature made up;
#| a bus that fails is said
check-battery-temp:
	@$(MAKE) --no-print-directory -C plastron battery-temp-check
