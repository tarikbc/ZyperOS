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
# dirty one repaired first, as ever.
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

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-datapart: $fails failed"
	exit 1
fi
echo "check-datapart: all passed"
