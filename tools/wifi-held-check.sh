#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A USB adapter's Wi-Fi at a start (launch.sh's wifi_adapter_on, with its
# boot_env, lifted out of the script, and wifi_follow of each handheld that
# has it): on when it was left on; left off, once, at the start after one that
# was reset as the adapter came up (crashlog's summary, wifi=usb), and on
# again when the adapter is pulled and put back; the setting never changed.
# And wifi_follow itself, with an adapter that goes and comes: Wi-Fi follows it,
# but not while ZyperOS has the radio for a match or a hotspot (wifi_lent).
set -u
T=$(mktemp -d "${TMPDIR:-/tmp}/wifi-held-check.XXXXXX")
follower=
trap '[ -n "$follower" ] && kill $follower 2> /dev/null; rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

for f in boot_env wifi_adapter_on bt_adapter_on wifi_lent; do
	sed -n "/^$f() {/,/^}/p" sd/zyperos/launch.sh >> "$T/funcs.sh"
done
grep -q '^wifi_adapter_on() {' "$T/funcs.sh" || { echo "wifi-held-check: no wifi_adapter_on in launch.sh"; exit 1; }
BOOT_ENV=$T/boot.env
LASTBOOT=$T/lastboot
WIFI_HELD=$T/held
LOG=$T/log
. "$T/funcs.sh"
wifi_on() { echo on >> "$T/turned"; }

start() {   # WIFI's setting, the summary's lines
	rm -f "$T/turned" "$WIFI_HELD" "$LASTBOOT" "$LOG"
	printf "WIFI='%s'\nBLUETOOTH='0'\n" "$1" > "$BOOT_ENV"
	cp "$BOOT_ENV" "$T/before"
	[ -n "$2" ] && printf "$2" > "$LASTBOOT"
	wifi_adapter_on
}
turned() { grep -c . "$T/turned" 2> /dev/null || true; }

start 1 ""
[ "$(turned)" = 1 ] && [ ! -e "$WIFI_HELD" ] && ok "left on, a clean start: on" || bad "left on, a clean start: turned on $(turned) times"
start 0 ""
[ -z "$(turned)" ] && ok "left off: off" || bad "left off, and turned on"
start 1 "reason=W\nstage=H\nkernel_time=900\ntime=2026-12-23 21:41:19\n"
[ "$(turned)" = 1 ] && ok "after a reset with nothing of the adapter's: on" || bad "after another reset: turned on $(turned) times"
start 1 "reason=W\nstage=H\nkernel_time=4.92\nwifi=usb\ntime=2026-12-23 21:41:19\n"
[ -z "$(turned)" ] && [ -e "$WIFI_HELD" ] && grep -q '^wifi: left off this start' "$LOG" &&
	ok "after a reset as the adapter came up: left off, and the log says why" ||
	bad "after a reset as the adapter came up: turned on $(turned) times, the log '$(cat "$LOG" 2> /dev/null)'"
cmp -s "$BOOT_ENV" "$T/before" && ok "the setting as it was" || bad "the setting changed"
wifi_adapter_on
[ "$(turned)" = 1 ] && ok "the adapter pulled and put back that start: on" || bad "put back: turned on $(turned) times"
start 0 "reason=W\nstage=H\nwifi=usb\n"
[ -z "$(turned)" ] && [ ! -e "$WIFI_HELD" ] && ok "left off, after such a reset: off, nothing held" || bad "left off, after such a reset: held or on"

# Its Bluetooth, by bt=usb: held once a start too, whatever Wi-Fi's says
BT_HELD=$T/bt-held
BT_INIT=$T/bt-init
printf '#!/bin/sh\necho "$1" >> "%s"\n' "$T/bt" > "$BT_INIT"
chmod +x "$BT_INIT"
bt() { rm -f "$T/bt"; bt_adapter_on; wait; cat "$T/bt" 2> /dev/null; }
printf 'reason=W\nstage=H\nwifi=usb\n' > "$LASTBOOT"
[ "$(bt)" = boot ] && ok "Bluetooth: on after a reset of Wi-Fi's" || bad "Bluetooth: not on after a reset of Wi-Fi's"
printf 'reason=W\nstage=H\nbt=usb\n' > "$LASTBOOT"
[ -z "$(bt)" ] && grep -q '^bt: left off this start' "$LOG" && ok "Bluetooth: left off after a reset of its own" ||
	bad "Bluetooth: on after a reset of its own"
[ "$(bt)" = boot ] && ok "Bluetooth: once only" || bad "Bluetooth: held twice in one start"

for d in sd/*/device.sh; do
	grep -q '^wifi_follow() {' "$d" || continue
	sed -n '/^wifi_follow() {/,/^}/p' "$d" > "$T/follow"
	if grep -q 'wifi_adapter_on &' "$T/follow" && ! grep -q 'wifi_on &' "$T/follow"; then
		ok "$d follows the adapter through it"
	else
		bad "$d: wifi_follow turns Wi-Fi on some other way"
	fi
done

# wifi_follow as it runs, its two places in the system taken to a folder, each
# turn in its own place in the order, and each of its looks seen by its wait
WIFI_HOTSPOT=$T/hotspot
WIFI_JOINED=$T/joined
mkdir "$T/net"
printf '#!/bin/sh\necho "$1" >> "%s"\n' "$T/turned" > "$T/init"
chmod +x "$T/init"
looked() {  # so many more looks from here
	want=$(($(wc -l < "$T/looks") + $1))
	until [ "$(wc -l < "$T/looks")" -ge "$want" ]; do command sleep .02; done
}
plug() { mkdir "$T/net/wlan0"; looked 3; }
pull() { rmdir "$T/net/wlan0"; looked 3; }
followed() {    # what was turned, in order, and what it is of
	got=$(tr '\n' ' ' < "$T/turned")
	: > "$T/turned"
	[ "$got" = "$1" ] && ok "$d: $2" || bad "$d: $2: '$got', not '$1'"
}
for d in sd/*/device.sh; do
	grep -q '^wifi_follow() {' "$d" || continue
	sed -n '/^wifi_follow() {/,/^}/p' "$d" | sed "s#/sys/class/net#$T/net#; s#/etc/init.d/wpa_supplicant#$T/init#; s/wifi_adapter_on &/wifi_adapter_on/" > "$T/follow"
	grep -q "$T/net/wlan0" "$T/follow" && grep -q "$T/init stop" "$T/follow" || { bad "$d: wifi_follow looks elsewhere"; continue; }
	rm -f "$LASTBOOT" "$WIFI_HELD"
	printf "WIFI='1'\nBLUETOOTH='0'\n" > "$BOOT_ENV"
	: > "$T/looks"
	: > "$T/turned"
	( pidof() { return 1; }
	  sleep() { echo >> "$T/looks"; command sleep .02; }
	  . "$T/follow"
	  wifi_follow ) &
	follower=$!
	plug
	pull
	plug
	followed "on stop on " "Wi-Fi follows the adapter"
	for lent in "$WIFI_HOTSPOT" "$WIFI_JOINED"; do
		: > "$lent"
		pull
		plug
		pull
		plug
		rm "$lent"
		looked 3
		followed "" "left alone for ${lent##*/}'s network, and the adapter in again after it"
		: > "$lent"
		pull
		rm "$lent"
		looked 3
		followed "stop " "the adapter out as ${lent##*/}'s network ends: Wi-Fi stops"
		plug
		followed "on " "and comes back with it"
	done
	kill $follower
	wait $follower 2> /dev/null
	follower=
	rmdir "$T/net/wlan0"
done

[ "$fails" = 0 ] && echo "ok: a USB adapter's Wi-Fi is left off once after a reset as it came up" && exit 0
exit 1
