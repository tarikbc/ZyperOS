#!/bin/sh
# Build yabasanshiro_beehive_libretro.so, YabaSanshiro Beehive
# (moroboshi69/yabasanshiro-beehive, GPL-2.0-or-later): the Beehive fork of
# the stock core mk/build-yabasanshiro.sh builds (libretro/yabause 39535a6),
# which also plays Beehive packs (.hive) and changes discs from an .m3u. The
# other Beehive cores are built by mk/build-small-cores.sh; this one has its
# own script for the reason the stock YabaSanshiro has: it is built for
# OpenGL ES 3 in mk/flycast2021.Dockerfile, with ZyperOS's four YabaSanshiro
# patches, which apply to it as to 39535a6. Built and checked as
# mk/build-yabasanshiro.sh builds and checks the stock core (that script says
# what each patch is for). The fork's own tests check its pack reader.
#
# Usage: mk/build-yabasanshiro-beehive.sh [work dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:-/tmp/zyperos-yabasanshiro-beehive}
PIN=1431a8035386dc34a2fa9b8e9002d25c60b18f9b   # moroboshi69/yabasanshiro-beehive: libretro/yabause 39535a6, .hive, .m3u, its name
TAR_SHA=f44477a929c5393e8385c1d2c94f8e59587c287d3a25e8ff847c06176f0c1b52
SHA=9cfbb2aa68f173b628fc320eab342288b10654ec75a50e7476791847a8eff6c2

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v curl   >/dev/null || { echo "need curl" >&2; exit 1; }
docker build --platform linux/arm64 -q -f "$ROOT/mk/flycast2021.Dockerfile" -t zyperos-flycast2021 "$ROOT/mk" >/dev/null

mkdir -p "$SRC"
TAR="$SRC/yabasanshiro-beehive-$PIN.tar.gz"
[ -f "$TAR" ] || curl -sSfL -o "$TAR" "https://github.com/moroboshi69/yabasanshiro-beehive/archive/$PIN.tar.gz"
GOT=$(shasum -a 256 "$TAR" | cut -d' ' -f1)
[ "$GOT" = "$TAR_SHA" ] || { echo "!! source sha256 $GOT, expected $TAR_SHA" >&2; exit 1; }
rm -rf "$SRC/yabasanshiro-beehive-$PIN"
tar -xzf "$TAR" -C "$SRC"
# ZyperOS's four YabaSanshiro patches, as mk/build-yabasanshiro.sh applies
# them (it says why each): the unload, fast forward's frame skip, the atlas in
# the CPU's memory, a CHD's files closed. patch, not git apply: git apply in a
# work dir inside a repository skips what is outside its folder and says
# nothing.
patch -d "$SRC/yabasanshiro-beehive-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-unload.patch"
grep -q "first_ctx_reset = 1;" "$SRC/yabasanshiro-beehive-$PIN/yabause/src/libretro/libretro.c" \
  || { echo "!! yabasanshiro-unload.patch did not apply" >&2; exit 1; }
patch -d "$SRC/yabasanshiro-beehive-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-fastforward.patch"
grep -q "ff_was = fastforward;" "$SRC/yabasanshiro-beehive-$PIN/yabause/src/libretro/libretro.c" \
  || { echo "!! yabasanshiro-fastforward.patch did not apply" >&2; exit 1; }
patch -d "$SRC/yabasanshiro-beehive-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-atlas.patch"
grep -q "Fail to grow the atlas" "$SRC/yabasanshiro-beehive-$PIN/yabause/src/ygles.c" \
  || { echo "!! yabasanshiro-atlas.patch did not apply" >&2; exit 1; }
patch -d "$SRC/yabasanshiro-beehive-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-chd-close.patch"
grep -q "CloseCHD();" "$SRC/yabasanshiro-beehive-$PIN/yabause/src/cd-libretro.c" \
  || { echo "!! yabasanshiro-chd-close.patch did not apply" >&2; exit 1; }

# The source goes in read-only and is built in a copy inside the container,
# and only the core comes out, to $SRC/out. Built where it was mounted, the
# sed -i below failed on Docker Desktop's shared folders: sed makes its
# temporary file beside the Makefile, and there that open is refused
# ("couldn't open temporary file ./sedXXXXXX: Permission denied", 2026-11-15)
# although plain writes work. The copy builds the same core, byte for byte.
rm -rf "$SRC/out"
mkdir -p "$SRC/out"
# The CD reader is checked after the build, against the same patched tree:
# mk/yabasanshiro-chd-check.c built with it alone (cd-libretro.c, libchdr and
# the libretro-common files they read with), loading a CHD and putting it
# down three times, as a resident Diatom plays three games; it fails when a
# game leaves a file open. The disc is check-rahash's one-track CD.
docker run --rm --platform linux/arm64 -v "$SRC/yabasanshiro-beehive-$PIN:/src:ro" -v "$SRC/out:/out" \
	-v "$ROOT/mk/yabasanshiro-chd-check.c:/chd-check.c:ro" \
	-v "$ROOT/tools/fixtures/rahash/ps1-cd.chd:/disc.chd:ro" \
	zyperos-flycast2021 bash -c '
set -e
cp -a /src /build
cd /build/yabause/src/libretro
sed -i "s/-O[23]/-Ofast -ffast-math/" Makefile
export CFLAGS="-flto -fipa-pta -mno-outline-atomics"
export CXXFLAGS="$CFLAGS" LDFLAGS="-flto -fipa-pta"
make -j6 platform=arm64_cortex_a53_gles3 > build.log 2>&1 || { tail -30 build.log >&2; exit 1; }
so=yabasanshiro_beehive_libretro.so
strip --strip-unneeded $so
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -vc " e\{0,1\}gl[A-Z]")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -v " e\{0,1\}gl[A-Z]" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
! readelf -d $so | grep -q "libGL\." \
  || { echo "!! $so links desktop OpenGL" >&2; exit 1; }
cp $so /out/
cd /build/yabause/src
L=libretro/libretro-common C=libchdr
F=$C/deps/flac-1.3.3 Z=$C/deps/zlib-1.2.11 M=$C/deps/lzma-19.00
# the pack reader, which cd-libretro.c calls for a .hive, linked in for it
B=beehive ZS=beehive/zstd
HIVE="$B/beehive.c $B/json_min.c $B/hive_disc.c $B/lec.c $B/stb_vorbis_impl.c
  $ZS/common/entropy_common.c $ZS/common/error_private.c $ZS/common/fse_decompress.c
  $ZS/common/zstd_common.c $ZS/common/xxhash.c $ZS/decompress/huf_decompress.c
  $ZS/decompress/zstd_ddict.c $ZS/decompress/zstd_decompress.c $ZS/decompress/zstd_decompress_block.c"
gcc -O1 -std=gnu99 -w -D__LIBRETRO__ -D_7ZIP_ST -DFLAC__HAS_OGG=0 -DFLAC__NO_DLL -DHAVE_STDINT_H=1 \
  -DHAVE_SYS_TIME_H=1 -DHAVE_LROUND -DPACKAGE_VERSION=\"1.3.3\" -DHAVE_C99_VARIADIC_MACROS=1 -DARCH_IS_LINUX=1 \
  -DZSTD_DISABLE_ASM \
  -I. -Ilibretro -I$L/include -I$C/include -I$M/include -I$F/include -I$F/src/include -I$Z -I$B -I$ZS \
  -o /tmp/chd-check /chd-check.c cd-libretro.c junzip.c $HIVE \
  $L/compat/compat_posix_string.c $L/compat/compat_strl.c $L/compat/fopen_utf8.c $L/encodings/encoding_utf.c \
  $L/file/file_path.c $L/compat/compat_strcasestr.c $L/vfs/vfs_implementation.c $L/streams/file_stream.c \
  $L/streams/file_stream_transforms.c \
  $C/src/libchdr_chd.c $C/src/libchdr_bitstream.c $C/src/libchdr_huffman.c $C/src/libchdr_flac.c \
  $C/src/libchdr_cdrom.c $F/src/stream_decoder.c $F/src/format.c $F/src/bitreader.c $F/src/crc.c \
  $F/src/memory.c $F/src/lpc.c $F/src/cpu.c $F/src/md5.c $F/src/fixed.c \
  $M/src/LzmaEnc.c $M/src/LzFind.c $M/src/LzmaDec.c \
  $Z/adler32.c $Z/crc32.c $Z/inffast.c $Z/inflate.c $Z/inftrees.c $Z/zutil.c -lm
/tmp/chd-check /disc.chd || { echo "!! a CHD game leaves its files open" >&2; exit 1; }
'
SO="$SRC/out/yabasanshiro_beehive_libretro.so"
GOT=$(shasum -a 256 "$SO" | cut -d' ' -f1)
if [ "$GOT" != "$SHA" ]; then
	echo "!! yabasanshiro_beehive sha256 $GOT, expected $SHA" >&2
	echo "  The toolchain image or the source changed. Verify the core, then" >&2
	echo "  update SHA here." >&2
	exit 1
fi
mkdir -p "$ROOT/vendor/cores"
cp "$SO" "$ROOT/vendor/cores/yabasanshiro_beehive_libretro.so"
echo "  built  yabasanshiro_beehive ($PIN)"
echo "  sha256 $GOT"
# Which patch is in it, for mk/payload.sh to hold it to (mk/core-stamp.sh)
sh "$ROOT/mk/core-stamp.sh" write yabasanshiro_beehive
