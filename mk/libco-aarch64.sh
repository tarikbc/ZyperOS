#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# libco's aarch64 co_switch that keeps d8-d15 (and FPCR, FPSR), for every
# core built here that runs its emulation on a libco cothread: ScummVM,
# Mupen64Plus-Next and ParallelN64.
#
# libretro-common's libco/aarch64.c before 52781c4 saved x8-x15 at each
# switch and none of d8-d15, which AAPCS64 makes callee-saved, nor FPCR, so
# every switch handed one side's d8-d15 and rounding mode to the other (the
# patch, mk/patches/libco-aarch64-fpregs.patch, says what that did). Each of
# those cores carries its own copy of libretro-common, so each build puts the
# fixed file over its own copy, through this one script:
#
#   sh mk/libco-aarch64.sh install FILE
#       FILE is a core tree's libco/aarch64.c
#   sh mk/libco-aarch64.sh sides DIR
#       the patch's two files, DIR/before/aarch64.c and DIR/after/aarch64.c
#   sh mk/libco-aarch64.sh old
#       the old files install takes, one a line: sha256, then where from
#   sh mk/libco-aarch64.sh scan FILE...
#       1, and where, if a binary has the old co_switch (mk/payload.sh and
#       tools/release.sh run it over every core)
#
# The patch is libretro-common 52781c4's file over 879c8d5's, as one hunk
# with every line of both, so the file install writes is its side after.
# install takes FILE only when it is one of the old files in OLD (by sha256),
# or already the fixed one: a core whose new pin brings a libco not read
# here stops its build, instead of being changed blind.
#
# Which cores: mk/core-stamp.sh's SHARED names them, and stamps each with the
# patch; make check-libco holds their build scripts to calling install. scan
# is for the cores that are not built here as well: a binary with the old
# co_switch is found by its code, wherever it came from.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PATCH=$ROOT/mk/patches/libco-aarch64-fpregs.patch

# The old libco/aarch64.c files the cores here are built from: the same
# co_switch in each, x8-x15 and no d register
OLD='7b4cfb0a272788005451106e2b005b383070ec2b0eaf6ccb5adef9814206b4c8 libretro-common 879c8d5 (the patch side before; ScummVM 7d2709d backend pin; mupen64plus-libretro-nx f275caf own copy)
2018b53095ddc3c5808257212eef4aad785e8cec9f469b3a404a03b3eb545e9a parallel-n64 334998e own copy (co_create lines in another order)'

die() { echo "libco-aarch64: $*" >&2; exit 1; }

sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

# sides DIR: one hunk from line 1 of each side, so every line of both files is
# in it
sides() {
	mkdir -p "$1/before" "$1/after"
	awk -v b="$1/before/aarch64.c" -v a="$1/after/aarch64.c" '
		/^@@ / { n++; if ($2 !~ /^-1,/ || $3 !~ /^\+1,/) bad = 1; inh = 1; next }
		!inh { next }
		/^ / { s = substr($0, 2); print s > b; print s > a; next }
		/^-/ { print substr($0, 2) > b; next }
		/^\+/ { print substr($0, 2) > a; next }
		/^\\/ { next }
		{ bad = 1 }
		END { exit (n == 1 && !bad) ? 0 : 1 }' "$PATCH" ||
		die "$PATCH is not one whole-file hunk (diff -U 9999): its two files cannot be made from it"
}

cmd=${1:-}
[ $# -gt 0 ] && shift
case $cmd in
sides)
	[ -n "${1:-}" ] || die "sides DIR"
	sides "$1"
	;;
old)
	echo "$OLD"
	;;
install)
	f=${1:-}
	[ -f "$f" ] || die "no $f"
	tmp=$(mktemp -d)
	# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
	on_exit() {
		exit_rc=$?
		rm -rf "$tmp"
		[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
		exit "$exit_rc"
	}
	trap on_exit EXIT
	sides "$tmp"
	got=$(sha "$f")
	if [ "$got" = "$(sha "$tmp/after/aarch64.c")" ]; then
		echo "  libco  $f is libretro-common 52781c4's already"
	elif echo "$OLD" | grep -q "^$got "; then
		cp "$tmp/after/aarch64.c" "$f"
		echo "  libco  aarch64.c: libretro-common 52781c4's, whose co_switch keeps d8-d15"
	else
		echo "libco-aarch64: $f (sha256 $got) is not a libco/aarch64.c read here." >&2
		echo "libco-aarch64:   Read its co_switch. If it saves x8-x15 and no d register, add its" >&2
		echo "libco-aarch64:   sha256 to OLD in mk/libco-aarch64.sh. If it saves d8-d15, the core" >&2
		echo "libco-aarch64:   needs none: take the install out of its build script and the core" >&2
		echo "libco-aarch64:   out of mk/core-stamp.sh's SHARED." >&2
		exit 1
	fi
	;;
scan)
	[ $# -gt 0 ] || die "scan FILE..."
	command -v python3 > /dev/null 2>&1 || die "scan needs python3"
	# The old co_switch_aarch64 as the assembler makes it, by its first and
	# its twelfth instruction: stp x8, x9, [x1] eleven words before
	# stp x16, x30, [x1, #160]. The fixed one has stp d8, d9, [x1] fourteen
	# words before it (FPCR and FPSR between).
	python3 -I - "$@" <<'EOF'
import sys
END = bytes.fromhex('30780aa9')  # stp x16, x30, [x1, #160]
OLD = bytes.fromhex('282400a9')  # stp x8, x9, [x1]
NEW = bytes.fromhex('2824006d')  # stp d8, d9, [x1]
bad = fixed = 0
for path in sys.argv[1:]:
    try:
        data = open(path, 'rb').read()
    except OSError as e:
        print(f"libco-aarch64: {path}: {e.strerror}", file=sys.stderr)
        sys.exit(1)
    i = data.find(END)
    while i >= 0:
        if i % 4 == 0 and i >= 44 and data[i - 44:i - 40] == OLD:
            print(f"libco-aarch64: {path}: libco's old co_switch at 0x{i - 44:x}, "
                  "which loses d8-d15 (mk/libco-aarch64.sh)", file=sys.stderr)
            bad += 1
        elif i % 4 == 0 and i >= 56 and data[i - 56:i - 52] == NEW:
            fixed += 1
        i = data.find(END, i + 1)
if bad:
    sys.exit(1)
print(f"  libco  no old co_switch in {len(sys.argv) - 1} file(s); {fixed} with the one that keeps d8-d15")
EOF
	;;
*)
	echo "usage: sh mk/libco-aarch64.sh install FILE | sides DIR | old | scan FILE..." >&2
	exit 2
	;;
esac
DONE=1
