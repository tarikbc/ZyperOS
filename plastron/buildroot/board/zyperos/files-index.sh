#!/bin/sh
# files-index.sh ZYPEROS_FOLDER   every board's post-build.sh, on the image's
# ZyperOS folder: its index, ZyperOS/.files, one "<sha256> <size> <path>" line
# a file, as it ships (ZyperOS's docs/updates.md).
#
# ZyperOS's mk/payload.sh writes the index when the package is installed, and
# Buildroot then strips the programs and the cores, so it is written here once
# more. Two programs read it on the handheld:
# - System Update downloads the files whose sum the index does not have.
# - Diatom keeps a core open between games when its size is the index's
#   (diatom/src/core.c, core_is_shipped), and closes any other after each game.
#
# `make check-files-index` runs it on a made-up folder.
set -eu
Z=${1:?the ZyperOS folder}
[ -f "$Z/.files" ] || exit 0
NEW=$(mktemp)
( cd "$Z" && find . -type f ! -path ./.files | sed 's|^\./||' | LC_ALL=C sort |
  while IFS= read -r f; do
	printf '%s %s %s\n' "$(sha256sum "$f" | cut -c1-64)" "$(wc -c < "$f" | tr -d ' ')" "$f"
  done ) > "$NEW"
[ -s "$NEW" ] || { echo "files-index: no file in $Z" >&2; exit 1; }
cat "$NEW" > "$Z/.files"
rm -f "$NEW"
echo "files-index: $(wc -l < "$Z/.files" | tr -d ' ') files in ZyperOS/.files"
