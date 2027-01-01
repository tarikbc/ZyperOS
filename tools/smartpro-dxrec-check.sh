#!/bin/sh
# make check-smartpro-dxrec: the Smart Pro's DX delays found once per unit
# and kept on its card, as TrimUI's boot0 keeps its own (boot loader patch
# 0003, docs/devices/smartpro.md, "The scan, once per unit"). Its record
# code, dram_sun50i_a133_dxrec.h as the patch adds it, runs on the host with
# a made-up unit and card (tools/smartpro-dxrec-check.c), and again changed
# so it scans at every start, takes another unit's record, or does not scan
# again when the saved values fail the check, which has to fail. The
# committed boot loader is the one that starts on a Smart Pro. The patch, the
# defconfig and the card's layout: the record on, only from the card, in a
# sector of the gap between the boot loader and the boot
# partition that the installer's update writes with the image's zeros. The
# Brick's boot loader scans as well, at every start, and has none of the record.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
P=$B/smartpro/u-boot/patches/0003-a133-dram-dx-record.patch
H=arch/arm/mach-sunxi/dram_sun50i_a133_dxrec.h
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/smartpro-dxrec.XXXXXX")
trap 'rm -rf "$T"' EXIT
CC=${CC:-cc}

# The new file's lines, as patch 0003 adds it
newfile() {
	awk -v f="$2" '
		$0 == "+++ b/" f { on = 1; next }
		on && /^@@ / { next }
		on && /^--- a\// { exit }
		on && /^\+/ { print substr($0, 2); next }
		on && /^$/ { print ""; next }
		on { exit }' "$1"
}

if [ ! -f "$P" ]; then
	bad "no boot loader patch 0003 (the DX record): $P"
	echo "smartpro-dxrec: $fails failed"
	exit 1
fi

# 1. The record's code on a made-up unit and card
mkdir -p "$T/rec"
newfile "$P" "$H" > "$T/rec/dram_sun50i_a133_dxrec.h"
if ! grep -q '^static unsigned long mctl_dx_init_saved' "$T/rec/dram_sun50i_a133_dxrec.h"; then
	bad "patch 0003 adds no $H with mctl_dx_init_saved()"
elif $CC -std=gnu11 -Wall -Wextra -Werror -O1 -g -I"$T/rec" -o "$T/check" tools/smartpro-dxrec-check.c 2> "$T/cc" &&
	"$T/check" > "$T/out"; then
	ok "the record: its format, and a scan on the first start only, saved values after ($(tail -1 "$T/out"))"
else
	bad "the record's code on the host:"; cat "$T/cc" "$T/out" 2> /dev/null | sed 's/^/       /'
fi

# 2. The check fails on a start that scans every time (the scan alone), on
# a record that is not the unit's, on saved values that fail the check with
# no new scan (the configured values instead, as before my choice), and
# on a new scan that starts from the saved values, not the configured ones
mutate() {
	python3 - "$T/rec/dram_sun50i_a133_dxrec.h" "$1/dram_sun50i_a133_dxrec.h" "$2" "$3" <<'EOF'
import sys
src, dst, a, b = sys.argv[1:]
s = open(src).read()
if s.count(a) != 1:
    sys.exit(1)
open(dst, "w").write(s.replace(a, b))
EOF
}
for m in scan unit rescan from; do
	mkdir -p "$T/$m"
	case $m in
	scan) what='scans every time'
		mutate "$T/$m" 'if (state == DXREC_OK) {' 'if (0) {' ;;
	unit) what="takes another unit's record"
		mutate "$T/$m" 'return DXREC_UNIT;' ';' ;;
	rescan) what='does not scan again when the saved values fail the check'
		mutate "$T/$m" 'state = DXREC_FAILED;' \
			'return mctl_dx_init_configured(config, "the saved values failed the check");' ;;
	from) what='scans again from the saved values'
		mutate "$T/$m" '		p = para;
		*config = ranks;' '' ;;
	esac || { bad "the $m change does not apply to the record's code"; continue; }
	if $CC -std=gnu11 -w -O1 -I"$T/$m" -o "$T/check-$m" tools/smartpro-dxrec-check.c 2> /dev/null &&
		! "$T/check-$m" > /dev/null; then
		ok "the check fails on a start that $what"
	else
		bad "the check passes a start that $what"
	fi
done

# 3. The patch: on for the Smart Pro, needs the scan and SPL's legacy card
# driver, the start through mctl_dx_init_saved(), only from the card's
# 128 KiB, the card's own sector
grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_RECORD=y' "$P" && grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR=8191' "$P" &&
	grep -qx '+	depends on DRAM_SUNXI_A133_DX_SCAN && SPL_MMC && !SPL_DM_MMC' "$P" &&
	grep -qx '+	select SPL_MMC_WRITE' "$P" && grep -qx '+	select SPL_CRC32' "$P" &&
	ok "the defconfig turns the record on, on the scan and SPL's card driver with writes" ||
	bad "the Smart Pro's defconfig or Kconfig does not have the record as the scan's, sector 8191"
grep -q '^+	return mctl_dx_init_saved(&config);' "$P" &&
	grep -q '^+	    readb(&egon->boot_media) != SUNXI_BOOTED_FROM_MMC0_HIGH)' "$P" &&
	grep -q '^+	ulong lba = CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR;' "$P" &&
	grep -q '^+#include "dram_sun50i_a133_dxrec.h"' "$P" &&
	ok "SPL starts through the record, only from the card's 128 KiB, on the configured sector" ||
	bad "the DRAM driver does not start through mctl_dx_init_saved() from the card's 128 KiB"

# 3b. The committed boot loader is the one that starts: 1.1.2's and
# 1.1.3-rc.1's file. 1.1.3-rc.2's gave the card's driver memory before the
# DRAM is up, and a card written with it did not start
# (docs/devices/smartpro.md, "The scan, once per unit"). A new boot loader
# takes this line only after a card freshly written with it has started on a
# real Smart Pro, twice from fully off
STARTS=458f550df63c95e5791b2fb9d5dae2110a20bd307d800a173140ed5a1c986ba6
if [ "$(python3 -I -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' \
	$B/smartpro/bootloader/u-boot-sunxi-with-spl.bin)" = "$STARTS" ]; then
	ok "the committed boot loader is the one that starts on a Smart Pro (1.1.2's and 1.1.3-rc.1's)"
else
	bad "the committed boot loader is not one that has started on a real Smart Pro from a freshly written card"
fi
if sed -n 's/^+//p' "$P" | awk '/^static void \*dxrec_card\(void\)/ { on = 1 } on { print } on && /^}/ { exit }' |
	grep -q 'gd->malloc_limit'; then
	bad "patch 0003 gives the card's driver memory before the DRAM is up, as 1.1.3-rc.2's: its card job then runs through the scan"
else
	ok "patch 0003 is that boot loader's: SPL's early pool keeps its size of 0 until the DRAM is up"
fi

# 4. The sector: past the committed boot loader at 128 KiB, before the boot
# partition at 4 MiB, in the span an update writes (128 KiB to the root)
G=$B/smartpro/genimage.cfg
BIN=$B/smartpro/bootloader/u-boot-sunxi-with-spl.bin
uoff=$(awk '/partition u-boot/ { on = 1 } on && /offset/ { print $3; exit }' "$G")
boff=$(awk '/partition boot /  { on = 1 } on && /offset/ { print $3; exit }' "$G")
bytes() { case $1 in *K) echo $((${1%K} * 1024)) ;; *M) echo $((${1%M} * 1048576)) ;; *) echo "$1" ;; esac; }
end=$(( $(bytes "$uoff") + $(wc -c < "$BIN") ))
sec=8191
# The update's start is the installer's own fact for the Smart Pro, its
# row's boot_loader_at (installer/src-tauri/src/cards.rs), which its card
# layout above holds it to
skip=$(awk '/id: "smartpro",/ { on = 1 } on && /boot_loader_at:/ { print $2, $3, $4; exit }' installer/src-tauri/src/cards.rs)
if [ "$uoff" = 128K ] && [ "$boff" = 4M ] && [ $((sec * 512)) -ge "$end" ] && [ $(((sec + 1) * 512)) -le "$(bytes "$boff")" ] &&
	[ "$skip" = "128 * 1024," ]; then
	ok "sector $sec is in the gap: the boot loader ends at byte $end, the boot partition starts at 4 MiB"
else
	bad "sector $sec is not between the boot loader (128 KiB, $end) and the boot partition ($boff)"
fi

# 5. The Brick's boot loader: none of it
L=$B/brick/bootloader/u-boot-sunxi-with-spl.bin
if grep -rq 'DX_RECORD\|dxrec' $B/brick/u-boot/patches/ || grep -aq 'no saved DX delays, %s' "$L"; then
	bad "the Brick's boot loader patches or its committed file have the DX record"
else
	ok "the Brick's boot loader has no DX record: its SPL starts no card before the DRAM is up"
fi

# 6. The Brick's scan, the Brick Pro's too: patch 0014 on in its defconfig, from
# the values it wrote on every unit before, LPDDR3 at 672 MHz, and the
# committed boot loader built with it
S=$B/brick/u-boot/patches/0014-a133-dram-dx-scan.patch
if [ -f "$S" ] && awk 'index($0, "+++ b/configs/trimui-brick_defconfig") == 1 { on = 1; next } /^---/ { on = 0 } on' "$S" |
	grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_SCAN=y'; then
	ok "the Brick's defconfig turns the scan on"
else
	bad "the Brick's boot loader has no patch 0014 that turns the scan on"
fi
n=0
for v in CONFIG_DRAM_CLK=672 CONFIG_SUNXI_DRAM_A133_LPDDR3=y CONFIG_DRAM_SUNXI_TPR10=0x2fbbdf \
	CONFIG_DRAM_SUNXI_TPR11=0x18160b0e CONFIG_DRAM_SUNXI_TPR12=0x0f10100f; do
	grep -qx "+$v" $B/brick/u-boot/patches/0004-trimui-brick-board.patch && n=$((n + 1))
done
[ $n = 5 ] && ! grep -h '^+CONFIG_DRAM_\(CLK\|SUNXI_TPR\)' $B/brick/u-boot/patches/0005* $B/brick/u-boot/patches/0006* "$S" 2> /dev/null | grep -q . &&
	ok "the Brick's scan starts from the values it had, LPDDR3 at 672 MHz" ||
	bad "the Brick's memory values or its clock are not the ones the scan was made for"
grep -aq 'DX scan %s:' "$L" && grep -aq 'the DX delays do not read back' "$L" &&
	ok "the Brick's committed boot loader scans and hands the values to the log" ||
	bad "the Brick's committed boot loader has no DX scan: make brick-bootloader"
# ...and it never costs a start: patch 0015 on in the Brick's defconfig alone,
# with an end for each wait and the configured delays after any bad search
E=$B/brick/u-boot/patches/0015-a133-dram-dx-scan-limits.patch
if [ -f "$E" ] && awk 'index($0, "+++ b/configs/trimui-brick_defconfig") == 1 { on = 1; next } /^---/ { on = 0 } on' "$E" |
	grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_SCAN_LIMITS=y' && ! grep -rq 'DX_SCAN_LIMITS' $B/smartpro/u-boot/patches/; then
	ok "the Brick's defconfig gives the scan an end, and the Smart Pro's boot loader has none of it"
else
	bad "the Brick's boot loader has no patch 0015 that ends its scan, or the Smart Pro's has it on"
fi
n=0
for w in 'found, in use' 'a lane had too few good steps' 'the search ran into its time limit' 'the found ones failed the memory test' \
	'the last start did not end' 'an earlier start did not end' 'mark none; ' 'mark trying; not searched' 'mark bad; not searched' dram_search; do
	grep -aq "$w" "$L" && n=$((n + 1))
done
[ $n = 10 ] && ! grep -aq dram_search $B/smartpro/bootloader/u-boot-sunxi-with-spl.bin &&
	ok "the Brick's committed boot loader says in the log how the scan ended" ||
	bad "the Brick's committed boot loader does not have the scan's words for the log: make brick-bootloader"
# 1.1.2's and 1.1.3-rc.1's file, with no scan, has started on real Bricks. One
# with the scan takes this line only after a card freshly written with it has
# started on a real Brick, twice from fully off
STARTS=f326082329f363ce3aada6c64e19e153d3f7a88e3f42fbe7907745de8b4c9302
if [ "$(python3 -I -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$L")" = "$STARTS" ]; then
	ok "the Brick's committed boot loader is one that has started on a real Brick"
else
	bad "the Brick's committed boot loader is not one that has started on a real Brick from a freshly written card"
fi

echo "smartpro-dxrec: $fails failed"
[ "$fails" = 0 ]
