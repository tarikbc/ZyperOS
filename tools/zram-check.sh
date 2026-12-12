#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-zram: the compressed swap in memory every handheld turns on at
# its start, zram's /dev/zram0 (plastron's package/zyperos/zyperos-zram,
# installed as /etc/init.d/zram). Three parts:
#
# 1. Each handheld's kernel has it, in the config its kernel is built from
#    (tools/kernelcfg.sh finds it, as for check-portkernel; a handheld
#    another's image carries, by that image's): SWAP, ZSMALLOC and ZRAM
#    built in, each "=y" as the last word on it, and LZ4. Linux 7.1 (the
#    RK3326's) has zram's own LZ4 (ZRAM_BACKEND_LZ4, and LZ4 the default);
#    the A133's 4.9 compresses through the crypto API (CRYPTO_LZ4). The
#    Brick's patches before 0063 lack them: no swap since 0019's trim, and
#    no zram.
# 2. Each image starts it: package/zyperos installs the script, the inittab
#    the image's overlays end with runs it right after ZyperOS's start, the
#    BusyBox fragments of its defconfig give swapon's -p (the script runs
#    BusyBox's own), and on the A133's kernel, which takes vm.swappiness up
#    to 100, the image's /etc/default/zram sets it no higher.
# 3. The script itself, on stand-in files (its ZRAM_* places and a stand-in
#    BusyBox): half of MemTotal, LZ4 before the size, the swap with priority
#    100 and the vm settings; a /dev/zram0 already a swap, or set up for
#    something else, left alone; no zram, no LZ4, or a failed swapon said
#    in the kernel's log and nothing left half done. And a port's usual
#    check (no swap in /proc/swaps and zram0's disksize 0) finds it taken.
set -u
cd "$(dirname "$0")/.."
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
P=plastron/buildroot
SCRIPT=$P/package/zyperos/zyperos-zram
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# What zram needs of a kernel: Linux 7.1's (zram's own LZ4), and the A133's
# 4.9 and the A523's 5.15 (the crypto API's: zram's own back ends came in
# 6.12)
NEEDS_71="SWAP ZSMALLOC ZRAM ZRAM_BACKEND_LZ4 ZRAM_DEF_COMP_LZ4"
NEEDS_49="SWAP ZSMALLOC ZRAM CRYPTO_LZ4"

echo "1. each handheld's kernel has zram, built in, with LZ4"
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	fl=$(flavor_of_device "$img")
	if ! kernel_configs "$name" "$T/k"; then
		bad "$name: $KWHY"
		continue
	fi
	needs=$NEEDS_71
	case $(flavor_get "$fl" SOC) in a133 | a523) needs=$NEEDS_49 ;; esac
	# shellcheck disable=SC2086 # options and paths, one a word
	miss=$(kernel_unset $needs -- $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT): $needs"
	else
		bad "$name's kernel ($KWHAT) lacks:$miss"
	fi
done
# The Brick's kernel as 1.1.2-rc.1 built it: no swap, no zram
if f=$(kernel_a133 brick "$T/rc1" 0063-); then
	# shellcheck disable=SC2086 # options, one a word
	miss=$(kernel_unset $NEEDS_49 -- "$f")
	if [ "$miss" = " SWAP ZSMALLOC ZRAM CRYPTO_LZ4" ]; then
		ok "the Brick's kernel before patch 0063 fails on all of them"
	else
		bad "the Brick's kernel before patch 0063 lacks '$miss', not ' SWAP ZSMALLOC ZRAM CRYPTO_LZ4'"
	fi
else
	bad "the Brick's kernel patches before 0063 do not apply"
fi

echo "2. each image starts it"
grep -q '^	$(INSTALL) -D -m 0755 $(ZYPEROS_PKGDIR)/zyperos-zram $(TARGET_DIR)/etc/init.d/zram$' \
	$P/package/zyperos/zyperos.mk && [ -f "$SCRIPT" ] &&
	ok "package/zyperos installs zyperos-zram as /etc/init.d/zram" ||
	bad "package/zyperos does not install $SCRIPT as /etc/init.d/zram"
# The last value a list of Buildroot configs gives KEY
last_of() {
	_k=$1
	shift
	cat "$@" | sed -n "s/^$_k=\"\(.*\)\"$/\1/p" | tail -n 1 | sed "s#\$(BR2_EXTERNAL_PX2_PATH)#$P#g"
}
seen=
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	case " $seen " in *" $img "*) continue ;; esac
	seen="$seen $img"
	fl=$(flavor_of_device "$img")
	[ "$(printf '%s\n' "$fl" | grep -c .)" = 1 ] || { bad "$img: not one flavor says DEVICE=$img"; continue; }
	configs=$P/configs/$(flavor_get "$fl" DEFCONFIG)
	for f in $(flavor_get "$fl" FRAGMENTS); do configs="$configs $P/board/$f"; done
	# shellcheck disable=SC2086
	if ! cat $configs | grep -q '^BR2_PACKAGE_ZYPEROS=y$'; then
		bad "$img's image has no ZyperOS package, so no /etc/init.d/zram"
		continue
	fi
	# The inittab and /etc/default/zram its overlays end with: the last
	# overlay that has one
	# shellcheck disable=SC2086
	overlays=$(last_of BR2_ROOTFS_OVERLAY $configs)
	tab= def=
	for o in $overlays; do
		[ -f "$o/etc/inittab" ] && tab=$o/etc/inittab
		[ -f "$o/etc/default/zram" ] && def=$o/etc/default/zram
	done
	if [ -z "$tab" ]; then
		bad "$img: none of its overlays ($overlays) has an inittab"
	elif awk '$0 == "::sysinit:/etc/init.d/zyperos start" { z = NR }
	          $0 == "::sysinit:/etc/init.d/zram start" && z && !s { s = NR }
	          END { exit !(z && s) }' "$tab"; then
		ok "$img's inittab (${tab#"$P"/}) starts the swap after ZyperOS"
	else
		bad "$img's inittab (${tab#"$P"/}) does not run /etc/init.d/zram start after /etc/init.d/zyperos start"
	fi
	# shellcheck disable=SC2086
	frags=$(last_of BR2_PACKAGE_BUSYBOX_CONFIG_FRAGMENT_FILES $configs)
	# shellcheck disable=SC2086
	if [ -n "$frags" ] && [ "$(cat $frags | grep -E '^(CONFIG_FEATURE_SWAPON_PRI=|# CONFIG_FEATURE_SWAPON_PRI is not set)' |
		tail -n 1)" = CONFIG_FEATURE_SWAPON_PRI=y ]; then
		ok "$img's BusyBox has swapon -p"
	else
		bad "$img's BusyBox fragments ($frags) do not set CONFIG_FEATURE_SWAPON_PRI=y"
	fi
	if [ "$(flavor_get "$fl" SOC)" = a133 ]; then
		sw=
		[ -n "$def" ] && sw=$(sed -n 's/^SWAPPINESS=//p' "$def" | tail -n 1)
		case $sw in
		[0-9] | [0-9][0-9] | 100) ok "$img's /etc/default/zram keeps vm.swappiness at $sw, within 4.9's 0 to 100" ;;
		*) bad "$img runs the A133's 4.9 kernel, which takes vm.swappiness up to 100, and its /etc/default/zram (${def:-none}) says '${sw}'" ;;
		esac
	fi
done

echo "3. the start script, on stand-in files"
# A stand-in BusyBox: says what it ran, and swapon adds its line to the
# stand-in /proc/swaps, as the kernel's
mkdir -p "$T/bin"
cat > "$T/bin/busybox" <<'EOF'
#!/bin/sh
echo "$*" >> "$ZRAM_PROC/calls"
case $1 in
mkswap) [ -z "${FAIL_MKSWAP:-}" ] ;;
swapon)
	[ -z "${FAIL_SWAPON:-}" ] || exit 1
	read -r bytes < "$ZRAM_SYS/disksize"
	printf '%s                              partition\t%s\t\t0\t\t%s\n' "$4" $((bytes / 1024 - 4)) "$3" >> "$ZRAM_PROC/swaps"
	;;
*) exit 1 ;;
esac
EOF
chmod +x "$T/bin/busybox"
# fresh MEMTOTAL_KB: a handheld at the start, zram0 there and empty
fresh() {
	rm -rf "$T/s"
	mkdir -p "$T/s/sys" "$T/s/proc/sys/vm"
	echo 0 > "$T/s/sys/disksize"
	echo "lzo-rle [lz4]" > "$T/s/sys/comp_algorithm"
	echo 60 > "$T/s/proc/sys/vm/swappiness"
	echo 3 > "$T/s/proc/sys/vm/page-cluster"
	printf 'Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n' > "$T/s/proc/swaps"
	printf 'MemTotal:       %s kB\nMemFree:          401234 kB\n' "$1" > "$T/s/proc/meminfo"
	: > "$T/s/proc/calls"
	: > "$T/s/kmsg"
}
# run [DEFAULTS]: the script's start; its status in $rc
run() {
	ZRAM_SYS=$T/s/sys ZRAM_PROC=$T/s/proc ZRAM_BUSYBOX=$T/bin/busybox ZRAM_DEFAULTS=${1:-$T/none} \
		KMSG=$T/s/kmsg sh "$SCRIPT" start
	rc=$?
}
val() { cat "$T/s/$1" 2> /dev/null; }
calls() { tr '\n' '|' < "$T/s/proc/calls"; }

if [ ! -f "$SCRIPT" ]; then
	bad "no $SCRIPT"
else
	fresh 998272
	run
	[ $rc = 0 ] && [ "$(val sys/disksize)" = 511115264 ] && [ "$(val sys/comp_algorithm)" = lz4 ] &&
		[ "$(calls)" = "mkswap /dev/zram0|swapon -p 100 /dev/zram0|" ] &&
		grep -q '^/dev/zram0 .*	100$' "$T/s/proc/swaps" &&
		[ "$(val proc/sys/vm/swappiness)" = 180 ] && [ "$(val proc/sys/vm/page-cluster)" = 0 ] &&
		grep -q '^zram: /dev/zram0 is the swap: 487 MB (half of MemTotal), lz4, priority 100; swappiness 180, page-cluster 0$' "$T/s/kmsg" &&
		ok "an A133 with 1 GB (MemTotal 998272 kB): 487 MB, lz4 first, BusyBox's mkswap and swapon -p 100, swappiness 180, page-cluster 0" ||
		bad "an A133 with 1 GB: rc $rc, disksize $(val sys/disksize), $(val sys/comp_algorithm), $(calls), swappiness $(val proc/sys/vm/swappiness), page-cluster $(val proc/sys/vm/page-cluster), said '$(val kmsg)'"

	# A port's usual check finds the swap taken: a swap in /proc/swaps,
	# zram0's disksize not 0 (PortMaster's Deponia sets up its own only
	# where both say none)
	if [ "$(awk 'NR > 1' "$T/s/proc/swaps" | wc -l)" -eq 0 ] && [ "$(val sys/disksize)" = 0 ]; then
		bad "a port's check (no swap, zram0's disksize 0) would set up zram0 again over it"
	else
		ok "a port's check sees zram0 in /proc/swaps and its disksize, and leaves it"
	fi

	# Again, on a /dev/zram0 that is the swap: nothing touched
	: > "$T/s/proc/calls"
	run
	[ $rc = 0 ] && [ -z "$(calls)" ] && [ "$(val sys/disksize)" = 511115264 ] &&
		[ "$(awk 'NR > 1' "$T/s/proc/swaps" | wc -l | tr -d ' ')" = 1 ] &&
		grep -q 'a swap already, left as it is' "$T/s/kmsg" &&
		ok "a second start, zram0 a swap already: left as it is" ||
		bad "a second start: rc $rc, $(calls), disksize $(val sys/disksize), said '$(val kmsg)'"

	fresh 1008032
	run
	[ "$(val sys/disksize)" = 516112384 ] && grep -q 'is the swap: 492 MB' "$T/s/kmsg" &&
		ok "an RK3326 with 1 GB (MemTotal 1008032 kB): 492 MB" ||
		bad "an RK3326 with 1 GB: disksize $(val sys/disksize), said '$(val kmsg)'"

	fresh 494592
	run
	[ "$(val sys/disksize)" = 253231104 ] && grep -q 'is the swap: 241 MB' "$T/s/kmsg" &&
		ok "an R36S clone with 512 MB (MemTotal 494592 kB): 241 MB, half its own" ||
		bad "an R36S clone with 512 MB: disksize $(val sys/disksize), said '$(val kmsg)'"

	fresh 998272
	run $P/board/brick/rootfs-overlay/etc/default/zram
	[ $rc = 0 ] && [ "$(val proc/sys/vm/swappiness)" = 100 ] && [ "$(val proc/sys/vm/page-cluster)" = 0 ] &&
		grep -q 'swappiness 100, page-cluster 0$' "$T/s/kmsg" &&
		ok "with the Brick's /etc/default/zram: swappiness 100" ||
		bad "with the Brick's /etc/default/zram: swappiness $(val proc/sys/vm/swappiness), said '$(val kmsg)'"

	# zram0 set up for something else (a port's own, not a swap): left
	fresh 998272
	echo 104857600 > "$T/s/sys/disksize"
	run
	[ $rc = 0 ] && [ -z "$(calls)" ] && [ "$(val sys/disksize)" = 104857600 ] &&
		[ "$(val sys/comp_algorithm)" = "lzo-rle [lz4]" ] && [ "$(val proc/sys/vm/swappiness)" = 60 ] &&
		grep -q 'set up already (104857600 bytes) but not as a swap, left as it is' "$T/s/kmsg" &&
		ok "zram0 set up already, not as a swap: nothing touched" ||
		bad "zram0 set up already: rc $rc, $(calls), disksize $(val sys/disksize), said '$(val kmsg)'"

	# A kernel without zram
	fresh 998272
	rm -rf "$T/s/sys"
	run
	[ $rc = 0 ] && [ -z "$(calls)" ] && [ "$(val proc/sys/vm/swappiness)" = 60 ] &&
		grep -q 'no zram in this kernel' "$T/s/kmsg" &&
		ok "a kernel without zram: says so, sets nothing" ||
		bad "a kernel without zram: rc $rc, $(calls), said '$(val kmsg)'"

	# A zram without LZ4: its compressor refused (a folder, so even root's
	# write fails), nothing set up
	fresh 998272
	rm -f "$T/s/sys/comp_algorithm"
	mkdir "$T/s/sys/comp_algorithm"
	run
	[ $rc != 0 ] && [ -z "$(calls)" ] && [ "$(val sys/disksize)" = 0 ] &&
		grep -q 'has no lz4, so no swap' "$T/s/kmsg" &&
		ok "a zram without lz4: no size, no swap, said in the kernel's log" ||
		bad "a zram without lz4: rc $rc, $(calls), disksize $(val sys/disksize), said '$(val kmsg)'"

	# swapon fails: zram0 reset, nothing else set
	fresh 998272
	FAIL_SWAPON=1
	export FAIL_SWAPON
	run
	unset FAIL_SWAPON
	[ $rc != 0 ] && [ "$(val sys/reset)" = 1 ] && [ "$(val proc/sys/vm/swappiness)" = 60 ] &&
		grep -q 'mkswap or swapon failed on /dev/zram0, so no swap' "$T/s/kmsg" &&
		ok "a swapon that fails: zram0 reset for whatever sets it up next, the vm settings as they were" ||
		bad "a swapon that fails: rc $rc, reset '$(val sys/reset)', swappiness $(val proc/sys/vm/swappiness), said '$(val kmsg)'"

	# No MemTotal
	fresh 998272
	echo 'MemFree: 1 kB' > "$T/s/proc/meminfo"
	run
	[ $rc != 0 ] && [ -z "$(calls)" ] && [ "$(val sys/disksize)" = 0 ] &&
		grep -q 'no MemTotal' "$T/s/kmsg" &&
		ok "no MemTotal: no size guessed, no swap" ||
		bad "no MemTotal: rc $rc, $(calls), disksize $(val sys/disksize), said '$(val kmsg)'"
fi

echo "zram: $fails failed"
[ "$fails" = 0 ]
