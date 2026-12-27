#!/bin/sh
# What a core leaves on the heap each time it is opened and closed again:
# tools/core-init-leak-check.c opens it, initializes it, puts it down and
# closes it eight times, as Diatom does between two games of a core that runs
# one game per load. Mupen64Plus-Next built before
# mk/patches/mupen64plus-next-cothread-delete.patch fails it: 8 MiB a round,
# its cothread's stack.
#
#   sh mk/core-init-leak-check.sh core.so
#
# mk/build-mupen64plus-next.sh runs it on the core it builds, before
# installing it. Compiled and run in the build's own arm64 image, which has
# the OpenGL ES library the core names. A few seconds.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=$1
IMAGE=zyperos-flycast2021

[ -f "$SO" ] || { echo "usage: $0 core.so" >&2; exit 2; }
command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-mupen64plus-next.sh builds it" >&2; exit 1; }
W=$(mktemp -d "${TMPDIR:-/tmp}/core-init-leak.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
echo "what $(basename "$SO") leaves each time it is opened and closed"
docker run --rm --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE bash -c '
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src -o /w/check /src/tools/core-init-leak-check.c -ldl &&
/w/check /w/core.so'
DONE=1
