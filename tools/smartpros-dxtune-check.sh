#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-smartpros-dxtune: the Smart Pro S's memory delays checked on each
# unit, and tuned where they need it (U-Boot patch 0006, docs/devices/
# smartpros.md, "The memory's delays"), from the files the builds use, no
# build and no device:
#  1. the search, as the patch adds it, on a made-up memory
#     (tools/smartpros-dxtune-check.c): today's values or the middle of a clear
#     window, and an end;
#  2. the same with one rule taken out, which has to fail;
#  3. what it sends through the memory, its own arm64 code, on this computer
#     when it is one;
#  4. no clock and no supply in it, on in the defconfig, and the memory's own
#     calibration with an end (patch 0007);
#  5. the start's log has what it found, and the committed boot loader has it.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board/smartpros
P=$B/u-boot/patches/0006-a523-dram-dx-tune.patch
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/smartpros-dxtune.XXXXXX")
trap 'rm -rf "$T"' EXIT
CC=${CC:-cc}

# The patch's new files, as it adds them
mkdir "$T/src"
awk -v out="$T/src" '
	/^diff --git / { f = ""; new = 0 }
	/^new file mode/ { new = 1 }
	/^\+\+\+ b\// && new { n = split($2, a, "/"); f = out "/" a[n]; next }
	/^@@ / { next }
	f != "" && /^\+/ { print substr($0, 2) > f }' "$P"
for f in dram_sun55i_a523_dxnote.h dram_sun55i_a523_dxtraffic.h dram_sun55i_a523_dxtune.h \
	dram_sun55i_a523_dxsay.h dram_sun55i_a523_fdt.c; do
	[ -s "$T/src/$f" ] || { bad "patch 0006 adds no $f"; echo "smartpros-dxtune: $fails failed"; exit 1; }
done
build() { # DIR OUT OPTIONS...
	d=$1 o=$2
	shift 2
	$CC -std=gnu11 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable -Wno-unused-const-variable \
		-O2 "$@" -I "$d" -o "$o" tools/smartpros-dxtune-check.c
}

# 1. The search on a made-up memory
if build "$T/src" "$T/check" && "$T/check" > "$T/out"; then
	sed 's/^  /       /' "$T/out" | sed '$d'
	ok "$(tail -1 "$T/out")"
else
	bad "the search on a made-up memory:"
	sed 's/^/       /' "$T/out" 2> /dev/null
fi

# 2. One rule out, and the check has to fail
mutate() { # NAME WHAT FROM TO
	mkdir "$T/$1"
	cp "$T"/src/*.h "$T/$1/"
	if ! python3 -I - "$T/$1/dram_sun55i_a523_dxtune.h" "$3" "$4" <<'PY'
import sys
f, a, b = sys.argv[1:]
s = open(f).read()
if s.count(a) != 1:
    sys.exit(1)
open(f, "w").write(s.replace(a, b))
PY
	then
		bad "the change \"$2\" does not apply"
	elif build "$T/$1" "$T/check-$1" 2> "$T/cc" && ! "$T/check-$1" > /dev/null; then
		ok "a search that $2 fails it"
	else
		bad "a search that $2 passes"; cat "$T/cc"
	fi
}
mutate mixed "takes an edge that is not clear" 'said = DX_UNCLEAR;' ';'
mutate narrow "takes a window of any width" 'win[l].hi - win[l].lo + 1 < DX_MIN_STEPS' '0'
mutate late "looks at no clock" 'if (timer_get_us() - t->start > DX_TUNE_US)' 'if (0)'
mutate long "skips the longer test" '!(dx_errors(&t, DX_LONG_BYTES) & t.lanes)' '1'
mutate back "leaves the values under test" '	if (said != DX_MOVED) {' '	if (0) {'
mutate edge "goes to the window's end, not its middle" 'int mid = (w->lo + w->hi) / 2;' 'int mid = w->hi;'

# 3. The traffic itself
case $(uname -m) in
arm64 | aarch64)
	if build "$T/src" "$T/traffic" -DREAL_TRAFFIC && "$T/traffic" > "$T/out"; then
		ok "$(cat "$T/out")"
	else
		bad "the traffic's code:"; sed 's/^/       /' "$T/out" 2> /dev/null
	fi ;;
*) echo "  skip the traffic's code is arm64's, this computer is not" ;;
esac

# 4. Timing only: the new code writes no register of its own, names no power
# chip and no clock
if grep -niE 'axp|pmic|i2c|volt|mvolt|ccm|pll|writel|setbits|clrsetbits' "$T"/src/*.h "$T"/src/*.c | grep -v 'no clock and no supply' > "$T/out"; then
	bad "the search touches more than the delays:"; sed 's/^/       /' "$T/out"
else
	ok "it names no supply and no clock, and writes no register but through the driver's delays"
fi
grep -qx '+CONFIG_DRAM_SUNXI_A523_DX_TUNE=y' "$P" && grep -qx '+	mctl_dx_tune(&para, &config, (struct dx_note \*)DX_NOTE_ADDR);' "$P" &&
	ok "the Smart Pro S's defconfig has it on, after the setup with the configured values" ||
	bad "the Smart Pro S's defconfig or the driver does not have the search"
if [ "$(grep -c '^+.*!left--' "$B/u-boot/patches/0007-a523-read-calibration-ends.patch")" = 2 ]; then
	ok "the memory's own calibration ends for both ranks"
else
	bad "patch 0007 does not end the read calibration's two waits"
fi

# 5. The log's lines, from a made-up node, and none without one
mkdir "$T/dram"
printf '\000\000\004\260' > "$T/dram/dram_clk"
printf '\307\305\304\302' > "$T/dram/dram_tpr11"
printf '\065\077\060\057' > "$T/dram/dram_tpr12"
printf 'moved in 182 ms; read 23-3b 2f\000' > "$T/dram/zyperos,dx-tune"
sed -n '/^device_log() {/,/^}/p' sd/smartpros/device.sh > "$T/log.sh"
LOG=$T/log DRAM_NODE=$T/dram sh -c '. "$1"; device_log' - "$T/log.sh"
LOG=$T/none DRAM_NODE=$T/nothing sh -c '. "$1"; device_log' - "$T/log.sh"
if [ "$(cat "$T/log" 2> /dev/null)" = "smartpros: memory at 1200 MHz, dram_tpr11 0xc7c5c4c2, dram_tpr12 0x353f302f
smartpros: memory delays moved in 182 ms; read 23-3b 2f" ] && [ ! -s "$T/none" ]; then
	ok "each start's log says the values in use and what the search found"
else
	bad "the start's log says:"; cat "$T/log" "$T/none" 2> /dev/null
fi
grep -aq 'search %u, %u ms' $B/bootloader/u-boot-sunxi-with-spl.bin && grep -aq 'zyperos,dx-tune' $B/bootloader/u-boot-sunxi-with-spl.bin &&
	ok "the committed boot loader is built with it" ||
	bad "the committed boot loader is not built with it: make -C plastron smartpros-bootloader"

if [ $fails -ne 0 ]; then echo "smartpros-dxtune: $fails failed"; exit 1; fi
echo "smartpros-dxtune: the memory's delays, from each unit's own window"
