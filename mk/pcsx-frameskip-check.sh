#!/bin/sh
# The PlayStation's frameskip on "auto", in a PCSX ReARMed core:
# tools/pcsx-frameskip-check.c boots a program it writes itself, which draws
# at every vblank, and counts the frames that bring a picture. With no frame
# marked to skip (1x) "auto" must bring as many as "disabled"; with three in
# four marked (fast forward), a quarter as many.
# mk/patches/pcsx_rearmed-frameskip-auto.patch is what makes the first hold;
# the buildbot core fails it.
#
#   sh mk/pcsx-frameskip-check.sh [core.so]
#
# core.so is vendor/cores/pcsx_rearmed_libretro.so unless given.
#
# mk/build-pcsx-rearmed.sh runs it on the core it builds, before installing
# it. Compiled and run in the image that builds the core
# (mk/pcsx-rearmed.Dockerfile, linux/arm64). A few seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/pcsx_rearmed_libretro.so}
IMAGE=zyperos-pcsx-rearmed

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	docker build --platform linux/arm64 -q -f "$ROOT/mk/pcsx-rearmed.Dockerfile" -t $IMAGE "$ROOT/mk" >/dev/null

W=$(mktemp -d "${TMPDIR:-/tmp}/pcsx-frameskip.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
docker run --rm --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE sh -c '
gcc-12 -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/pcsx-frameskip-check.c -ldl &&
/w/check /w/core.so /w'
DONE=1
