#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Exercise the actual Linux ARM64 adapter in a network-free container.
set -eu
root=$(CDPATH='' cd "$(dirname "$0")/../../.." && pwd)
probe=$root/tools/zypernet/ds
vendor=${ZYPEROS_VENDOR:-$root/vendor}
core=${1:-"$vendor/cores/dsperate_zypernet_libretro.so"}
image=${ZYPERNET_DS_IMAGE:-zyperos-ubuntu-ci:e1f89d9ab0ee}
[ -f "$core" ] || { echo "Missing $core" >&2; exit 1; }
work=$(mktemp -d "${TMPDIR:-/tmp}/ds-radio-test.XXXXXXXX")
on_exit() {
    exit_rc=$?
    rm -rf "$work"
    [ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
    exit "$exit_rc"
}
trap on_exit EXIT
trap 'exit 1' INT TERM HUP
# CMake's libretro target uses this SONAME. Only the candidate goes here.
cp "$core" "$work/dsperate_libretro.so"
cp "$root/diatom/src/libretro.h" "$probe/check.c" "$work/"
python3 "$probe/rom.py" "$work/radio.nds"
python3 "$probe/rom.py" "$work/association.nds" --associate
# Two consoles with no firmware file have the address of the generated one.
# Two with a file each have its own, and so has each of them here.
python3 "$probe/rom.py" "$work/address.nds" --address
mkdir "$work/0009bf112233" "$work/0009bf445566" "$work/001656778899"
for mac in 0009bf445566 001656778899; do
    python3 "$probe/rom.py" "$work/$mac/firmware.bin" --firmware "$mac"
done
docker run --rm --network none --platform linux/arm64 --read-only --tmpfs /tmp:rw,exec,nosuid \
    -v "$work:/probe:ro" -w /tmp "$image" sh -ec '
    gcc -Wall -Wextra -Werror -O2 -std=gnu11 -I/probe /probe/check.c \
        /probe/dsperate_libretro.so -Wl,-rpath,/probe -o check
    timeout 30 ./check /probe/radio.nds interpreter
    timeout 30 ./check /probe/radio.nds jit
    timeout 30 ./check /probe/association.nds interpreter associate
    timeout 30 ./check /probe/association.nds jit associate
    for holds in 0 1; do
        timeout 30 ./check /probe/address.nds jit $holds /probe/0009bf112233 /probe/0009bf112233
        timeout 30 ./check /probe/address.nds jit $holds /probe/0009bf445566 /probe/0009bf445566
        timeout 30 ./check /probe/address.nds jit $holds /probe/0009bf445566 /probe/001656778899
        timeout 30 ./check /probe/address.nds interpreter $holds /probe/0009bf112233 /probe/001656778899
    done
    sha256sum /probe/dsperate_libretro.so
'
DONE=1
