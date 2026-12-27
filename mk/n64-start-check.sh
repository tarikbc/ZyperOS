#!/bin/sh
# What a Nintendo 64 core leaves behind each time a game ends:
# tools/n64-start-check.c plays a program of ours that draws in 3D
# (tools/n64-drawtest.py) five times on the built core, opened and closed as
# a resident Diatom does it, against an OpenGL ES that draws nothing. After
# the first two starts none may leave more than 4 KB, or a GL object.
# ParallelN64 without mk/patches/parallel-n64-glide-tables.patch fails it with
# 526 KB a start, without parallel-n64-glide-programs.patch with 16 GL
# objects; Mupen64Plus-Next without its cothread-delete patch with 8 MB.
#
#   sh mk/n64-start-check.sh core.so
#
# mk/build-parallel-n64.sh and mk/build-mupen64plus-next.sh run it on the core
# they build, before installing it. In the build's own arm64 image. A few
# seconds.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=$1
IMAGE=zyperos-flycast2021

[ -f "$SO" ] || { echo "usage: $0 core.so" >&2; exit 2; }
command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: the build scripts of both cores build it" >&2; exit 1; }
W=$(mktemp -d "${TMPDIR:-/tmp}/n64-start.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
python3 "$ROOT/tools/n64-drawtest.py" "$W/draw.z64"
echo "what $(basename "$SO") leaves each time a game that draws ends"
docker run --rm --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE sh -c '
# the joined draws keep the most of a game: judged with them on (the system folder is /tmp)
echo on > /tmp/n64-joined-draws.txt &&
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -rdynamic -I/src/diatom/src -o /w/check /src/tools/n64-start-check.c \
	-Wl,--no-as-needed -lGLESv2 -ldl -lpthread &&
timeout 120 /w/check /w/core.so /w/draw.z64 > /w/out 2>&1; rc=$?
grep -a "^  start\|core+\|alive in\|refused\|no retro_" /w/out; exit $rc'
DONE=1
