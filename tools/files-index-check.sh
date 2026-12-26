#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-files-index: plastron's board/zyperos/files-index.sh on a made-up
# ZyperOS folder whose files changed after the first index was written, as the
# image build's strip changes them; and that each post-build.sh a defconfig
# names writes the index, as the last thing it does to the folder.
set -u
P=plastron/buildroot
S=$P/board/zyperos/files-index.sh
D=build-native/files-index
Z=$D/ZyperOS
fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }

rm -rf "$D"
mkdir -p "$Z/cores" "$Z/res/a folder" || exit 1
printf 'a core with its comment' > "$Z/cores/x_libretro.so"
printf 'words' > "$Z/res/a folder/a file.txt"
printf '1.1.2\n' > "$Z/VERSION"
line() { printf '%s %s %s\n' "$(sha256sum "$Z/$1" | cut -c1-64)" "$(wc -c < "$Z/$1" | tr -d ' ')" "$1"; }
want() { line VERSION; line cores/x_libretro.so; line "res/a folder/a file.txt"; }

want > "$D/first" && cp "$D/first" "$Z/.files"
printf 'a core' > "$Z/cores/x_libretro.so"
want | cmp -s - "$Z/.files" && fail "the stripped core did not make the first index wrong"
sh "$S" "$Z" > "$D/out" || fail "files-index.sh ended with $?"
want | cmp -s - "$Z/.files" || { fail "the index is not the folder's:"; want | diff - "$Z/.files"; }

# No index: a ZyperOS from before System Update, and none is made up
mkdir "$D/old" && : > "$D/old/zyperos.elf"
sh "$S" "$D/old" || fail "a folder with no index ended with $?"
[ ! -e "$D/old/.files" ] || fail "an index was made up"

scripts=$(sed -n 's/^BR2_ROOTFS_POST_BUILD_SCRIPT="\$(BR2_EXTERNAL_PX2_PATH)\/\([^" ]*\).*/\1/p' $P/configs/*_defconfig | sort -u)
[ -n "$scripts" ] || fail "no defconfig names a post-build.sh"
for f in $scripts; do
	[ "$(grep -v '^$' "$P/$f" | tail -n 1)" = 'sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/files-index.sh" "$SEED_CARD/ZyperOS"' ] ||
		fail "$f does not end with files-index.sh"
done
[ $fails = 0 ] || { echo "check-files-index: $fails failed"; exit 1; }
echo "check-files-index: the index is the folder as it ships ($(echo $scripts))"
