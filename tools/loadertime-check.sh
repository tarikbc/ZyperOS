#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-loadertime: what a log pack says about the time before the
# kernel. The RG35XX SP's launcher writes the line the TrimUI handhelds'
# sincereset writes (src/device/startmarks.h, run here); the Brick's start
# script, which the Smart Pro runs and the Smart Pro S reads, prints U-Boot's
# own times (bootstage) and what the Smart Pro's card holds of its saved DX
# delays (dram_record), on a made-up card and device tree.
set -u
cd "$(dirname "$0")/.."
I=$PWD/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick
S=$PWD/plastron/buildroot/board/smartpros/rootfs-overlay/etc/init.d/smartpros
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
is() { [ "$2" = "$3" ] && ok "$1" || bad "$1: \"$2\", not \"$3\""; }
T=$(mktemp -d "${TMPDIR:-/tmp}/loadertime.XXXXXX")
trap 'rm -rf "$T"' EXIT

# 1. The RG35XX SP: 72 million ticks at 24 MHz are 3 s, 1 s of them Linux's
cat > "$T/m.c" <<'EOC'
#include "startmarks.h"
int main(int c, char **v) { (void)c; startmarks_write(v[1], 72000000ULL, 24000000ULL, 1.0); startmarks_write(v[2], 1, 0, 1.0); return 0; }
EOC
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -Isrc/device -o "$T/m" "$T/m.c" 2> "$T/cc" && "$T/m" "$T/marks" "$T/none"; then
	is "the RG35XX SP's line is sincereset's, and the first frame" "$(tr '\n' '|' < "$T/marks")" \
		"timer 3.000 s since reset (24000000 Hz), kernel up 1.000 s, before the kernel 2.000 s|1.00 first frame|"
	is "a counter with no rate says no time before the kernel" "$(cat "$T/none")" "1.00 first frame"
else
	bad "src/device/startmarks.h does not build: $(head -1 "$T/cc")"
fi
grep -q 'printf("timer %.3f s since reset (%llu Hz), kernel up %.3f s, before the kernel %.3f s\\n"' \
	plastron/buildroot/package/brick-tools/src/sincereset.c &&
	ok "sincereset still writes that line" || bad "sincereset's line is another one now: src/device/startmarks.h has to match it"
grep -q 'startmarks_write("/tmp/boot-times", ticks, hz' src/device/rg35xxsp.c &&
	ok "the RG35XX SP writes it into /tmp/boot-times" || bad "src/device/rg35xxsp.c writes no time before the kernel into /tmp/boot-times"

# 2. U-Boot's times, from the Brick's script and from the Smart Pro S's
run() { sh -c 'BRICK_INIT_TEST=1; . "$0"; "$@"' "$I" "$@" 2>&1; }
mkdir -p "$T/bs/0" "$T/bs/1" "$T/bs/2"
printf 'board_init_f\0' > "$T/bs/0/name"; printf '\000\036\204\200' > "$T/bs/0/mark"
printf 'start_kernel\0' > "$T/bs/1/name"; printf '\000\045\221\021' > "$T/bs/1/mark"
printf 'dm_f\0' > "$T/bs/2/name"; printf '\000\000\000\011' > "$T/bs/2/accum"
is "U-Boot's stages in seconds from reset" "$(run bootstage "$T/bs" | tr '\n' '|')" \
	"uboot board_init_f 2.000000|uboot start_kernel 2.461969|"
is "no stages, no lines" "$(run bootstage "$T/no")" ""
grep -q '^	bootstage >> /tmp/boot-times$' "$S" && ! grep -q '^bootstage()' "$S" &&
	ok "the Smart Pro S's script uses the same one" || bad "the Smart Pro S's script has its own bootstage, or does not write it"
# After the splash has gone, never in the start's own way
late=$(awk '/mark "governor: ondemand"/ { on = 1 } on && /^	\) &$/ { exit } on { print }' "$I")
echo "$late" | grep -q 'bootstage >> /tmp/boot-times' && echo "$late" | grep -q 'dram_record /dev/mmcblk0 /proc/device-tree/dram >> /tmp/boot-times' &&
	ok "the Brick's script writes both after the first frame" || bad "the Brick's script does not write U-Boot's times and the DRAM record after the first frame"

# The scan's line, U-Boot's own words from its node, and nothing without it
SEARCH="mark none; fixed, the found ones failed the memory test; found 0x18160c0e 0x0f10100f, good steps write 21 21 21 21 read 21 21 21 21; fixed 0x18160b0e 0x0f10100f"
mkdir -p "$T/node"; printf '%s\0' "$SEARCH" > "$T/node/dram_search"
is "the scan's line as U-Boot wrote it" "$(run dram_search "$T/node")" "$SEARCH"
is "no line where the boot loader gives none" "$(run dram_search "$T/no")" ""
# The boot loader's mark in the RTC's word 4 ("trying", 0x5dd5): gone after the
# first frame of a start with the found delays, on the Brick alone
reg() { python3 -I -c 'import sys; open(sys.argv[1], "wb").write(b"A" * 16 + bytes.fromhex(sys.argv[2]) + b"A" * 12)' "$T/rtc" "$1"; }
left() { od -An -v -tx1 "$T/rtc" | tr -d ' \n' | cut -c33-40; }
USED="mark none; found, in use; found 0x18160c0e 0x0f10100f, good steps write 21 21 21 21 read 21 21 21 21; fixed 0x18160b0e 0x0f10100f"
GONE="dram search: mark cleared, the found delays came to a picture"
FRAME="4,391,5210344,-;zyperos: first frame at 5.210 s"
# end LINE DEVICE KERNEL'S LOG: what came to the start's marks and to ZyperOS's log
end() {
	echo "device $2" > "$T/system"; : > "$T/times"; : > "$T/card.log"
	echo "$3" > "$T/kmsg"
	BRICK_INIT_TEST=1 BOOT_TIMES=$T/times SHELL_FILE=$I sh -c '. "$SHELL_FILE"; dram_search_end "$@"' - "$1" "$T/rtc" "$T/system" "$T/kmsg" "$T/card.log" 2> /dev/null
	echo "$(left) [$(cat "$T/times")] [$(tr '\n' '|' < "$T/card.log")]"
}
reg d55df58a
is "the first frame with the found delays clears the mark, and the log on the card says it" "$(end "$USED" brick "$FRAME")" \
	"00000000 [$GONE] [dram search: $USED|$GONE|]"
is "  ...and no other word" "$(tr -d '\0' < "$T/rtc")" "AAAAAAAAAAAAAAAAAAAAAAAAAAAA"
reg d55df58a
is "a start with no first frame leaves it" "$(end "$USED" brick "4,390,5110344,-;splash: gave up")" "d55df58a [] []"
is "the Smart Pro has none of it" "$(end "$USED" smartpro "$FRAME")" "d55df58a [] []"
is "a boot loader with no scan's line neither" "$(end "" brick "$FRAME")" "d55df58a [] []"
for bad in "mark trying; not searched, the last start did not end" "mark bad; not searched, an earlier start did not end" \
	"mark none; fixed, a lane had too few good steps; found 0x18160c0e 0x0f10100f"; do
	reg d65df58a
	is "a start with the fixed delays leaves it and says why ($bad)" "$(end "$bad; fixed 0x18160b0e 0x0f10100f" brick "$FRAME")" \
		"d65df58a [] [dram search: $bad; fixed 0x18160b0e 0x0f10100f|]"
done
reg d65df58a
is "the mark bad stays, whatever the line says" "$(end "$USED" brick "$FRAME")" "d65df58a [] [dram search: $USED|]"
is "no registers, no word" "$(run dram_mark_clear "$USED" "$T/none")" ""
closed=$(awk '/^	if ! missing=/ { on = 1 } on { print } on && /^	fi$/ { exit }' "$I")
echo "$closed" | grep -A 3 'closed_picture' | grep -q '^		dram_mark_clear "$search" $RTC_WORDS >> $BOOT_TIMES$' &&
	ok "a card without the closed files leaves no mark" || bad "a start that ends at the closed files' picture leaves the mark"
grep -q '^	\[ -z "$search" \] || dram_search_end "$search" $RTC_WORDS /etc/zyperos/system /dev/kmsg' "$I" &&
	ok "the Brick's script does it, beside the start" || bad "the Brick's script does not clear the scan's mark after the first frame"
grep -q '^	\[ -n "$search" \] && mark "dram search: $search"$' "$I" &&
	ok "the Brick's script writes it beside the delays in use" || bad "the Brick's script does not write the scan's line"

# The most there can be: every record U-Boot has room for, its name longer
# than any, between the start's other lines. The log pack's report has the
# last line, which the marks' room (src/hwreport.h) once cut
most=$(cat plastron/buildroot/board/*/u-boot/patches/*.patch | sed -n 's/^+CONFIG_BOOTSTAGE_RECORD_COUNT=//p' | sort -n | tail -1)
is "U-Boot's records, at most" "$most" 60
i=0
while [ $i -lt 60 ]; do
	mkdir -p "$T/all/$i"
	printf 'a_stage_with_a_name_longer_than_any_there_is\0' > "$T/all/$i/name"; printf '\377\377\377\377' > "$T/all/$i/mark"
	i=$((i + 1))
done
{
	# The start's own marks, one of each line the scripts write, a panel's
	# name, a DRAM scan's line and a DRAM record as long as they come (no
	# start has both of these)
	cat "$T/marks"
	grep -h -o 'mark ["a-z][^&|;]*' "$I" "$S" "${I%/*}/datapart" "${I%/*}/usbgadget" | sed 's/^mark /1234.56 /; s/\$panel/the longest name of a panel there is/; s/\$dram/1234 MHz, dram_tpr11 0x12345678, dram_tpr12 0x12345678/; s/\$search/'"$SEARCH"/
	echo "$GONE"
	echo "dram record: another boot loader's, not in use (dram_tpr11 0x1a141118, dram_tpr12 0x13141313)"
	run bootstage "$T/all"
	echo "1234.56 the last line"
} > "$T/full"
cat > "$T/r.c" <<'EOC'
#include "hwreport.h"
#include <stdio.h>
int main(int c, char **v)
{
	static hw_facts f; static char out[HWREPORT_ROOM];
	FILE *t = fopen(v[c - 1], "r");
	/* as src/device/hwfacts.h's hwf_text reads it */
	f.boot_times[fread(f.boot_times, 1, sizeof f.boot_times - 1, t)] = 0;
	f.closed_total = -1;
	hwreport_build(&f, out, sizeof out);
	fputs(out, stdout);
	return 0;
}
EOC
if ${CC:-cc} -std=gnu11 -D_GNU_SOURCE -Isrc -o "$T/r" "$T/r.c" src/hwreport.c src/klog.c 2> "$T/cc" && "$T/r" "$T/full" > "$T/report"; then
	is "a start with all of them is in the report to its last line, of $(wc -c < "$T/full" | tr -d ' ') bytes" "$(tail -1 "$T/report")" "  1234.56 the last line"
	is "  ...every one of U-Boot's" "$(grep -c '^  uboot a_stage_with_a_name_longer_than [0-9.]*$' "$T/report")" 60
else
	bad "src/hwreport.c does not build: $(grep -m1 -i 'error\|undefined' "$T/cc")"
fi

# 3. The Smart Pro's record: a card with a boot loader and sector 8191
mkdir -p "$T/dram"
printf '\000\000\003\030' > "$T/dram/dram_clk"
printf '\033\024\021\030' > "$T/dram/dram_tpr11"
printf '\023\024\023\023' > "$T/dram/dram_tpr12"
card() { # RECORD'S LOADER, TPR11, or MAGIC alone
	python3 -I - "$T/card" "$@" <<'EOP'
import struct, sys
out, magic, spl, tpr11 = sys.argv[1], *(int(x, 16) for x in sys.argv[2:])
b = bytearray(4 << 20)
struct.pack_into("<I", b, 131072 + 12, 0x11223344)
if magic:
    struct.pack_into("<13I", b, 8191 * 512, magic, 1, 1, 2, 3, 4, spl, 5, 792, tpr11, 0x13141313, 1024, 0)
open(out, "wb").write(b)
EOP
}
rec() { run dram_record "$T/card" "$T/dram"; }
card 0 0 0; is "an empty sector" "$(rec)" "dram record: none, this start scanned"
card 5844595a 11223344 1b141118; is "this loader's record with the values in use" "$(rec)" "dram record: this boot loader's, in use"
card 5844595a 55667788 1a141118; is "another loader's" "$(rec)" "dram record: another boot loader's, not in use (dram_tpr11 0x1a141118, dram_tpr12 0x13141313)"
card 12345678 0 0; is "a sector that is not ours" "$(rec)" "dram record: the sector is not a record (12345678)"
is "a card that does not read" "$(run dram_record "$T/nocard" "$T/dram")" "dram record: the card did not read"

echo "loadertime: $fails failed"
[ "$fails" = 0 ]
