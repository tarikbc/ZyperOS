#!/bin/sh
# make check-datapart: where the Brick's first start puts the games partition
# (plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart,
# games_place), over a made-up /sys: right after root B on a 4 MiB boundary,
# as partition 5; nothing on a card without root B; a games partition that is
# there already found by its name, so nothing is made over it. Then the
# games partition's mount on each datapart (the Pixel 2's, which the R36S,
# the G350 and QEMU run, and the Brick's, which the Smart Pros run), with
# stand-ins for mount, fsck.exfat and the boot sector's flag: a clean one
# mounted with no check; one the kernel refuses (a Mac's index on clusters
# its bitmap called free) repaired with fsck.exfat -p, then mounted; one
# still refused after it left unmounted after one repair, never a loop; a
# dirty one repaired first, as ever. And the RK3326's whole start(), at the
# handheld's start and once more after Flash Drive: a card that the start's
# first program has mounted is left as it is there, and mounted again when
# the computer has had it since.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/datapart-check.XXXXXX")
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# part N NAME START SIZE: a partition in the made-up /sys
part() {
	d=$T/sys/class/block/mmcblk0p$1
	mkdir -p "$d"
	printf 'MAJOR=179\nPARTN=%s\nPARTNAME=%s\n' "$1" "$2" > "$d/uevent"
	echo "$3" > "$d/start"
	echo "$4" > "$d/size"
	echo "$1" > "$d/partition"
}
place() { (DATAPART_TEST=1 SYS=$T/sys KMSG=$T/kmsg; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart"; games_place); }
found() { (DATAPART_TEST=1 SYS=$T/sys; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart"; part "$1"); }

# The image's four: boot at 4 MiB, root A 512 MB, state 16 MB, root B 512 MB
part 1 boot 8192 131072
part 2 plastron-root 139264 1048576
part 3 plastron-state 1187840 32768
part 4 plastron-root-b 1220608 1048576
[ "$(place)" = "2269184 5" ] && ok "after root B, on a 4 MiB boundary, partition 5" ||
	bad "after root B: $(place)"

# Root B ending off a boundary: the games partition starts at the next one
echo 1048000 > "$T/sys/class/block/mmcblk0p4/size"
[ "$(place)" = "2269184 5" ] && ok "rounded up to the next 4 MiB" || bad "rounding: $(place)"

# A games partition already there is found by its name, and start() never
# calls games_create then
part 5 zyperos 2269184 60000000
[ "$(found zyperos)" = "/dev/mmcblk0p5" ] && ok "the games partition found by its name" ||
	bad "games partition: $(found zyperos)"

# A card without root B (another layout): no place, said on the log
rm -r "$T/sys/class/block/mmcblk0p4" "$T/sys/class/block/mmcblk0p5"
[ -z "$(place)" ] && grep -q "no root B" "$T/kmsg" && ok "no root B: no games partition, and why" ||
	bad "no root B: '$(place)'"

# The clock set back from TrimUI's 2076 at any start whose RTC reads past
# 2070 (clock_once), not only the start that makes the games partition:
# ZyperOS Installer can make that partition itself
wrong() { (DATAPART_TEST=1 SYS=$T/sys RTC=$T/rtc; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart"; BUILT=$1; clock_wrong); }
echo 3365000000 > "$T/rtc"   # 2076
wrong 1765000000 && ok "a clock in 2076 is set back" || bad "a clock in 2076 left"
echo 1765700000 > "$T/rtc"   # 2025
wrong 1765000000 && bad "a good clock set back" || ok "a good clock left as it is"
echo 3365000000 > "$T/rtc"
wrong 0 && bad "set back with no build time" || ok "no build time: left as it is"
rm "$T/rtc"
wrong 1765000000 && bad "set back with no RTC, today's clock" || ok "no RTC: today's clock, from date, left as it is"
# In start(), before the games partition is looked for, outside the branch
# that makes it
awk '/^start\(\)/ { s = 1 } s && /^\tclock_once$/ { c = NR } s && /games=\$\(part zyperos\)/ { g = NR; exit }
	END { exit !(c && g && c < g) }' "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart" &&
	ok "clock_once at every start, not only when the games partition is made" ||
	bad "clock_once only when the games partition is made"
# The mount, with stand-ins: MOUNT_FAILS refusals before the kernel mounts
# it, FLAGS the boot sector's VolumeFlags (2: not unmounted cleanly)
# (programs first on PATH: a shell function cannot be named fsck.exfat in
# every sh)
mkdir -p "$T/bin"
cat > "$T/bin/mount" <<'SH'
#!/bin/sh
echo "mount $*" >> "$T/calls"; n=$(cat "$T/refused" 2> /dev/null || echo 0)
[ "$n" -ge "$MOUNT_FAILS" ] && exit 0; echo $((n + 1)) > "$T/refused"; exit 32
SH
cat > "$T/bin/fsck.exfat" <<'SH'
#!/bin/sh
echo "fsck.exfat $*" >> "$T/calls"; exit 1
SH
cat > "$T/bin/od" <<'SH'
#!/bin/sh
echo " $FLAGS"
SH
chmod 755 "$T/bin/mount" "$T/bin/fsck.exfat" "$T/bin/od"
# mounts WHICH FAILS FLAGS: the datapart's mount, its calls and its answer
mounts() {
	rm -f "$T/calls" "$T/refused" "$T/kmsg"
	: > "$T/calls"
	(T=$T MOUNT_FAILS=$2 FLAGS=$3 KMSG=$T/kmsg SPLASH_STAGE=$T/stage DATAPART_TEST=1 SYS=$T/sys PATH=$T/bin:$PATH
	 export T MOUNT_FAILS FLAGS
	 case $1 in
	 px2) . "$ROOT/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/datapart"
	      DATA=/dev/data MOUNT=$T/mnt CHECK_OUT=$T/check-out CARDCHECK=$T/none
	      repair; mount_data ;;
	 brick) . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/datapart"
	      SDCARD=$T/mnt CARDCHECK=$T/none
	      repair /dev/data; games_mount /dev/data ;;
	 esac) 2> "$T/stderr"
	echo "rc=$? mounts=$(grep -c '^mount' "$T/calls") repairs=$(grep -c '^fsck.exfat -p /dev/data$' "$T/calls")"
}
for d in px2 brick; do
	[ "$(mounts $d 0 0)" = "rc=0 mounts=1 repairs=0" ] && ok "$d: a clean partition mounted, no check" ||
		bad "$d: clean: $(mounts $d 0 0)"
	[ "$(mounts $d 1 0)" = "rc=0 mounts=2 repairs=1" ] &&
		ok "$d: one the kernel refuses repaired (fsck.exfat -p), then mounted" ||
		bad "$d: refused once: $(mounts $d 1 0)"
	[ "$(mounts $d 2 0)" = "rc=32 mounts=2 repairs=1" ] &&
		ok "$d: still refused after the repair: left unmounted, one repair, no loop" ||
		bad "$d: refused twice: $(mounts $d 2 0)"
	[ "$(mounts $d 0 2)" = "rc=0 mounts=1 repairs=1" ] && ok "$d: a dirty one repaired first, as ever" ||
		bad "$d: dirty: $(mounts $d 0 2)"
done
[ "$(mounts px2 1 0)" ] && [ -f "$T/check-out" ] && grep -q "status 1" "$T/check-out" &&
	(MOUNT=$T/mnt CHECK_LOG=card-check.txt CHECK_OUT=$T/check-out why="the kernel would not mount it"
	 . "$ROOT/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/datapart" 2> /dev/null
	 MOUNT=$T/mnt CHECK_LOG=card-check.txt CHECK_OUT=$T/check-out why="the kernel would not mount it"
	 mkdir -p "$T/mnt"; report) && grep -q -- '--- .* the kernel would not mount it; fsck.exfat -p:' "$T/mnt/card-check.txt" &&
	ok "px2: the repair's report on the card says why it ran" ||
	bad "px2: the report: $(cat "$T/mnt/card-check.txt" 2> /dev/null)"

# Then ZyperOS's own start (package/zyperos/zyperos.init) on such a card, the
# init as it ships with its paths moved: the games partition that stayed
# unmounted is no new card. It said "Setting up ZyperOS" for ever, over a copy
# that had nowhere to go; it says the card is damaged (C4), copies nothing,
# writes nothing where the card would be, and POWER works. A new card, mounted
# and empty, gets its copy as ever.
D=$T/init
mkdir -p "$D/seed/ZyperOS" "$D/seed/Roms/GB" "$D/sbin"
printf '#!/bin/sh\necho powerkey >> "%s/ran"\n' "$D" > "$D/sbin/powerkey"
printf 'echo launch >> "%s/ran"\n' "$D" > "$D/seed/ZyperOS/launch.sh"
echo launcher > "$D/seed/ZyperOS/zyperos.elf"
echo systems > "$D/seed/ZyperOS/systems.cfg"
chmod 755 "$D/sbin/powerkey"
sed -e "s|/tmp/|$D/tmp/|g" -e "s|^CARD=.*|CARD=$D/card|" -e "s|^SEED=.*|SEED=$D/seed|" \
	-e "s|/usr/lib/zyperos/|$D/none/|g" -e "s|> /dev/kmsg|>> $D/kmsg|g" -e "s|/usr/sbin/|$D/sbin/|g" \
	-e "s|/etc/default/|$D/none/|g" -e "s|/run/|$D/tmp/|g" \
	"$ROOT/plastron/buildroot/package/zyperos/zyperos.init" > "$D/zyperos.init"
printf '#!/bin/sh\n' > "$T/bin/sync"
chmod 755 "$T/bin/sync"
# starts MOUNTED: what a start on an empty card folder leaves: the last step
# said, whether the setup's line was asked for, the files on the card, what ran
starts() {
	rm -r "$D/card" "$D/tmp" "$D/ran" "$D/kmsg" 2> /dev/null
	mkdir -p "$D/card" "$D/tmp"
	echo "/dev/root / squashfs ro 0 0" > "$D/mounts"
	# With no partition over it the folder is the root's, which is read-only
	if [ "$1" = no ]; then chmod 555 "$D/card"; else echo "/dev/data $D/card exfat rw 0 0" >> "$D/mounts"; fi
	(PATH=$T/bin:$PATH ZYPEROS_MOUNTS=$D/mounts SPLASH_STAGE=$D/tmp/stage KMSG=/dev/null
	 export PATH ZYPEROS_MOUNTS SPLASH_STAGE KMSG
	 sh "$D/zyperos.init" start 2> "$D/err")
	n=0
	while [ ! -s "$D/ran" ] && [ $n -lt 100 ]; do n=$((n + 1)); sleep 0.1; done
	echo "stage=$(cat "$D/tmp/stage") setup=$([ -e "$D/tmp/splash-copy" ] && echo said || echo no)" \
		"files=$(find "$D/card" -type f | wc -l | tr -d ' ') ran=$(tr '\n' ' ' < "$D/ran")"
}
got=$(starts no)
[ "$got" = "stage=C4 setup=no files=0 ran=powerkey " ] &&
	grep -q "games partition is not mounted" "$D/kmsg" &&
	ok "a card that would not mount: said (C4), nothing copied, POWER works" ||
	bad "a card that would not mount: $got"
got=$(starts yes)
[ "$got" = "stage=L1 setup=said files=3 ran=launch " ] && ok "a new card, mounted and empty: copied and started" ||
	bad "a new card: $got; $(cat "$D/err")"

# The memory's rate in the kernel's log (the RK3326's datapart): at the step
# the driver has, left at the loader's by a driver that could not move it, and
# with no driver at all; the start goes on in each
said() { # CUR STEPS, "" for no driver
	rm -rf "$T/dmc" "$T/kmsg"
	[ -z "$1" ] || { mkdir "$T/dmc"; echo "$1" > "$T/dmc/cur_freq"; echo "$2" > "$T/dmc/available_frequencies"; }
	(DATAPART_TEST=1 KMSG=$T/kmsg DMC=$T/dmc
	 . "$ROOT/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/datapart"
	 memory_said) 2>&1
	echo "rc=$? $(cat "$T/kmsg")"
}
for c in "528000000|528000000|memory: at 528 MHz" \
         "786000000|328000000 666000000 786000000 |memory: at 786 MHz" \
         "333000000|528000000|memory: STAYS at 333 MHz, the driver did not take it to 528" \
         "||memory: no driver for its rate, left at the loader's"; do
	want=${c##*|}; cur=${c%%|*}; steps=${c#*|}; steps=${steps%|*}
	got=$(said "$cur" "$steps")
	[ "$got" = "rc=0 $want" ] && ok "px2: $want" || bad "px2: '$got', not '$want'"
done

# The RK3326's start() itself, run as init runs it and as usbdrive does once
# the computer is done with the card. The start's first program (zystart) has
# mounted a clean card and left /dev/early.card, which stays until the power
# goes: after Flash Drive it is there still, and the card is not mounted. The
# script as it ships, its paths moved, a plain file for the partition
S=$T/start
mkdir -p "$S/bin" "$S/dev" "$S/mnt" "$S/dmc" "$S/sys/queue"
: > "$S/data"
sed -e "s|/dev/early|$S/dev/early|g" -e "s|\[ ! -b \$DATA \]|[ ! -e \$DATA ]|" \
	"$ROOT/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/datapart" > "$S/datapart"
grep -q '\[ ! -e \$DATA \]' "$S/datapart" || bad "px2: start(): the partition's test is not where this check moves it"
printf '#!/bin/sh\necho "mount $*" >> "$S/calls"\necho "$S/data $S/mnt exfat rw 0 0" >> "$S/mounts"\n' > "$S/bin/mount"
printf '#!/bin/sh\necho "fsck $*" >> "$S/calls"\nexit 1\n' > "$S/bin/fsck.exfat"
printf '#!/bin/sh\n' > "$S/bin/seedrng"
chmod 755 "$S/bin/"*
# start_run FLAGS: what one start() leaves
start_run() {
	: > "$S/calls"
	(DATAPART_TEST=1 KMSG=$S/kmsg SPLASH_STAGE=$S/stage ZYBOOT_C1=$S/c1 DMC=$S/dmc MOUNTS=$S/mounts RTC_DEV0=$S/no-rtc0 RTC_DEV1=$S/no-rtc1 FLAGS=$1 PATH=$S/bin:$T/bin:$PATH
	 export S FLAGS
	 . "$S/datapart"
	 DATA=$S/data PART=$S/p DISK=$S/sys MOUNT=$S/mnt CHECK_OUT=$S/check-out CARDCHECK=$S/none CHECK_LOG=check.txt CHECK_CPU_MAX=
	 start) 2> "$S/stderr"
	echo "rc=$? repairs=$(grep -c '^fsck' "$S/calls") mounts=$(grep -c '^mount' "$S/calls") there=$(grep -c " $S/mnt " "$S/mounts")"
}
start_is() { # FLAGS WANTED WHAT
	got=$(start_run "$1")
	[ "$got" = "$2" ] && ok "px2: $3" || bad "px2: $3: $got, not $2"
}
root="/dev/root / squashfs ro 0 0"
echo "$root" > "$S/mounts"
start_is 0 "rc=0 repairs=0 mounts=1 there=1" "a plain start mounts the card"
: > "$S/dev/early.card"
printf '%s\n' "$root" "$S/data $S/mnt exfat rw 0 0" > "$S/mounts"
start_is 2 "rc=0 repairs=0 mounts=0 there=1" "a card the first program has mounted is left as it is"
echo "$root" > "$S/mounts"
start_is 0 "rc=0 repairs=0 mounts=1 there=1" "after Flash Drive the card is mounted again"
echo "$root" > "$S/mounts"
start_is 2 "rc=0 repairs=1 mounts=1 there=1" "after Flash Drive a card the computer left dirty is repaired, then mounted"

# RTC fallback: only runs hwclock on rtc1 when rtc0 is absent
printf '#!/bin/sh\necho "hwclock $*" >> "%s/calls"\n' "$S" > "$S/bin/hwclock"
chmod 755 "$S/bin/hwclock"
: > "$S/rtc0"
: > "$S/rtc1"
: > "$S/calls"
(DATAPART_TEST=1 RTC_DEV0=$S/rtc0 RTC_DEV1=$S/rtc1 PATH=$S/bin:$PATH
 . "$S/datapart"; rtc_fallback)
[ ! -s "$S/calls" ] && ok "px2: rtc0 present: rtc1 fallback skipped" ||
	bad "px2: rtc0 present: $(cat "$S/calls")"
: > "$S/calls"
(DATAPART_TEST=1 RTC_DEV0=$S/missing-rtc0 RTC_DEV1=$S/rtc1 PATH=$S/bin:$PATH
 . "$S/datapart"; rtc_fallback)
grep -qxF "hwclock -s -u -f $S/rtc1" "$S/calls" && ok "px2: rtc0 absent: restores from rtc1" ||
	bad "px2: rtc0 absent: $(cat "$S/calls")"

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-datapart: $fails failed"
	exit 1
fi
echo "check-datapart: all passed"
