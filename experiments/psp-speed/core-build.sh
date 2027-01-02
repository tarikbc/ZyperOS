#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
FLAGS="-Ofast -fno-tree-slp-vectorize -mno-outline-atomics -mcpu=$CPU"
mkdir -p /tmp/b && cd /tmp/b
extra=
if [ "$label" = reference ]; then extra=-DHTTPS_NOT_AVAILABLE=ON; fi
cmake /src $extra -DCMAKE_BUILD_TYPE=Release -DLIBRETRO=ON -DFORCED_CPU=aarch64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_CXX_FLAGS="$FLAGS" \
	-DUSING_GLES2=ON -DUSING_FBDEV=ON -DUSING_EGL=OFF \
	-DVULKAN=$VK -DUSE_VULKAN_DISPLAY_KHR=$VK -DUSING_X11_VULKAN=OFF -DUSE_WAYLAND_WSI=OFF \
	-DUSE_FFMPEG=ON -DUSE_SYSTEM_FFMPEG=OFF -DBUILD_SHARED_LIBS=OFF \
	-DANDROID=OFF -DWIN32=OFF -DAPPLE=OFF -DUSING_QT_UI=OFF -DUNITTEST=OFF \
	-DSIMULATOR=OFF -DHEADLESS=OFF -DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF \
	> cmake.log 2>&1 || { tail -30 cmake.log >&2; exit 1; }
if [ "$label" != reference ]; then python3 /mk/ppsspp-copy-check.py /tmp/b; fi
make -j4 ppsspp_libretro > /out/"$label".make 2>&1 ||
	{ grep -E -B2 -A6 "error:|Error [0-9]|undefined reference" /out/"$label".make | head -60 >&2; exit 1; }
so=$(find . -name ppsspp_libretro.so | head -1)
cp "$so" /tmp/stripped.so;so=/tmp/stripped.so;strip --strip-unneeded $so
# Vulkan comes from the frontend (its get_instance_proc_addr), so no vk*
# call is left undefined either
Z=" (gl|egl)[A-Z]| (adler32|crc32|deflate|inflate|gz|compress|uncompress|zError|zlibVersion)"
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -Evc "$Z")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -Ev "$Z" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
! readelf -d $so | grep -q "libGL\." || { echo "!! $so links desktop OpenGL" >&2; exit 1; }
! readelf -d $so | grep -q "libvulkan" || { echo "!! $so links the Vulkan loader" >&2; exit 1; }

cp "$so" /out/"$label".so
sha256sum /out/"$label".so
if [ "$label" = stock ]; then
    hash=$(sed -n 's/^SHA_A35=//p' /mk/build-ppsspp.sh)
    echo "$hash  /out/stock.so" | sha256sum -c -
fi
echo BUILD_COMPLETE
