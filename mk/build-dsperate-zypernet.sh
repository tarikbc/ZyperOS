#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the private-radio core independently of dsperate_libretro.so.
# sh mk/build-dsperate-zypernet.sh [--missing] [destination.so]
set -eu
root=$(CDPATH='' cd "$(dirname "$0")/.." && pwd)
probe=$root/tools/zypernet/ds
vendor=${ZYPEROS_VENDOR:-$root/vendor}
image=${ZYPERNET_DS_IMAGE:-zyperos-ubuntu-ci:e1f89d9ab0ee}
SHA=ce7d9d713ef429adea58c7b070069b996402ec29617407345f12ea8e9ff8f97d
missing=
if [ "${1:-}" = --missing ]; then missing=1; shift; fi
out=${1:-"$vendor/cores/dsperate_zypernet_libretro.so"}
checksum() {
    if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}
if [ -n "$missing" ]; then
    if [ -f "$out" ] && [ "$(checksum "$out")" = "$SHA" ]; then exit 0; fi
    echo "build-dsperate-zypernet: $vendor/cores lacks dsperate_zypernet; building it now"
fi
work=$(mktemp -d "${TMPDIR:-/tmp}/ds-radio.XXXXXXXX")
on_exit() {
    exit_rc=$?
    rm -rf "$work"
    [ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
    exit "$exit_rc"
}
trap on_exit EXIT
trap 'exit 1' INT TERM HUP

fetch() {
    curl -fLsS --retry 2 "$1" -o "$work/$2"
    [ "$(checksum "$work/$2")" = "$3" ] || { echo "Wrong checksum for $2" >&2; exit 1; }
}
# Same wrapper, core and PGO inputs as mk/build-dsperate.sh. Its archives
# do not contain one another, so extract each one at the specified pin.
fetch https://codeload.github.com/thwonp/dsperate-lr/tar.gz/27b9d76fb4c900d29f9629806f316527b5da90c2 \
    lr.tgz a40032e5e3bddb3f67fc26f62ceeaf5001b1216e3799e8404a34db393f944593
fetch https://codeload.github.com/beebono/DSperate/tar.gz/ecb27c96a80dd2c4bf31a0316f9eef9354d73e04 \
    ds.tgz 7cf3eefc3acb325629026afccc338f9e7a38b688b229833ff444f1a53d4514d8
mkdir -p "$work/src/DSperate" "$work/tc"
tar -xzf "$work/lr.tgz" -C "$work/src" --strip-components 1
tar -xzf "$work/ds.tgz" -C "$work/src/DSperate" --strip-components 1
(
    cd "$work/src"
    for name in pgo-v341 threads language rtc ext-bg frame-direct bands zip-cache unload-jit hot-cold band-pool; do
        git apply "$root/mk/patches/dsperate-lr-$name.patch"
    done
    git apply "$probe/wrapper.patch"
    cp "$probe/radio.h" "$probe/address.h" src/
    python3 -B "$probe/web/prepare.py" --radio DSperate
)

# Native ARM64 GCC 13.3, including the original profile. The regular
# wrapper's compiler image is amd64-only. Pin the build tools separately.
fetch https://files.pythonhosted.org/packages/42/97/7fdfaed0de840f9812fde45d1d8f5044f435de8bcb5e32d14560a93d4bd5/cmake-3.28.4-py2.py3-none-manylinux2014_aarch64.manylinux_2_17_aarch64.whl \
    cmake.zip 58e8de07e5f1b6dae1b211ce6c7ddfa0aa2fac30676947902c31919c74d765f3
fetch https://files.pythonhosted.org/packages/01/c8/96424839fd127b4492229acf50763ed9940d864ca35d17d151934aef1f6f/ninja-1.11.1.1-py2.py3-none-manylinux2014_aarch64.manylinux_2_17_aarch64.whl \
    ninja.zip 73b93c14046447c7c5cc892433d4fae65d6364bec6685411cb97a8bcf815f93a
fetch https://codeload.github.com/KhronosGroup/Vulkan-Headers/tar.gz/refs/tags/v1.3.275 \
    headers.tgz 7161da645dbd33fd4ea61eec08e0d77389a640010acbf4afc00234f84df9b314
for tool in cmake ninja; do
    python3 -m zipfile -e "$work/$tool.zip" "$work/tc"
    chmod +x "$work/tc/$tool/data/bin/$tool"
done
tar -xzf "$work/headers.tgz" -C "$work/tc" --strip-components 1

if [ "$(docker image inspect --format '{{.Architecture}}' "$image" 2>/dev/null)" != arm64 ]; then
    image=zypernet-ds-builder
    docker build --platform linux/arm64 -q -t "$image" - <<'DOCKER'
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends g++ git && rm -rf /var/lib/apt/lists/*
DOCKER
fi
docker run --rm --platform linux/arm64 --network none --cpus=4 \
    -v "$work/src:/w" -v "$work/tc:/tc:ro" -v "$probe:/checks:ro" \
    -v "$work/tc/include/vulkan:/usr/include/vulkan:ro" -v "$work/tc/include/vk_video:/usr/include/vk_video:ro" \
    -w /w "$image" sh -ec '
    export PATH=/tc/cmake/data/bin:/tc/ninja/data/bin:$PATH
    export CMAKE_BUILD_PARALLEL_LEVEL=4
    test "$(g++ -dumpfullversion)" = 13.3.0
    g++ -O2 -Wall -Wextra -Werror -std=c++17 -I/w/DSperate/src /checks/radio-check.cpp -o /tmp/radio-check
    /tmp/radio-check
    ./build.sh /w/build
    test -f /w/build/dsperate_libretro.so
    ldd -r /w/build/dsperate_libretro.so > /tmp/linked 2>&1
    if grep -E "undefined symbol|not found" /tmp/linked; then exit 1; fi
'
core=$work/src/build/dsperate_libretro.so
got=$(checksum "$core")
[ "$got" = "$SHA" ] || { echo "Wrong dsperate_zypernet SHA-256: $got, expected $SHA" >&2; exit 1; }
ZYPERNET_DS_IMAGE="$image" sh "$probe/check.sh" "$core"
mkdir -p "$(dirname "$out")"
cp "$core" "$out"
echo "Built $out"
DONE=1
