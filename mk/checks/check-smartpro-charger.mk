CHECKS += check-smartpro-charger
#| what the TrimUI Smart Pro asks of the cable (its kernel's patch 0018), as plastron's `make
#| charger-input-check` holds it: the driver's seven functions out of the patch and the two currents
#| out of its device tree, against a PMIC of registers. 500 mA at each plug-in and at the start; a
#| charger's 2500 mA 5 s after a plug-in and 20 s after a start, with the cable in; never while a
#| computer is on it, one that answers late and one behind another plug too; never while the
#| battery's temperature is not known: a thermistor whose set-up failed, a broken wire, a short, a
#| loose contact, a battery too cold or too warm to charge, each with its line in the log; at the
#| charge limit the input stays at 100 mA and goes back to the right current after; with Type-C in
#| use nothing is written but a computer's 500 mA

check-smartpro-charger:
	@$(MAKE) --no-print-directory -C plastron charger-input-check
