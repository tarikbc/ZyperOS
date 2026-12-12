#!/bin/sh
# A USB Wi-Fi adapter that starts as a CD drive with its Windows driver on it
# (an RTL8821CU's 0bda:1a2b) is ejected by usb_modeswitch and comes back as
# the Wi-Fi device, as usb_modeswitch_data's udev rule
# (40-usb_modeswitch.rules) has it done. ZyperOS has no udev: usbrole, which
# already loads a plugged device's driver by its alias, runs the rule's
# program. Read from the files as they are:
#  1. every board whose defconfig has usbrole (the Pixel 2's and the R36S's,
#     the ports a USB Wi-Fi adapter goes in) takes usb_modeswitch_data, and
#     with it usb_modeswitch and its dispatcher; but a board whose usbrole
#     holds its port as a device for good (ROLE=device in its
#     etc/default/usbrole in the last of its defconfig's overlays that has
#     one, which usbrole's rule keeps as "device" whatever the pin says: the
#     BatleXP G350's) is never a host, so no adapter goes in and it takes
#     none; nor a board with no Wi-Fi from a USB adapter (none of Realtek's
#     firmware for the USB chips in its defconfig: the TrimUI Brick's and
#     Smart Pro's, whose Wi-Fi is the XR829 on the board and whose kernel has
#     no USB Wi-Fi driver), where an adapter does nothing, switched or not;
#  2. usbrole's rule (src/rule.h, ur_switch_*), replayed on the kernel's
#     events of such a plug and on folders laid out as the data lays them
#     out (package/usbrole/tests/switch-check.c): the whole device's bind
#     switched by its name and id, never its add, an interface's or another
#     subsystem's event; an id with a config only;
#  3. usbrole runs the rule's own program, /lib/udev/usb_modeswitch, with
#     "/" and the device's name as the rule gives it, its signals at their
#     defaults as udev's are, for each bind and for each device there when
#     it starts, and looks in the dispatcher's own folders.
# Host compiler only, no device and no Buildroot.
cd "$(dirname "$0")/.." || exit 1
BR=plastron/buildroot
# shellcheck disable=SC2034 # scripts/flavor.sh reads it
PLASTRON_BOARDS=$BR/board
. plastron/scripts/flavor.sh
U=$BR/package/usbrole
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# 1. the boards
boards=
for c in $BR/configs/*_defconfig; do
	grep -q '^BR2_PACKAGE_USBROLE=y$' "$c" || continue
	b=$(basename "$c" _defconfig)
	boards="$boards $b"
	# the overlays of its Buildroot config (its defconfig, then the fragments
	# of the flavor that builds it over it: the last word), the Smart Pro's
	# over the Brick's
	cfgs=$c
	for fl in $BR/board/*/*.flavor; do
		[ "$(flavor_get "$fl" DEFCONFIG)" = "${b}_defconfig" ] || continue
		for x in $(flavor_get "$fl" FRAGMENTS); do cfgs="$cfgs $BR/board/$x"; done
		break
	done
	# shellcheck disable=SC2086
	ovl=$(cat $cfgs | sed -n 's/^BR2_ROOTFS_OVERLAY="\(.*\)"$/\1/p' | tail -n 1 | sed 's#$(BR2_EXTERNAL_PX2_PATH)#'"$BR"'#g')
	role=
	for o in $ovl; do
		[ -f "$o/etc/default/usbrole" ] && role=$o/etc/default/usbrole
	done
	if [ -n "$role" ] && grep -qx 'ROLE=device' "$role"; then
		ok "$b: usbrole holds its port as a device (ROLE=device), never a host: no adapter goes in, no usb_modeswitch"
	elif ! grep -q '^BR2_PACKAGE_LINUX_FIRMWARE_RTL_' "$c"; then
		ok "$b: usbrole, and no Wi-Fi from a USB adapter (no Realtek USB firmware): nothing to switch, no usb_modeswitch"
	elif grep -q '^BR2_PACKAGE_USB_MODESWITCH_DATA=y$' "$c"; then
		ok "$b: usbrole, and usb_modeswitch_data with it (configs/${b}_defconfig)"
	else
		bad "$b: usbrole but no BR2_PACKAGE_USB_MODESWITCH_DATA in configs/${b}_defconfig: a USB Wi-Fi adapter that starts as a CD drive stays one"
	fi
done
[ -n "$boards" ] || bad "no defconfig turns on usbrole"

# 2. the rule, replayed
T=$(mktemp -d "${TMPDIR:-/tmp}/modeswitch-check.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
if cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O1 -o "$T/switch" \
	"$U/tests/switch-check.c" "$U/src/rule.c" 2>"$T/cc.log"; then
	if "$T/switch" >"$T/run.log" 2>&1; then
		ok "usbrole's rule: $(sed 's/^switch-check: //' "$T/run.log")"
	else
		sed 's/^/       /' "$T/run.log"
		bad "usbrole's rule (ur_switch_event, ur_switch_config) switches the wrong events or ids"
	fi
else
	sed 's/^/       /' "$T/cc.log" | head -8
	bad "usbrole's rule has no ur_switch_event and ur_switch_config (src/rule.h), or they do not build"
fi

# 3. usbrole runs it
C=$U/src/usbrole.c
grep -q 'execl("/lib/udev/usb_modeswitch", "usb_modeswitch", arg' "$C" &&
	grep -q 'snprintf(arg, sizeof arg, "/%s", name);' "$C" &&
	ok "usbrole runs usb_modeswitch's own udev program with \"/\" and the device's name, as the rule does" ||
	bad "usbrole does not run /lib/udev/usb_modeswitch with \"/<name>\" (src/usbrole.c, switch_mode)"
grep -q 'signal(SIGCHLD, SIG_DFL);' "$C" &&
	ok "the program runs with SIGCHLD at its default, as udev runs it (the dispatcher waits for usb_modeswitch)" ||
	bad "usbrole's ignored SIGCHLD reaches usb_modeswitch's program: the dispatcher cannot read how the switch went"
grep -q '"/etc/usb_modeswitch.d", "/usr/share/usb_modeswitch"' "$C" &&
	ok "usbrole looks for a config in the dispatcher's own folders" ||
	bad "usbrole's folders are not the dispatcher's (/etc/usb_modeswitch.d, /usr/share/usb_modeswitch)"
grep -q 'if (ur_switch_event(msg, (unsigned long)got, name, sizeof name, id, sizeof id))' "$C" &&
	grep -q 'switch_mode(e->d_name, id);' "$C" &&
	ok "usbrole switches at each bind and for each device there when it starts" ||
	bad "usbrole does not call switch_mode for each bind's event and for each device there at its start"

if [ "$fails" -gt 0 ]; then
	echo "modeswitch-check: $fails failed"
	exit 1
fi
echo "modeswitch-check: all passed"
