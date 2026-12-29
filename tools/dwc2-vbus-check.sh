#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RK3326 handhelds' USB port as it turns from a host into a device while
# its root hub wakes: the port's own 5 V must be off after it. The driver's
# two functions that turn them on and off, out of the kernel patch, which
# holds both whole, in the orders tools/dwc2-vbus-check.c forces. The driver
# as it was, out of the same patch, must fail at exactly those two orders.
# Host compiler only, no kernel.
#
#   tools/dwc2-vbus-check.sh
set -eu
cd "$(dirname "$0")/.."
P=plastron/buildroot/board/px2/patches/linux/2-rk3326-045-dwc2-vbus-off-once-the-role-is-device.patch
T=$(mktemp -d)
on_exit() {
	exit_rc=$?
	rm -rf "$T"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
for v in new old; do
	mkdir "$T/$v"
	[ $v = new ] && away=- || away=+
	awk -v away="$away" '/^diff /{on = 0} /^@@ /{on = 1; next} on && substr($0, 1, 1) != away {print substr($0, 2)}' \
		"$P" > "$T/$v/side.c"
	sed -n '/^static int dwc2_vbus_supply_init(/,/^}/p; /^static int dwc2_vbus_supply_exit(/,/^}/p' \
		"$T/$v/side.c" > "$T/$v/driver.h"
	[ "$(grep -cE '^static int|^}' "$T/$v/driver.h")" = 4 ] ||
		{ echo "dwc2-vbus-check: the two functions are not whole in ${P##*/}" >&2; exit 1; }
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -pthread -I"$T/$v" -o "$T/$v/check" tools/dwc2-vbus-check.c
done
"$T/new/check"
if "$T/old/check" > "$T/old/out"; then
	echo "dwc2-vbus-check: the driver without the patch passes too: this check sees nothing" >&2
	exit 1
fi
grep -q "FAIL the hub's resume left a device's 5 V on" "$T/old/out" &&
	grep -q "FAIL the 5 V on their way on stayed on in a device" "$T/old/out" && [ "$(grep -c FAIL "$T/old/out")" = 2 ] ||
	{ echo "dwc2-vbus-check: the driver without the patch fails, but not at the two orders" >&2; cat "$T/old/out" >&2; exit 1; }
echo "dwc2-vbus-check: ok (the driver without the patch leaves a device's 5 V on in both orders)"
DONE=1
