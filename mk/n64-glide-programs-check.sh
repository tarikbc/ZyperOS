#!/bin/sh
# What Glide64 in a parallel_n64 source tree leaves in the GL driver when a
# game ends: tools/n64-glide-programs-check.c builds the tree's own
# glitch64_combiner.c against a stand-in GL and plays three games of 20 shader
# programs. The tree without mk/patches/parallel-n64-glide-programs.patch
# fails it: 19 programs and 21 shaders stay after each game.
#
#   sh mk/n64-glide-programs-check.sh SRC     the unpacked, patched source
#
# mk/build-parallel-n64.sh runs it before it builds the core. Compiled and run
# in the build's own arm64 image, with its OpenGL ES headers. A few seconds.
# GL_BATCH_NO_NAMES: with the joined-draws patch the plugin's GL names go to
# its batch, which is in another file; the stand-in counts the GL calls.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:?usage: $0 SRC}
IMAGE=zyperos-flycast2021

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-parallel-n64.sh builds it" >&2; exit 1; }
echo "what Glide64 leaves in the GL driver after a game"
docker run --rm --platform linux/arm64 -v "$SRC:/src:ro" -v "$ROOT/tools:/tools:ro" -w /src $IMAGE sh -c '
gcc -w -O1 -DHAVE_OPENGLES -DHAVE_OPENGLES2 -DDISABLE_3POINT -D__LIBRETRO__ -DGL_BATCH_NO_NAMES -I. \
	-Iglide2gl/src/Glitch64 -Iglide2gl/src/Glide64 -Ilibretro-common/include \
	-Imupen64plus-core/src -Imupen64plus-core/src/api -Ilibretro \
	-o /tmp/check /tools/n64-glide-programs-check.c -lm && /tmp/check'
