CHECKS += check-cableway
#| USB File Transfer on the TrimUI Brick and the Smart Pro with a computer on the cable: the way
#| (`plat_cable_way`, a hook whose default is the link) is a computer the plug's probe found
#| (`plat_usb_peer`) for File Transfer from MENU and Computer Connected (xfer_screen's way -1),
#| MENU's row and the empty home's USB tile, while the screen's address and its link lost still
#| follow `plat_cable_link` (the cable's address, not "Cable unplugged", while the link comes),
#| the Pixel 2 and the R36S keep theirs, and `plat_cable_sense` says the link's steps; and usb0
#| brought up on the launcher's link (brick.c's `after_bind` and
#| `plat_usb_link(1)`, never the probe's bind) with the unit's own address (`plat_cable_id`),
#| netmask and udhcpd file, usbgadget's from the boot helper (`tools/cableid.c`, run on a test
#| serial) with usb0's MACs set before any bind, and
#| taken down with the cable's udhcpd stopped when it is let go: `src/device/brick_cablenet.c`
#| run on fake usb0 files, a fake ifconfig and udhcpd (only what is missing done, the hotspot's
#| udhcpd left alone)

check-cableway:
	@sh tools/cableway-check.sh
