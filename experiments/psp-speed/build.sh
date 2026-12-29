#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
work=$(cd "${1:?prepared directory}" && pwd)
mode=$(cat "$work/mode")
case "$mode" in trial|stock|reference|sort-pairs|vk-resume|paired) ;; *) exit 2;; esac
mkdir "$work/out"
docker run --rm --read-only --pull=never --network none --platform linux/arm64 --cpus=4 \
 --tmpfs /tmp:rw,exec,size=6g -v "$work/src:/src:ro" -v "$root/mk:/mk:ro" \
 -v "$here/core-build.sh:/inside.sh:ro" -v "$work/out:/out" -e SOURCE_DATE_EPOCH=1778934711 \
 -e CPU=cortex-a35 -e VK=ON -e label="$mode" -e HOME=/tmp zyperos-cmake-cores bash /inside.sh
