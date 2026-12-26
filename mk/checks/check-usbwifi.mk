CHECKS += check-usbwifi
#| SSH over USB in a Wi-Fi adapter's way is said where Wi-Fi is looked for (DESIGN.md 11.36): the real
#| launcher in desk mode's dummy window as the R36S, with desk mode's stand-in cable, a stand-in
#| usbrole and a stand-in adapter. With the switch on and no adapter seen, MENU > Connections' first
#| row is Wi-Fi, "Turn off SSH over USB first"; A opens the Developer page with the cursor on SSH over
#| USB, and B comes back to the row; turned off there, the row is Wi-Fi's own once the adapter is up,
#| or gone with no adapter in until one is plugged in, the menu open all along; off from the start
#| there is no row, and with a radio seen the row is Wi-Fi's own. Every wait is for an event
#| (tools/deskwalk.py)

# The port kept for a computer gives an adapter no 5 V, so wlan0 never came,
# Connections had no Wi-Fi row, and nothing said the switch was why
check-usbwifi: native
	@python3 tools/usbwifi-check.py
