#!/bin/sh
# Makes game.7z, the .7z convert.rs's tests repack and unpack: a made-up
# cartridge (Game.z64, 300 KB of a counting pattern, no real game) and a
# readme beside it, packed by 7-Zip with its defaults (LZMA2), as a ROM set
# is. Needs 7zz (7-Zip) and python3; run from this folder.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
python3 -c "import sys; sys.stdout.buffer.write(bytes((i * 31 + (i >> 9)) & 255 for i in range(300 * 1024)))" > "$T/Game.z64"
printf 'A made-up game for the tests.\n' > "$T/readme.txt"
rm -f game.7z
(cd "$T" && 7zz a -bd -mtm=off -mtc=off -mta=off game.7z Game.z64 readme.txt >/dev/null)
mv "$T/game.7z" game.7z
rm -r "$T"
