CHECKS += check-hwdog-devices
#@ handhelds
#| every handheld's image pets its chip's watchdog with plastron's hwdog, from its plastron flavor:
#| `BR2_PACKAGE_HWDOG=y` in its Buildroot config; the inittab its image carries starts `hwdog -b` on
#| a sysinit line and `hwdog` on a respawn line with the same note, a note in `/sys` after `mount
#| -a`, and nothing else in its overlays' `etc/` writes `/dev/watchdog`; POWER held through a freeze
#| (the config's `BR2_PACKAGE_HWDOG_POWER_MS` or the inittab's `-p`), where the board has it, is 4 s
#| or more and at least 2 s ahead of the power chip's own cut, and with a power-off under way
#| (`BR2_PACKAGE_HWDOG_POWER_LATE_MS`, `-p MS:LATE`) 1 s to 0.5 s ahead of it, the file that says so
#| (`/run/zyperos-ending`) one for the launcher, launch.sh and hwdog, and both times built in by
#| `hwdog.mk`; its kernel config has
#| `CONFIG_WATCHDOG` and the SoC's driver built in (the A133's `SUNXI_WATCHDOG`, the RK3326's
#| `DW_WATCHDOG`), no `CONFIG_WATCHDOG_NOWAYOUT=y`, and for a note in an nvmem file `CONFIG_NVMEM`
#| and a kernel patch that registers it; the device tree it boots has the watchdog on (the A133's
#| node not disabled, the RK3326's `&wdt` turned on)

check-hwdog-devices:
	@sh tools/hwdog-devices-check.sh
