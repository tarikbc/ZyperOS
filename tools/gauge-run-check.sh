#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# plastron's gauge (package/gauge) run as the R36S runs it, against stand-in
# files: its board file is the R36S's own (board/r36s's etc/default/gauge)
# with each path moved under this run's folder, its light a plain file for
# red:status's brightness, beside a stand-in of the LED's device-tree node
# (device/of_node/led-1), its battery, charger and setting plain files too.
# What it writes to the light is what the kernel's gpio-leds puts on the
# line: "1" high, red, "0" low, green, on gpio2 PB5 active high in ZyperOS's
# R36S tree (make check-r36s-board), as the stock scripts write gpio 77
# ("Change LED to Red.sh" 1, "Change LED to Green.sh" 0).
#
# Per board, by the light's node: the R36S's tree names its two colours
# (led-high-color red, led-low-color green), so the setting's "one=red"
# (LED Lights' Color) makes it red at rest, from the start, and each part
# the other colour, and "one=off" is green, as its line has no dark; a clone
# tree whose red LED names nothing stays dark at rest whatever the card says;
# and the trees whose light can go dark (led-goes-dark) are dark at rest on
# "one=off", each part as ever. Linux only: signalfd, netlink.
#
# sh tools/gauge-run-check.sh GAUGE_SRC BOARD_FILE
set -u
if [ "$(uname -s)" != Linux ]; then
	echo "skipped: the gauge builds on Linux (check-linux, CI)"
	exit 0
fi
SRC=${1:-plastron/buildroot/package/gauge/src}
BOARD=${2:-plastron/buildroot/board/r36s/rootfs-overlay/etc/default/gauge}
T=$(mktemp -d "${TMPDIR:-/tmp}/gauge-run.XXXXXX")
pid=
trap '[ -n "$pid" ] && kill -9 $pid 2> /dev/null; rm -rf "$T"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -DGAUGE_CHECK -o "$T/gauge" "$SRC/gauge.c" "$SRC/lights.c" || exit 1
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

R=$T/root   # GAUGE_ROOT: its board file, FIFO, test file and kernel log
L=$T/sys/class/leds/red:status
B=$T/sys/class/leds/blue:status   # there on the R36 Ultra alone
mkdir -p "$R/etc/default" "$R/run" "$R/tmp" "$R/dev" "$L/device/of_node/led-0" "$L/device/of_node/led-1" \
	"$T/sys/dc" "$T/sys/rk817" "$T/sys/battery" "$T/card"
echo 0 > "$T/sys/rk817/online"   # its own input, which the DC port does not reach
# The R36S's board file, its paths moved here; BATTERY and STATUS (the
# Pixel 2's paths, which it keeps) too, after it, so nothing is the
# computer's
sed -e "s|/sys/class/leds/red:status/brightness|$L/brightness|" \
	-e "s|/sys/class/leds/blue:status/brightness|$B/brightness|" \
	-e "s|/sys/class/power_supply/dc-charger/online|$T/sys/dc/online|" \
	-e "s|/sys/class/power_supply/rk817-charger/online|$T/sys/rk817/online|" \
	-e "s|/mnt/SDCARD/.userdata/r36s/side-lights|$T/card/side-lights|" "$BOARD" > "$R/etc/default/gauge"
printf 'BATTERY=%s\nSTATUS=%s\n' "$T/sys/battery/capacity" "$T/sys/battery/status" >> "$R/etc/default/gauge"
grep -q "^ONE_LIGHT=$L/brightness\$" "$R/etc/default/gauge" && grep -q "^MODE=$T/card/side-lights\$" "$R/etc/default/gauge" &&
	grep -q "^CHARGER=$T/sys/dc/online\$" "$R/etc/default/gauge" &&
	grep -q "^CHARGER_TOO=$T/sys/rk817/online\$" "$R/etc/default/gauge" &&
	ok "the R36S's board file: its light, setting and both chargers, moved here" ||
	bad "board/r36s's etc/default/gauge does not name the light, setting and chargers this check moves"
grep -v '^#' "$R/etc/default/gauge" | grep -q '=/sys\|=/mnt' && bad "a path in the board file is still the computer's"

# The tree's node as the kernel shows it: strings end in a NUL, a list's
# each. led-0, the blue heartbeat ROCKNIX's tree keeps, names nothing. As
# built, the R36S tree names green or blue low; a board's zy_light= overlay
# names one
tree() { printf '%s\0' "$2" > "$L/device/of_node/led-1/$1"; }
two() { tree led-high-color red; printf 'green\0blue\0' > "$L/device/of_node/led-1/led-low-color"; }
none() { rm -f "$L/device/of_node/led-1/led-high-color" "$L/device/of_node/led-1/led-low-color" "$L/device/of_node/led-1/led-goes-dark"; }
dark() { : > "$L/device/of_node/led-1/led-goes-dark"; }   # a boolean property is an empty file
# The driver's charge limit, 100 for none, as it starts
limit() { echo "$1" > "$T/sys/battery/charge_control_end_threshold"; }
limit 100
battery() { echo "$1" > "$T/sys/battery/capacity"; echo "$2" > "$T/sys/dc/online"; echo "$3" > "$T/sys/battery/status"; }
# A charge from the DC port, $1% with $2 mA going in: the battery's status is
# what the kernel's driver says of it, by its own rule as it stands in its
# patch (rk817_external_status). Without that rule the RK817's charger is
# off, and the driver says "Not charging" with current going in: no "Charging"
# ever came from that port, and a check that wrote it held nothing.
RULE=$(sed -n -e 's/^+\(#define RK817_EXT_OVER_UA[[:space:]]\)/\1/p' \
	-e '/^+static int rk817_external_status(/,/^+}/s/^+//p' \
	"$SRC"/../../../board/px2/patches/linux/9-px2-rk817-*.patch)
if [ -n "$RULE" ]; then
	{ echo '#include <stdio.h>'
	  echo '#include <stdlib.h>'
	  echo 'enum { POWER_SUPPLY_STATUS_CHARGING, POWER_SUPPLY_STATUS_DISCHARGING, POWER_SUPPLY_STATUS_NOT_CHARGING, POWER_SUPPLY_STATUS_FULL };'
	  echo "$RULE"
	  echo 'int main(int c, char **v) { static const char *w[] = { "Charging", "Discharging", "Not charging", "Full" };'
	  echo '	return c < 3 || puts(w[rk817_external_status(atoi(v[1]) * 1000, atoi(v[2]) * 1000)]) < 0; }'
	} > "$T/said.c"
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -o "$T/said" "$T/said.c" || exit 1
	said() { "$T/said" "$1" "$2"; }
else
	said() { if [ "$2" -lt 0 ]; then echo Discharging; else echo "Not charging"; fi; }
fi
on_dc() { battery "$1" 1 "$(said "$1" "$2")"; }
# The RK817's own charger, as on a Y3506, whose tree has no dc-charger: $1%,
# its input in ($2), the driver's word ($3)
on_rk817() { echo "$1" > "$T/sys/battery/capacity"; echo "$2" > "$T/sys/rk817/online"; echo "$3" > "$T/sys/battery/status"; }
setting() { echo "$1" > "$T/card/side-lights"; }
light() { cat "$L/brightness"; }
# The light becomes $1 (each write is one byte at its start): up to 2 s
becomes() { i=0; while [ $i -lt 40 ] && [ "$(light)" != "$1" ]; do sleep 0.05; i=$((i + 1)); done; [ "$(light)" = "$1" ]; }
start() { printf x > "$L/brightness"; GAUGE_ROOT=$R "$T/gauge" & pid=$!; }
hup() { kill -HUP $pid; }
stop() { kill -TERM $pid; i=0; while [ $i -lt 40 ] && kill -0 $pid 2> /dev/null; do sleep 0.05; i=$((i + 1)); done
	kill -0 $pid 2> /dev/null && bad "it did not end at TERM"; wait $pid 2> /dev/null; pid=; }
# The launcher's line for a new card, and with Color on Red (src/sidelights.c)
NEW="auto level done cheer -battery"

echo "the R36S's tree: red, and green or blue"
two; : > "$R/dev/kmsg"
battery 60 0 Discharging; rm -f "$T/card/side-lights"
start
becomes 0 && ok "no setting on the card: green, the line low" || bad "no setting: the light is \"$(light)\", not 0"
grep -q 'gauge: showing the battery' "$R/dev/kmsg" && ok "said in the kernel's log" || bad "nothing said: $(cat "$R/dev/kmsg")"
setting "$NEW one=red"; hup
becomes 1 && ok "Color on Red (one=red), then SIGHUP: red, the line high" || bad "one=red: \"$(light)\", not 1"
on_dc 40 600; hup
becomes 0 && ok "red at rest, on the charger: green while it charges" || bad "charging: \"$(light)\", not 0"
on_dc 100 40; hup
becomes 1 && ok "full: red again" || bad "full: \"$(light)\", not 1"
on_dc 40 0; hup
[ "$(cat "$T/sys/battery/status")" = "Not charging" ] && becomes 0 &&
	ok "a current that reads 0 on the charger (Not charging, no limit set): still charging" ||
	bad "a current of 0: \"$(cat "$T/sys/battery/status")\", the light \"$(light)\", not 0"
# A clone whose charger raises both lines, the RK817 charging
echo 1 > "$T/sys/rk817/online"; battery 40 1 Charging; hup
becomes 0 && ok "both inputs in, the RK817 charging: green while it charges" || bad "both inputs: \"$(light)\", not 0"
battery 100 1 Full; hup
becomes 1 && ok "both inputs in, full: red again" || bad "both inputs, full: \"$(light)\", not 1"
echo 0 > "$T/sys/rk817/online"
battery 60 0 Discharging; setting "$NEW"; hup
becomes 0 && ok "Color back on Green: green" || bad "back to green: \"$(light)\", not 0"
stop
[ "$(light)" = 0 ] && ok "green at rest, stopped: it leaves green" || bad "stopped green: \"$(light)\""
setting "$NEW one=off"; on_dc 40 600
start
becomes 1 && ok "a card that says Off, from a board that has it: red while it charges" || bad "one=off, charging: \"$(light)\", not 1"
battery 60 0 Discharging; hup
becomes 0 && ok "and green at rest: this line has no dark" || bad "one=off: \"$(light)\", not 0"
stop
setting "$NEW one=red"
start
becomes 1 && ok "the card says Red at the start: red from the gauge's start" || bad "start on red: \"$(light)\", not 1"
# A part, from the launcher's FIFO: files moving, each run of the wave
# 400 ms in the other colour (its filling half), held 1.5 s past the line
echo "move 5000000 0" > "$R/run/gauge"
becomes 0 && ok "a part on a red rest (files moving): in green" || bad "files moving on red: never green"
echo "move 0 0" > "$R/run/gauge"
becomes 1 && ok "and back to red when they stop" || bad "after the wave: \"$(light)\", not 1"
stop
[ "$(light)" = 1 ] && ok "red at rest, stopped (a shutdown's TERM): it leaves red" || bad "stopped red: \"$(light)\", not 1"

echo "the R36S's tree with a board's colour (zy_light=blue)"
tree led-low-color blue; setting "$NEW one=red"
start
becomes 1 && ok "the card says Red: red from the start" || bad "zy_light=blue, red: \"$(light)\", not 1"
stop

echo "a clone's tree: one red LED, no colours named"
none; setting "$NEW one=red"
start
becomes 0 && ok "a card that says Red: dark at rest all the same, the line low" || bad "clone: \"$(light)\", not 0"
on_dc 40 600; hup
becomes 1 && ok "the charging lights it, as before" || bad "clone charging: \"$(light)\", not 1"
battery 60 0 Discharging; hup
becomes 0 && ok "and dark again" || bad "clone after: \"$(light)\", not 0"
stop
[ "$(light)" = 0 ] && ok "stopped: dark" || bad "clone stopped: \"$(light)\""

echo "the R36 Ultra's tree: red and blue, each an LED of its own"
mkdir -p "$B"; printf x > "$B/brightness"
tree led-high-color red; tree led-low-color blue; dark; setting "$NEW"
blue() { i=0; while [ $i -lt 40 ] && [ "$(cat "$B/brightness")" != "$1" ]; do sleep 0.05; i=$((i + 1)); done; [ "$(cat "$B/brightness")" = "$1" ]; }
start
becomes 0 && blue 1 && ok "at rest: the blue lit, the red dark" || bad "at rest: red \"$(light)\", blue \"$(cat "$B/brightness")\""
on_dc 40 600; hup
becomes 1 && blue 0 && ok "it charges: the red lit, the blue dark" || bad "charging: red \"$(light)\", blue \"$(cat "$B/brightness")\""
battery 60 0 Discharging; setting "$NEW one=red"; hup
becomes 1 && blue 0 && ok "Color on Red: the red lit at rest" || bad "one=red: red \"$(light)\", blue \"$(cat "$B/brightness")\""
stop
setting "$NEW"; start; becomes 0; stop
[ "$(light)" = 0 ] && blue 1 && ok "stopped: the blue stays" || bad "stopped: red \"$(light)\", blue \"$(cat "$B/brightness")\""
both() { becomes "$1" && blue "$2" && ok "$3" || bad "$3: red \"$(light)\", blue \"$(cat "$B/brightness")\", not $1 and $2"; }
setting "$NEW one=off"; start
both 0 0 "Color on Off: both dark from the gauge's start"
on_dc 40 600; hup
both 1 0 "Off, it charges: the red"
on_dc 100 40; hup
both 0 1 "Off, full on the charger: the blue"
battery 60 0 Discharging; hup
both 0 0 "Off, unplugged: dark again"
setting "$NEW"; hup
both 0 1 "Color back on Blue: the blue at once"
setting "$NEW one=off"; hup
both 0 0 "and Off again: dark at once"
stop
both 0 0 "Off, stopped: it leaves both dark"

echo "a Y3506's tree: the blue alone named, the red not known to light"
none; tree led-low-color blue; dark; setting "$NEW"; rm "$T/sys/dc/online"; start
both 0 1 "at rest: the blue"
on_rk817 40 1 "Not charging"; hup
both 1 0 "a charger just in, the charge not started, no limit set: the red line up"
on_rk817 40 1 Charging; hup
both 1 0 "it charges: the same"
limit 80; on_rk817 80 1 "Not charging"; hup
both 0 1 "held at the charge limit (80%): the blue"
rm "$T/sys/battery/charge_control_end_threshold"; hup
both 1 0 "a driver with no limit to set: Not charging is no hold"
limit 100; on_rk817 40 1 Charging; hup
both 1 0 "and charging again"
setting "$NEW one=off"; hup
both 1 1 "Off, it charges: the blue lit too, so the part shows on the light that is sure"
on_rk817 60 0 Discharging; hup
both 0 0 "Off, unplugged: dark"
setting "$NEW one=red"; hup
both 0 1 "a card that says Red: the blue, as it ships"
stop
none; rm -r "$B"

echo "a clone's tree: the red alone named, on a line that goes dark"
tree led-high-color red; dark; setting "$NEW"; start
becomes 0 && ok "a new card: dark at rest" || bad "red alone: \"$(light)\", not 0"
setting "$NEW one=red"; hup
becomes 1 && ok "Color on Red: red at rest" || bad "red alone, one=red: \"$(light)\", not 1"
setting "$NEW one=off"; hup
becomes 0 && ok "Off: dark" || bad "red alone, one=off: \"$(light)\", not 0"
stop
none

echo "a tree that names one colour only"
tree led-high-color red; setting "$NEW one=red"
start
becomes 0 && ok "not two colours, nor a light said to go dark: dark at rest" || bad "one colour named: \"$(light)\", not 0"
stop

if [ $fails -gt 0 ]; then
	echo "gauge-run-check: $fails failed"
	exit 1
fi
echo "gauge-run-check: ok"
