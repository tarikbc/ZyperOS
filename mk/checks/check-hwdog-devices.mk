CHECKS += check-hwdog-devices
#| every handheld's image pets its chip's watchdog with plastron's hwdog, from its plastron flavor:
#| `BR2_PACKAGE_HWDOG=y` in its Buildroot config; the inittab its image carries starts `hwdog -b` on
#| a sysinit line and `hwdog` on a respawn line with the same note, a note in `/sys` after `mount
#| -a`, and nothing else in its overlays' `etc/` writes `/dev/watchdog`; its kernel config has
#| `CONFIG_WATCHDOG` and the SoC's driver built in (the A133's `SUNXI_WATCHDOG`, the RK3326's
#| `DW_WATCHDOG`), no `CONFIG_WATCHDOG_NOWAYOUT=y`, and for a note in an nvmem file `CONFIG_NVMEM`
#| and a kernel patch that registers it; the device tree it boots has the watchdog on (the A133's
#| node not disabled, the RK3326's `&wdt` turned on)

check-hwdog-devices:
	@sh tools/hwdog-devices-check.sh
