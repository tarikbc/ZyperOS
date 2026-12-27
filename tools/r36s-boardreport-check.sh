#!/bin/sh
# The R36S's board report (docs/devices/r36s.md, "What a board says about
# itself"): its script (plastron's board/r36s boardreport) run on this
# computer against stand-in sysfs and proc, and no R36S reading its panel's
# ID, from the patches and the trees as they are.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
R=$PWD/$B/r36s/rootfs-overlay/usr/sbin/boardreport
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=${TMPDIR:-/tmp}/r36s-boardreport-check.$$
trap 'chmod -R u+w "$T"; rm -rf "$T"' EXIT
mkdir -p "$T/boot"

# A stand-in unit: a clone with an eMMC and a Wi-Fi chip
root() {
	rm -rf "$T/root"
	mkdir -p "$T/root/proc/device-tree" "$T/root/usr/share/zyperos/card/ZyperOS" \
		"$T/root/sys/bus/iio/devices/iio:device0" "$T/root/sys/bus/mmc/devices/mmc0:aaaa" \
		"$T/root/sys/bus/mmc/devices/mmc1:0001" "$T/root/sys/bus/mmc/devices/mmc2:0001/mmc2:0001:1"
	printf 'Game Console R36S Clone\0' > "$T/root/proc/device-tree/model"
	echo 'root=/dev/mmcblk0p2 zyperos.slot=a   zyperos.board=k36p1 androidboot.serialno=secret6 quiet' > "$T/root/proc/cmdline"
	echo 9.9.9 > "$T/root/usr/share/zyperos/card/ZyperOS/VERSION"
	echo 165 > "$T/root/sys/bus/iio/devices/iio:device0/in_voltage0_raw"
	echo 1023 > "$T/root/sys/bus/iio/devices/iio:device0/in_voltage2_raw"
	echo SD > "$T/root/sys/bus/mmc/devices/mmc0:aaaa/type"
	echo SC32G > "$T/root/sys/bus/mmc/devices/mmc0:aaaa/name"
	echo MMC > "$T/root/sys/bus/mmc/devices/mmc1:0001/type"
	echo AJTD4R > "$T/root/sys/bus/mmc/devices/mmc1:0001/name"
	echo SDIO > "$T/root/sys/bus/mmc/devices/mmc2:0001/type"
	echo 0x0296 > "$T/root/sys/bus/mmc/devices/mmc2:0001/mmc2:0001:1/vendor"
	echo 0x5347 > "$T/root/sys/bus/mmc/devices/mmc2:0001/mmc2:0001:1/device"
	# What must never be in it: each of these has "secret" in it
	for d in mmc0:aaaa mmc1:0001 mmc2:0001; do
		echo 0xsecret1 > "$T/root/sys/bus/mmc/devices/$d/serial"
		echo secret2 > "$T/root/sys/bus/mmc/devices/$d/cid"
	done
	mkdir -p "$T/root/sys/class/net/wlan0" "$T/root/proc/device-tree" "$T/root/Roms/NES"
	echo secret3 > "$T/root/sys/class/net/wlan0/address"
	echo secret4 > "$T/root/proc/device-tree/serial-number"
	echo x > "$T/root/Roms/NES/secret5.nes"
}
run() { BOARDREPORT_ROOT=$T/root sh "$R" "$@"; }
want() { grep -qxF "$2" "$1" && ok "$3" || bad "$3: no \"$2\" in: $(tr '\n' '|' < "$1")"; }

cat > "$T/log" <<'E2'
=== ZyperOS setup log, start 1 ===
memory: 100 MB
DDR: DDR4 (old), PX30S: no
=== ZyperOS update log, start 2 ===
wlan0: associated with secret7 (secret8)
copying Roms/NES/secret9.nes
memory: 988 MB
DDR: DDR3 (OS_REG2 0x6281, OS_REG3 0x2), PX30S: no
E2

# The card's own r36s-boot.txt: the lines a player edits
pick() { { echo '# zy_panel=9 is a comment'; echo '  #zy_clone=v2p1'; [ $# = 0 ] || printf '%s\n' "$@"; } > "$T/boot/r36s-boot.txt"; }

root
pick 'zy_clone=k36p1' 'zy_args=root=secretA' 'zy_audio=SPK'
run save "$T/boot" "$T/log"
F=$T/boot/zyperos-board.txt
if [ -f "$F" ]; then
	want "$F" "ZyperOS: 9.9.9" "the version"
	want "$F" "in use now: zy_clone=k36p1" "the pick in use, from r36s-boot.txt"
	want "$F" "  1. zy_clone=k36p1" "the first pick tried"
	want "$F" "started as: k36p1" "the name it started with, from the command line"
	want "$F" "tree started, from the pick: Game Console R36S Clone" "the tree that booted, said to follow the pick"
	want "$F" "adc 0: 165 165 165 165 165" "ADC input 0, five times"
	want "$F" "adc 2: 1023 1023 1023 1023 1023" "ADC input 2, five times"
	want "$F" "memory: 988 MB" "the memory's size, of the log's last start"
	want "$F" "DDR: DDR3 (OS_REG2 0x6281, OS_REG3 0x2), PX30S: no" "the memory's type, of the log's last start"
	want "$F" "mmc0: SD SC32G" "the card"
	want "$F" "mmc1: MMC AJTD4R" "an eMMC"
	want "$F" "mmc2: SDIO 0x0296:0x5347" "an SDIO chip by its vendor and device"
	grep -q secret "$F" && bad "it holds what it must not: $(grep secret "$F" | tr '\n' '|')" ||
		ok "no serial number, Wi-Fi name, address or file name"
	# The whole text: a new line is looked at here before it is in a file
	# people put on a public page
	cat > "$T/whole" <<'E3'
ZyperOS board report
This file does not identify the board. It has the picks made on the card, and values read from the unit.
ZyperOS: 9.9.9
in use now: zy_clone=k36p1
picks ZyperOS started with, the oldest first:
  1. zy_clone=k36p1
started as: k36p1
tree started, from the pick: Game Console R36S Clone
adc 0: 165 165 165 165 165
adc 2: 1023 1023 1023 1023 1023
memory: 988 MB
DDR: DDR3 (OS_REG2 0x6281, OS_REG3 0x2), PX30S: no
mmc0: SD SC32G
mmc1: MMC AJTD4R
mmc2: SDIO 0x0296:0x5347
E3
	cmp -s "$F" "$T/whole" && ok "and no other line" || bad "another line: $(diff "$F" "$T/whole" | tr '\n' '|')"
else
	bad "boardreport save wrote no zyperos-board.txt"
fi

# The same again writes nothing; another board picked does
touch -t 202001010000 "$F"
run save "$T/boot" "$T/log"
[ -z "$(find "$F" -newermt 2021-01-01 2> /dev/null)" ] && ok "the same report is not written again" ||
	bad "the same report was written again"
# An input with nothing on it drifts: no reason to write
echo 170 > "$T/root/sys/bus/iio/devices/iio:device0/in_voltage0_raw"
run save "$T/boot"
[ -z "$(find "$F" -newermt 2021-01-01 2> /dev/null)" ] && ok "nor for an ADC value alone, nor with no log" ||
	bad "written again for an ADC value or for want of a log"

# The owner of a black screen tries one pick after another: each is kept, in
# its order, a pick tried again too, and the memory's lines with them
pick 'zy_panel=0' 'zy_board_id=v21'
run save "$T/boot"
pick 'zy_panel=2' 'zy_board_id=v21'
echo 'zyperos.board=v21' > "$T/root/proc/cmdline"
run save "$T/boot"
run save "$T/boot"
pick 'zy_panel=0' 'zy_board_id=v21'
run save "$T/boot"
grep '^  [0-9]' "$F" > "$T/tried"
cat > "$T/tried.want" <<'E4'
  1. zy_clone=k36p1
  2. zy_panel=0 zy_board_id=v21
  3. zy_panel=2 zy_board_id=v21
  4. zy_panel=0 zy_board_id=v21
E4
cmp -s "$T/tried" "$T/tried.want" && ok "each pick tried, in its order, a line set by hand under the Installer's board too" ||
	bad "the picks tried: $(tr '\n' '|' < "$T/tried")"
want "$F" "in use now: zy_panel=0 zy_board_id=v21" "and the one in use now"
want "$F" "memory: 988 MB" "the memory's line kept with no setup log"
[ "$(grep -c '^memory: ' "$F")" = 1 ] && ok "once" || bad "the memory's line is there twice"

# What U-Boot makes of the lines (env import -t): spaces before a name are
# passed over, the last of two wins, an empty one is none, a Windows line end
# stays in the value, which then names no file
printf 'zy_panel=1\n \tzy_panel=3\nzy_clone=\nzy_board=motor\r\nzy_handheld=r36h\nzy_dtb=rk3326-x.dtb\nzy_overlay=overlays/secretB.dtbo\n' > "$T/boot/r36s-boot.txt"
run save "$T/boot"
want "$F" "in use now: zy_panel=3 zy_board=motor+CR zy_handheld=r36h zy_dtb=rk3326-x.dtb zy_overlay=(a file)" \
	"the lines as U-Boot takes them, a file of the owner's not named"
printf 'zy_dtb=secretC.dtb\n' > "$T/boot/r36s-boot.txt"
run save "$T/boot"
want "$F" "in use now: zy_dtb=(a file)" "a tree of the owner's not named"
printf 'zy_panel=a;b$(id)\033[2J\n' > "$T/boot/r36s-boot.txt"
run save "$T/boot"
want "$F" "in use now: zy_panel=abid2J" "odd bytes in a value kept to plain ones"
pick
run save "$T/boot"
want "$F" "in use now: none" "no line set"
mkdir -p "$T/boot/overlays"
echo x > "$T/boot/overlays/mipi-panel.dtbo"
run save "$T/boot"
want "$F" "in use now: overlays/mipi-panel.dtbo" "no line set, and the card's own panel file"
{ echo 'ZyperOS board report'; i=7; while [ $i -lt 47 ]; do i=$((i + 1)); printf '%3d. zy_panel=p%d\n' $i $i; done; } > "$F"
pick zy_panel=last
run save "$T/boot"
grep '^ *[0-9]*\. ' "$F" > "$T/tried"
[ "$(wc -l < "$T/tried" | tr -d ' ')" = 30 ] && [ "$(sed -n 1p "$T/tried")" = ' 19. zy_panel=p19' ] &&
	[ "$(tail -n 1 "$T/tried")" = ' 48. zy_panel=last' ] && ok "the last 30 picks, with their own numbers" ||
	bad "a long list: $(sed -n '1p;$p' "$T/tried" | tr '\n' '|')"
# What an owner writes into the file goes at the next write, or is kept plain
printf 'memory: 1\033[2J MB\n9. my secretD\n' >> "$F"
pick zy_panel=other
run save "$T/boot"
want "$F" "memory: 12J MB" "a line edited on a computer kept to plain letters"
grep -q secret "$F" && bad "it holds what it must not: $(grep secret "$F" | tr '\n' '|')" || ok "still nothing of the owner's"
rm -rf "$T/boot/overlays"

# Each start: the boot partition read-only, made writable only for a pick
# that is not in the file yet, and let go. Stand-ins for the programs
mkdir -p "$T/bin" "$T/mnt"
for c in mount umount flock blkid; do
	cat > "$T/bin/$c" <<'E5'
#!/bin/sh
echo "${0##*/} $*" >> "$CALLS"
case ${0##*/} in
blkid) echo "/dev/x: LABEL=\"${LABEL-R36SBOOT}\"" ;;
flock) [ -z "${BUSY-}" ] ;;
mount) case $* in *remount,rw*) [ -z "${NORW-}" ] ;; *) [ -z "${NOMOUNT-}" ] ;; esac ;;
esac
E5
	chmod +x "$T/bin/$c"
done
start() {
	: > "$T/calls"
	env PATH="$T/bin:$PATH" CALLS="$T/calls" BOARDREPORT_ROOT="$T/root" BOARDREPORT_MNT="$T/mnt" \
		BOARDREPORT_LOCK="$T/lock" "$@" sh "$R" start > "$T/start.out" 2> "$T/start.err"
}
rm -f "$T/boot/zyperos-board.txt"
pick 'zy_panel=0'
cp "$T/boot/r36s-boot.txt" "$T/mnt/"
start
[ -f "$T/mnt/zyperos-board.txt" ] && grep -q '^in use now: zy_panel=0$' "$T/start.out" &&
	ok "a start saves the report and says it in the log" || bad "a start: $(cat "$T/start.out" "$T/start.err" | tr '\n' '|')"
grep -m1 '^mount' "$T/calls" | grep -q 'ro' && grep -q '^mount -o remount,rw' "$T/calls" &&
	[ "$(tail -n 1 "$T/calls" | cut -d' ' -f1)" = umount ] && ok "read-only first, writable for the write, let go" ||
	bad "the boot partition: $(tr '\n' '|' < "$T/calls")"
start
grep -q 'remount,rw' "$T/calls" && bad "a start with the same pick writes on the boot partition" ||
	ok "a start with the same pick writes nothing"
echo 'zy_panel=2' > "$T/mnt/r36s-boot.txt"
start
want "$T/mnt/zyperos-board.txt" "  2. zy_panel=2" "a pick changed on a computer is in the file at the next start"
# A second card in or out is no pick
mkdir -p "$T/root/sys/bus/mmc/devices/mmc3:0001"
echo SD > "$T/root/sys/bus/mmc/devices/mmc3:0001/type"
start
grep -q 'remount,rw' "$T/calls" && bad "a second card is a reason to write" ||
	{ grep -q '^mmc3: SD -$' "$T/start.out" && ok "a second card put in: in the log, nothing written" || bad "no second card in the log"; }
rm -r "$T/root/sys/bus/mmc/devices/mmc3:0001"
echo 'zy_panel=3' > "$T/mnt/r36s-boot.txt"
cp "$T/mnt/zyperos-board.txt" "$T/before"
start NORW=1
cmp -s "$T/before" "$T/mnt/zyperos-board.txt" && grep -q 'zy_panel=3' "$T/start.out" && grep -q '^umount' "$T/calls" &&
	ok "a card that refuses the write: the log has the pick, and it is let go" || bad "a refused remount: $(tr '\n' '|' < "$T/calls")"
# A full partition: dd leaves part of the file and fails
printf '#!/bin/sh\nfor a in "$@"; do case $a in of=*) echo part > "${a#of=}" ;; esac; done\nexit 1\n' > "$T/bin/dd"
chmod +x "$T/bin/dd"
start
cmp -s "$T/before" "$T/mnt/zyperos-board.txt" && [ ! -e "$T/mnt/zyperos-board.txt.new" ] &&
	ok "a full partition: the old file whole, and nothing left beside it" || bad "a full partition: $(ls "$T/mnt" | tr '\n' ' ')"
# Stopped in the middle of the write: the shell ends between the new file and
# its name
printf '#!/bin/sh\nfor a in "$@"; do case $a in of=*) echo part > "${a#of=}" ;; esac; done\nkill -TERM $PPID\n' > "$T/bin/dd"
start
cmp -s "$T/before" "$T/mnt/zyperos-board.txt" && [ ! -e "$T/mnt/zyperos-board.txt.new" ] &&
	[ "$(tail -n 1 "$T/calls" | cut -d' ' -f1)" = umount ] &&
	ok "stopped in the middle: the old file whole, nothing beside it, the partition let go" ||
	bad "stopped in the middle: $(ls "$T/mnt" | tr '\n' ' ')$(tr '\n' '|' < "$T/calls")"
rm "$T/bin/dd"
for no in LABEL=OTHER BUSY=1 NOMOUNT=1; do
	start "$no" BOARDREPORT_TRIES=1
	grep -q 'zy_panel=3' "$T/mnt/zyperos-board.txt" && bad "$no: it wrote" ||
		{ grep -q '^adc 0: ' "$T/start.out" && [ ! -s "$T/start.err" ] && ok "$no: nothing written, the log still has the values" ||
			bad "$no: $(cat "$T/start.out" "$T/start.err" | tr '\n' '|')"; }
done
echo 'zyperos.board=k36p4' > "$T/root/proc/cmdline"

# After a cut: half of a new file beside the old one, or an empty file
echo half > "$T/mnt/zyperos-board.txt.new"
start
want "$T/mnt/zyperos-board.txt" "  3. zy_panel=3" "a new file cut short: written whole at the next start"
[ ! -e "$T/mnt/zyperos-board.txt.new" ] && ok "and none left" || bad "the .new is still there"
: > "$T/mnt/zyperos-board.txt"
start
want "$T/mnt/zyperos-board.txt" "  1. zy_panel=3" "an empty file: written again"

# A poor card's name: any bytes, kept to plain ones
printf 'S\033[2J\377D1\n' > "$T/root/sys/bus/mmc/devices/mmc0:aaaa/name"
run > "$T/bytes"
want "$T/bytes" "mmc0: SD S2JD1" "a card's odd name in plain letters"

# Nothing to read: each value says so, and it still ends well
rm -rf "$T/root/sys" "$T/root/proc/cmdline"
run > "$T/none" && ok "nothing to read is no failure" || bad "boardreport failed with nothing to read"
want "$T/none" "started as: none" "no board named"
want "$T/none" "adc 0: -" "no ADC"

# A boot partition that takes no write
if [ "$(id -u)" != 0 ]; then
	mkdir -p "$T/ro"
	chmod 555 "$T/ro"
	run save "$T/ro" "$T/log" 2> "$T/err" && [ ! -s "$T/err" ] && ok "a read-only card: no failure, nothing said" ||
		bad "a read-only card: $(cat "$T/err")"
else
	echo "  skipped: a read-only card, a folder's mode does not stop root"
fi

# setuplog runs it before the copy's loop, only where a system has it
S=$B/px2/rootfs-overlay/usr/sbin/setuplog
awk '/^\t\[ -x "\$BOARDREPORT" \] && "\$BOARDREPORT" save "\$MNT" \$LOG$/ { r = NR } /^\tput_all$/ && r { p = NR } /^\tloop </ { l = NR }
	END { exit !(r && p > r && l > p) }' "$S" &&
	ok "setuplog saves it before the copy, where the system has one" || bad "setuplog no longer saves the report before its loop"
# After the start only: device_late, which launch.sh runs once the home has
# stood for ten seconds with no game running, never device_log
awk '/^device_[a-z]*\(\)/ { f = $1 } /^[^#]*\/usr\/sbin\/boardreport start \| sed/ { n++; if (f == "device_late()") late++ }
	END { exit !(n == 1 && late == 1) }' sd/r36s/device.sh &&
	ok "each start saves it, and the card's log has it, after the home" ||
	bad "sd/r36s/device.sh does not run boardreport from device_late alone"

# The panel's ID is not read: with no answer the display controller sends
# nothing more, and the screen stays dark (the R36S-V21, its panel held in
# reset). px2's patches are this board's kernel too.
o=$(grep -rlE 'read-panel-id|dcs_read\(dsi, (0xd[abc]|0x04|MIPI_DCS_GET_DISPLAY_ID)' "$B/r36s" "$B/px2")
[ -z "$o" ] && ok "no tree and no kernel patch of this board reads the panel's ID" ||
	bad "the panel's ID is read again, which leaves a silent panel dark: $o"

[ $fails = 0 ] && echo "check-r36s-boardreport: all good" || { echo "check-r36s-boardreport: $fails failed"; exit 1; }
