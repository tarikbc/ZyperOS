CHECKS += check-r36s-start
#| the R36S's start: its kernel takes the Pixel 2's fbdev as the default DRM client and its fragment
#| names none of its own (DRM's log client never set a mode, so the splash powered the panel after
#| init: lit at 1.43-1.77 s, not the Pixel 2's 0.9), and kernel patch 6 sets fbdev's mode from the DRM
#| bind's work item; the boot card's SDR104 tuning asks for fewer than 360 phases, never 0, in the
#| R36S's tree it boots and the Pixel 2's; the Pixel 2's U-Boot it boots leaves its bootstage record
#| in the device tree (px2.config, patches/0003's room, the binary); and the card's log has the start:
#| `device_bootstage` run on a stand-in record (marks in order, then the accumulated ones, nothing
#| with none) and fbdev's fb0 line (the start's later lines with their times: check-kfollow); and
#| the kernel turns the RK817's 3 A limit on the battery's current off, that bit alone, in the
#| patches the R36S, the Pixel 2 and the G350 share. Host shell, no device

# The R36S's start from POWER to the home (tools/r36s-start-check.sh): host
# shell only, the card log's functions run against stand-in files
check-r36s-start:
	@sh tools/r36s-start-check.sh
