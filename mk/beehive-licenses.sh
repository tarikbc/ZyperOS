#!/bin/sh
# Write LICENSES/beehive-notices.txt: the licenses of everything linked into
# the card's beehive binary (mk/build-beehive.sh), each with its own copyright
# notice, as their licenses ask of a binary. mk/payload.sh puts it on the card
# as Licenses/beehive-notices.txt.
#
#   sh mk/beehive-licenses.sh [work dir]
#
# Run it when mk/build-beehive.sh's PIN or IMAGE moves: that script refuses a
# notices file made for another commit. What is linked is read, not listed by
# hand, in the image that builds the binary and from the same source:
# - the crates, from `cargo tree` for the static target (normal dependencies;
#   build scripts and macros are not in the binary), each license from the
#   crate's own files, and under MIT where a crate lets you choose it;
# - the C libraries the crates build (libogg, libvorbis, zstd), from the
#   crates that carry them;
# - Rust's standard library, and the crates its lib folder has, each fetched at
#   the version and checksum of the library's own Cargo.lock (the toolchain's
#   copyright file lists other versions, and leaves some out);
# - musl's, from its release of the version in the image.
# Two repositories keep their license out of the crates they publish, so it is
# fetched at the commit each crate names (.cargo_vcs_info.json).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${1:-/tmp/zyperos-beehive}
var() { sed -n "s/^$1=//p" "$ROOT/mk/build-beehive.sh"; }
REPO=$(var REPO); PIN=$(var PIN); TAR_SHA=$(var TAR_SHA); IMAGE=$(var IMAGE)
MUSL=1.2.6
RUST=1.100.1
RUST_LOCK_SHA=45e36114b9fbeb1a778c470ea4e3a6e31b9ac2029de0d9a7077abac757ec0b29
MUSL_SHA=d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a

command -v docker  >/dev/null || { echo "need docker" >&2; exit 1; }
command -v python3 >/dev/null || { echo "need python3" >&2; exit 1; }
OUT=$WORK/notices
rm -rf "$OUT"
mkdir -p "$OUT/extra"

fetch() {	# url sha256 file (one there already is held to the sha256 too)
	[ -f "$3" ] || curl -sSfL -o "$3" "$1"
	got=$(shasum -a 256 "$3" | cut -d' ' -f1)
	[ "$got" = "$2" ] || { echo "!! $1 sha256 $got, expected $2" >&2; exit 1; }
}
fetch "https://github.com/$REPO/archive/$PIN.tar.gz" "$TAR_SHA" "$WORK/beehive-$PIN.tar.gz"
tar -xzf "$WORK/beehive-$PIN.tar.gz" -C "$OUT"
fetch "https://musl.libc.org/releases/musl-$MUSL.tar.gz" "$MUSL_SHA" "$WORK/musl-$MUSL.tar.gz"
tar -xzOf "$WORK/musl-$MUSL.tar.gz" "musl-$MUSL/COPYRIGHT" > "$OUT/extra/musl"
fetch https://raw.githubusercontent.com/SnowflakePowered/chd-rs/fcab65a097299f077aae1ac2158ac055c6a8815d/LICENSE.md \
	5e43cc088d55f3740675ae6cb74f1fb69c62958ff6c3ac043ae649281785e788 "$OUT/extra/chd"
fetch https://raw.githubusercontent.com/ComunidadAylas/vorbis-rs/6934784e7188e98dd053370c79604c72b201e97a/LICENSE \
	86c9ae504639a2a0e68f46f244a95daa9011b955aa0d02cf70f09c06d10e26e4 "$OUT/extra/vorbis-rs"

fetch "https://raw.githubusercontent.com/rust-lang/rust/$RUST/library/Cargo.lock" "$RUST_LOCK_SHA" "$WORK/rust-library-$RUST.lock"
docker run --rm --platform linux/arm64 -v "$OUT:/out" -v "$OUT/beehive-$PIN:/src" \
	-v "$WORK/cargo:/cargo" -e CARGO_HOME=/cargo -e MUSL="$MUSL" -e RUST="$RUST" -w /src "$IMAGE" sh -c '
set -e
apk list -I 2>/dev/null | grep -q "^musl-$MUSL-" ||
	{ echo "!! the image has another musl than $MUSL" >&2; exit 1; }
cargo fetch -q --locked
cargo tree -q --locked -p beehive -e normal,no-proc-macro \
	--target aarch64-unknown-linux-musl --prefix none -f "{p}|{l}" |
	sed "s/ (\*)//" | sort -u > /out/crates
R=$(rustc --print sysroot)
ls "$R"/lib/rustlib/aarch64-unknown-linux-musl/lib | sed -n "s/^lib\(.*\)-[0-9a-f]*\.rlib$/\1/p" > /out/std
rustc --version > /out/rustc
grep -q "^rustc $RUST " /out/rustc || { echo "!! the image has another Rust than $RUST" >&2; exit 1; }
cp -R /cargo/registry/src/* /out/registry
'
mkdir "$OUT/std-crates"
# a line for each crate from outside in the lock: its name, version, checksum
awk -F'"' '$1=="name = "{n=$2} $1=="version = "{v=$2} $1=="checksum = "{print n, v, $2}' \
	"$WORK/rust-library-$RUST.lock" > "$OUT/std.lock"
while read -r c v sum; do
	grep -qx "$(echo "$c" | tr - _)" "$OUT/std" || continue
	fetch "https://static.crates.io/crates/$c/$c-$v.crate" "$sum" "$WORK/$c-$v.crate"
	tar -xzf "$WORK/$c-$v.crate" -C "$OUT/std-crates"
done < "$OUT/std.lock"
python3 "$ROOT/mk/beehive-licenses.py" "$OUT" "$PIN" "$ROOT/LICENSES/beehive-notices.txt"
