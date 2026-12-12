CHECKS += check-modeswitch
#| a USB Wi-Fi adapter that starts as a CD drive with its Windows driver on it (an RTL8821CU's
#| `0bda:1a2b`) switched to the Wi-Fi device as usb_modeswitch_data's udev rule does it, with no
#| udev: every board with usbrole and Wi-Fi from a USB adapter (the Pixel 2's, the R36S's) takes
#| usb_modeswitch_data, a board with neither (the G350's, the Brick's and the Smart Pro's) none; usbrole's
#| rule (`ur_switch_event`, `ur_switch_config`) replayed on the kernel's events of such a plug,
#| only the whole device's bind (its interfaces made) and only an id the dispatcher has a config
#| for, plain, with an attribute or in its override folder; and usbrole runs the rule's own
#| program, `/lib/udev/usb_modeswitch "/<name>"`, with SIGCHLD at its default, at each bind and
#| for each device there when it starts

check-modeswitch:
	@sh tools/modeswitch-check.sh
