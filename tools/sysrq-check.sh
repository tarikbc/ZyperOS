#!/bin/sh
# Every handheld's kernel has SysRq (CONFIG_MAGIC_SYSRQ), for the launcher's
# watchdog: its restart of a frozen handheld is /proc/sysrq-trigger, "s" then
# "b" (src/wdog.h), and a kernel without SysRq has no such file. The Brick's
# and the Smart Pro's had none from patch 0019 to 2026-11-30, and a Smart Pro
# whose GPU locked up said its restart and ran on.
#
# Every handheld in config/handhelds, each read from the config its kernel
# is built from, found from its plastron flavor (tools/kernelcfg.sh): the
# Pixel 2's linux.config, which the R36S's takes with its fragment, and
# brick_defconfig and smartpro_defconfig as their patch series leave them.
# The option must be "=y" as the last word on it in those files, in their
# order. A handheld whose kernel config is not found that way fails, so a
# new one is read here from the day it is listed.
set -u
cd "$(dirname "$0")/.."
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# 1. Each handheld's kernel
n=0
for d in $(kernel_handhelds); do
	n=$((n + 1))
	if ! kernel_configs "$d" "$T"; then
		bad "$d (config/handhelds): $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	if [ -z "$(kernel_unset MAGIC_SYSRQ -- $KCFG)" ]; then
		ok "$d's kernel ($KWHAT) has SysRq"
	else
		bad "$d's kernel ($KWHAT) has no SysRq"
	fi
done
[ "$n" -gt 0 ] || bad "config/handhelds names no handheld: this check read no kernel"

# 2. The Brick's kernel as it was before 2026-11-30 (its patches before
# 0049, which gave SysRq back) fails here
if f=$(kernel_a133 brick "$T/before" 0049-) && [ -n "$(kernel_unset MAGIC_SYSRQ -- "$f")" ]; then
	ok "the Brick's kernel before SysRq came back (its patches before 0049) fails"
else
	bad "the Brick's kernel before SysRq came back (its patches before 0049) has SysRq: this check holds the wrong thing"
fi

# 3. The watchdog restarts through that file
grep -q '"/proc/sysrq-trigger"' src/wdog.c && ok "the launcher's watchdog restarts through /proc/sysrq-trigger" ||
	bad "src/wdog.c no longer names /proc/sysrq-trigger: this check holds the wrong thing"

echo "sysrq: $fails failed"
[ "$fails" = 0 ]
