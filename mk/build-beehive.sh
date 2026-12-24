#!/bin/sh
# Build beehive, the command-line packer for Beehive packs (.hive), for the
# card: https://github.com/moroboshi69/beehive, its packager/ crate (MIT). It
# makes the .hive files the four Beehive cores play (snes9x_beehive,
# genesis_plus_gx_beehive, mednafen_supergrafx_beehive, yabasanshiro_beehive;
# config/systems.cfg) from an MSU-1 folder, an MSU-MD ROM and its CD image,
# or a Sega CD, PC Engine CD or Saturn disc (.chd, .cue/.bin, .iso), and makes
# .chd files of disc games (PlayStation and Dreamcast too, and PSP discs as
# DVD .chd files) with no chdman. It goes on the card
# as ZyperOS/beehive, run over SSH (docs/guide.md, "Beehive packs"); on a
# computer the same crate builds with cargo.
#
# From a pinned commit, in Rust's official Alpine image pinned by digest, so
# the binary is static (musl): no library of the device's is asked for, and
# every handheld runs the same file. --locked builds the crate versions its
# Cargo.lock names. Checked to be static and an aarch64 executable, then
# against the sha256 here, as mk/build-small-cores.sh pins its cores: a
# changed toolchain or source cannot slip a different binary onto the card.
#
# Usage: mk/build-beehive.sh [work dir]
#        mk/build-beehive.sh --missing [work dir]
# --missing builds it only when the vendor folder lacks it, Docker never
# started otherwise: mk/build-small-cores.sh --missing runs it, so every card
# build gets it with no step of its own. It goes into ZYPEROS_VENDOR when it
# is set, else vendor/ beside this script.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VENDOR=${ZYPEROS_VENDOR:-$ROOT/vendor}
MISSING=
if [ "${1:-}" = --missing ]; then MISSING=1; shift; fi
WORK=${1:-/tmp/zyperos-beehive}

REPO=moroboshi69/beehive
PIN=93281fa59c373d7d7f35f1374ddfedaa4088fc67
TAR_SHA=656866c9d493c37cd2e07c2970488fa73a7d2008477da1797f2df56eddae1880
SHA=1d837e6063b92474b5f2a109585e2dfe23d01ea2b9f06be22febc80ebdc8bdfe
IMAGE=rust:1.100-alpine@sha256:2f8c15e04967a212aa08ed42123f793030e0db65b3d5da840b54cc48ef4bd51b

# The notices of what is linked into it, which go on the card with it
# (mk/payload.sh), are this commit's
grep -q "/beehive at $PIN\$" "$ROOT/LICENSES/beehive-notices.txt" ||
	{ echo "!! LICENSES/beehive-notices.txt is not for beehive $PIN: run mk/beehive-licenses.sh" >&2; exit 1; }

if [ -n "$MISSING" ] && [ -f "$VENDOR/beehive" ]; then exit 0; fi
[ -z "$MISSING" ] || echo "build-beehive: $VENDOR lacks beehive; building it now"

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v curl   >/dev/null || { echo "need curl" >&2; exit 1; }
mkdir -p "$WORK" "$VENDOR"

tar="$WORK/beehive-$PIN.tar.gz"
[ -f "$tar" ] || curl -sSfL -o "$tar" "https://github.com/$REPO/archive/$PIN.tar.gz"
got=$(shasum -a 256 "$tar" | cut -d' ' -f1)
[ "$got" = "$TAR_SHA" ] || { echo "!! beehive source sha256 $got, expected $TAR_SHA" >&2; exit 1; }
rm -rf "$WORK/beehive-$PIN"
tar -xzf "$tar" -C "$WORK"

# The crates' sources go in the work dir too, so a second build fetches
# nothing; the paths in the binary are /src and /cargo whatever the host's
docker run --rm --platform linux/arm64 -v "$WORK/beehive-$PIN:/src" \
	-v "$WORK/cargo:/cargo" -e CARGO_HOME=/cargo -w /src "$IMAGE" sh -c '
set -e
apk add -q --no-cache musl-dev >/dev/null
RUSTFLAGS="--remap-path-prefix=/src=. --remap-path-prefix=/cargo=cargo" \
	cargo build -q --release --locked -p beehive
strip target/release/beehive
! readelf -l target/release/beehive | grep -q INTERP \
  || { echo "!! beehive is not static" >&2; exit 1; }
readelf -h target/release/beehive | grep -q AArch64 \
  || { echo "!! beehive is not an aarch64 executable" >&2; exit 1; }
'
bin="$WORK/beehive-$PIN/target/release/beehive"
got=$(shasum -a 256 "$bin" | cut -d' ' -f1)
if [ "$got" != "$SHA" ]; then
	echo "!! beehive sha256 $got, expected $SHA" >&2
	echo "  The toolchain image or the source changed. Verify it, then" >&2
	echo "  update its sha256 here." >&2
	exit 1
fi
cp "$bin" "$VENDOR/beehive"
echo "  built  beehive ($PIN)"
