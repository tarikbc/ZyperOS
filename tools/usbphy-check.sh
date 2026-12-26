#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A GKD Pixel 2 started with a computer on the cable: its USB PHY's charger
# detection runs on the data lines of a link in use, and the answer "wall
# charger" powered the PHY off until a replug. The driver's own state machine
# and detection, out of the kernel patch, which holds both functions whole,
# run over a port that tools/usbphy-check.c plays: no answer takes the PHY
# from a cable that has power, a wall charger's PHY goes off with its cable,
# and each answer is one line in the log. The driver as it was, out of the
# same patch, must fail at that, and what the extcon says (the RK817's input
# limit and the launcher read it) must be the same in both, word for word and
# at the same moments. Host compiler only, no kernel.
#
#   tools/usbphy-check.sh
set -eu
cd "$(dirname "$0")/.."
P=plastron/buildroot/board/px2/patches/linux/9-px2-usb2phy-charger-only-said.patch
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# GNU patch, which a kernel build uses, takes a change with fewer lines below it
# than above as the end of the file, looks only there and refuses it. macOS's
# patch and git apply take it, so nothing here would show that.
awk '
	function done() { if (n && below + 2 < above) { print "usbphy-check: GNU patch refuses " at ": " above " lines above the change, " below " below" > "/dev/stderr"; bad = 1 } }
	/^@@ /{ done(); at = $1 " " $2 " " $3; n = above = below = 0; next }
	at == "" { next }
	/^[-+]/{ n++; below = 0; next }
	{ if (n) below++; else above++ }
	END { done(); exit bad }' "$P" || exit 1
for v in new old; do
	mkdir "$T/$v"
	[ $v = new ] && away=- || away=+
	# One side of the patch: the lines both have, and its own
	awk -v away="$away" '/^@@ /{on = 1; next} on && substr($0, 1, 1) != away {print substr($0, 2)}' "$P" > "$T/$v/side.c"
	sed -n '/^static void rockchip_usb2phy_otg_sm_work(/,/^}/p; /^static void rockchip_chg_detect_work(/,/^}/p' \
		"$T/$v/side.c" > "$T/$v/driver.h"
	[ "$(grep -cE '^static void|^}' "$T/$v/driver.h")" = 4 ] ||
		{ echo "usbphy-check: the two functions are not whole in ${P##*/}" >&2; exit 1; }
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -I"$T/$v" -o "$T/$v/check" tools/usbphy-check.c
done
TRACE="$T/new/said" "$T/new/check"
if TRACE="$T/old/said" "$T/old/check" > "$T/old/out"; then
	echo "usbphy-check: the driver without the patch passes too: this check sees nothing" >&2
	exit 1
fi
grep -q 'FAIL the PHY never went off' "$T/old/out" ||
	{ echo "usbphy-check: the driver without the patch fails, but not at the PHY" >&2; exit 1; }
if [ ! -s "$T/new/said" ] || ! cmp "$T/new/said" "$T/old/said"; then
	echo "usbphy-check: the extcon does not say the same as before the patch" >&2
	exit 1
fi
echo "usbphy-check: ok (the driver without the patch fails; $(grep -c . "$T/new/said") words of the extcon, the same in both)"
