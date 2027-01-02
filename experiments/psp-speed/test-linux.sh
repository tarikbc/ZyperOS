#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Use the generated PSP program and the supplied ARM64 libretro builds only.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
trial=$(cd "${1:?trial source tree}" && pwd)
stock=${2:?stock.so}
candidate=${3:?trial.so}
ref=${4:?reference.so}
for so in "$stock" "$candidate" "$ref"; do [[ "$so" = /* && -f "$so" ]]; done
test -f "$trial/front/diatom/src/psp_stretch.h"
guest=()
case ${REWRITE:-0} in
 0) guest=(-UREWRITE) ;;
 1|2) guest=("-DREWRITE=$REWRITE") ;;
 *) echo "REWRITE must be 0, 1 or 2"; exit 2;;
esac
tmp=$(mktemp -d)
cd "$tmp"
echo "Results in $tmp"
"${CLANG:-clang}" --target=mipsel-none-elf -march=mips2 -mabi=32 -msoft-float -mno-abicalls \
 -fno-pic -G0 -ffreestanding -fno-builtin -O1 "${guest[@]}" -c "$here/savetest.c" -o savetest.o
"${LLD:-ld.lld}" -m elf32ltsmip -T "$here/psp.ld" -o bench.elf savetest.o
cc -O2 "$here/oracle.c" -o oracle
./oracle | tee oracle.log
grep -qx 'guest frame 60: f1402000' oracle.log
grep -qx 'guest frame 120: f211a000' oracle.log
cc -O2 -fsanitize=address,undefined -I"$trial/front/diatom/src" "$here/audio-check.c" -lm -o tone
./tone | tee tone.log
docker run --rm --pull=never --read-only --network=none --platform linux/arm64 --cpus=3 \
 --tmpfs /tmp:exec,size=64m --tmpfs /data:size=128m --shm-size=69222400 --ulimit fsize=285245440:285245440 \
 -v "$trial/src/assets:/app/PPSSPP:ro" -v "$trial/src/ext:/headers:ro" \
 -v "$trial/front/diatom/src:/api:ro" -v "$here:/test:ro" -v "$tmp/bench.elf:/app/bench.elf:ro" \
 -v "$stock:/app/stock.so:ro" -v "$candidate:/app/trial.so:ro" -v "$ref:/app/ref.so:ro" \
 -w /tmp zyperos-ubuntu-ci:e1f89d9ab0ee bash -euc '
 export XDG_RUNTIME_DIR=/tmp VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
 gcc -O2 -DHOST -I/api -I/headers -o /tmp/host /test/final-host.c -l:libvulkan.so.1 -ldl -lm -lpthread
 i=0
 for cache in enabled disabled; do
  for spec in stock:B trial:B trial:J trial:T trial:G trial:GJT ref:B ref:B trial:GJT trial:G trial:T trial:J trial:B stock:B; do
   i=$((i+1))
   export HOME=/data/$i XDG_CACHE_HOME=/data/$i/cache
   mkdir -p "$XDG_CACHE_HOME"
   echo "case $cache $spec"
   ZY_PSP_TEST=${spec#*:} timeout 35 /tmp/host /app/${spec%:*}.so /app/bench.elf 120 \
    ppsspp_cpu_core=JIT ppsspp_backend=vulkan "ppsspp_lazy_texture_caching=$cache" \
    ppsspp_frame_rate=60 ppsspp_frameskip=disabled ppsspp_auto_frameskip=disabled \
    ppsspp_software_rendering=disabled ppsspp_internal_resolution=480x272 \
    ppsspp_skip_gpu_readbacks=enabled ppsspp_texture_scaling_level=disabled \
    ppsspp_hardware_tesselation=disabled ppsspp_software_skinning=enabled
  done
 done' >linux.log 2>&1 || { tail -20 linux.log; exit 1; }
python3 -I "$here/verify.py" linux.log "${REWRITE:-0}"
