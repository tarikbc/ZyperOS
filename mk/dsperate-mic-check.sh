#!/bin/sh
# The Microphone hotkey's blow in a built DSperate core:
# tools/dsperate-mic-check.c loads the core as Diatom does, answers
# GET_MICROPHONE_INTERFACE with Diatom's own microphone (diatom/src/mic.c,
# compiled in), and boots a ROM it writes itself, whose ARM7 reads the DS's
# microphone through the touchscreen controller's AUX channel as a game
# does. The core must open the microphone once the game reads it, the game
# must read silence (0x800) with the hotkey let go, a loud and moving blow
# while it is held, and silence again from the next frame after; and the
# core must close it as the game unloads. It says what a held frame costs.
#
#   sh mk/dsperate-mic-check.sh [core.so]    default vendor/cores/dsperate_libretro.so
#
# mk/build-dsperate.sh runs it on each core it builds, before installing it.
# Compiled and run as mk/dsperate-rtc-check.sh is: the build's own image
# (dsperate-lr-cross) compiles, ubuntu:24.04 for arm64 runs. A few seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/dsperate_libretro.so}
IMAGE=dsperate-lr-cross

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-dsperate.sh builds it" >&2; exit 1; }

W=$(mktemp -d "${TMPDIR:-/tmp}/dsperate-mic.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
docker run --rm --platform linux/amd64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE \
	aarch64-linux-gnu-gcc -std=gnu11 -O2 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/dsperate-mic-check.c /src/diatom/src/mic.c -ldl
docker run --rm --platform linux/arm64 -v "$W:/w" ubuntu:24.04 \
	/w/check /w/core.so /w
DONE=1
