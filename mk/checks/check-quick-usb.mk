CHECKS += check-quick-usb
#| Quick Settings > USB on a stand-in USB bus. Check the power request, disconnect warning,
#| computer and charger, fixed supply, pin policy and onboard radios on RK3326, including a board without an external data port.

check-quick-usb: native
	@python3 tools/quick-usb-check.py
