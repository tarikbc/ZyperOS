CHECKS += check-sysrq
#| the kernel of every handheld in config/handhelds has SysRq, which the launcher's watchdog
#| restarts a frozen handheld through (`/proc/sysrq-trigger`, `src/wdog.h`), read from the config
#| its kernel is built from, found from the plastron flavor of its image (its own, or the one
#| config/handhelds says carries it) (`tools/kernelcfg.sh`: on the A133
#| `<board>_defconfig` as the Brick's kernel patches and then the board's own leave it, else the
#| custom config its Buildroot config names with the kernel fragments over it: the Pixel 2's
#| `linux.config`, the R36S's with its fragment); a handheld whose kernel config is not found that
#| way fails; and the Brick's kernel before its patch 0049 fails

check-sysrq:
	@sh tools/sysrq-check.sh
