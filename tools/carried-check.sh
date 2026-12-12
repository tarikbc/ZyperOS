#!/bin/sh
# make check-carried: for each handheld with an image of its own
# (config/handhelds), src/profile.c and the profiles built as mk/cross.mk
# builds the device (its PROFILE_SRC and its -DZYPEROS_PROFILE and
# -DZYPEROS_IMAGE_CARRIES, asked of mk/cross.mk itself), with
# tools/carried-check.c, run with the image's id and the ids config/handhelds
# says it carries. So the check holds the device's own link, not a copy of it.
set -u
cd "$(dirname "$0")/.."
CC=${CC:-cc}
T=${TMPDIR:-/tmp}/carried-check.$$
trap 'rm -rf "$T"' EXIT
mkdir -p "$T"
fails=0
for d in $(python3 tools/handhelds.py images); do
	make -s -f mk/cross.mk DEVICE="$d" -pn carried-check-nothing > "$T/$d.mk" 2>/dev/null
	src=$(sed -n 's/^PROFILE_SRC := //p' "$T/$d.mk")
	flags=$(sed -n 's/^CFLAGS := //p' "$T/$d.mk" | tr ' ' '\n' | grep -E '^-DZYPEROS_(PROFILE|IMAGE_CARRIES)=')
	if [ -z "$src" ] || [ -z "$flags" ]; then
		echo "  FAIL $d: mk/cross.mk gives no PROFILE_SRC or no -DZYPEROS_PROFILE"
		fails=$((fails + 1))
		continue
	fi
	# shellcheck disable=SC2086 # the lists are words
	if ! $CC -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -Isrc $flags -o "$T/carried-$d" \
		tools/carried-check.c src/profile.c src/canvas.c $src -lm; then
		echo "  FAIL $d: src/profile.c and its profiles do not build as mk/cross.mk builds them"
		fails=$((fails + 1))
		continue
	fi
	# shellcheck disable=SC2046
	"$T/carried-$d" "$d" $(python3 tools/handhelds.py carried "$d") 2>/dev/null || fails=$((fails + 1))
	# Its log pack's panel line, where its hardware report names a panel of
	# its own (hwf_builtin_panel), for itself and each handheld it carries
	b=$(sed -n 's/^ZYDEV_BACKEND = //p' "config/device/$d.mk")
	if [ -n "$b" ] && grep -q 'hwf_builtin_panel' "src/device/${b}_hw.c" 2>/dev/null; then
		# shellcheck disable=SC2086 # the lists are words
		if ! $CC -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -Isrc $flags -o "$T/hwreport-$d" \
			tools/hwreport-carried-check.c "src/device/${b}_hw.c" src/hwreport.c src/profile.c src/canvas.c $src -lm; then
			echo "  FAIL $d: src/device/${b}_hw.c and the profiles do not build together"
			fails=$((fails + 1))
		else
			# shellcheck disable=SC2046
			"$T/hwreport-$d" "$d" $(python3 tools/handhelds.py carried "$d") || fails=$((fails + 1))
		fi
	fi
done
# The launcher wears it first thing in main(), before the canvas is laid out
# (src/main.c): its first plat_profile_boot() comes before its first
# canvas_init(), and nothing else in src/ picks a profile from the line
boot=$(grep -n 'plat_profile_boot();' src/main.c | head -1 | cut -d: -f1)
canvas=$(grep -n 'canvas_init(' src/main.c | head -1 | cut -d: -f1)
if [ -n "$boot" ] && [ -n "$canvas" ] && [ "$boot" -lt "$canvas" ]; then
	echo "  ok   src/main.c wears the boot's handheld (line $boot) before its first canvas_init (line $canvas)"
else
	echo "  FAIL src/main.c does not call plat_profile_boot() before its first canvas_init()"
	fails=$((fails + 1))
fi
[ "$fails" -eq 0 ] || { echo "check-carried: $fails failed"; exit 1; }
