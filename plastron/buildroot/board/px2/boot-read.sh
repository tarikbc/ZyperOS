#!/bin/sh
# The Pixel 2's start reads its files ahead (external.mk): what the boot
# reads, in the squashfs's order (board/zyperos/boot-sort.sh's list), goes
# into the image as /etc/boot-read.txt, and a line right after the splash's
# in /etc/inittab reads every one of them once, in the background, in the
# idle IO class:
#
#   sh boot-read.sh TARGET_DIR SORT
#
# The card is all but idle for the start's first 0.17 s (until the games
# partition's mount), and from then on the start waits on it: about 33 MB
# come off it from launch.sh to the launcher's first frame, Mesa's driver
# 20 MB of that. Read ahead from the first moment, the files are in memory
# when the launcher maps them. The idle class (the kernel's mq-deadline
# serves it after every other read) keeps it out of the way of what the
# start reads itself: read at the same class, it made the card's mount 21 ms
# later, launch.sh 33 ms and the launcher's databases 64 ms, for the same
# gain at the first frame.
# Measured on my Pixel 2 (1.1.1-rc.10, 5 restarts each, against the same
# day's image without any of it): with this, the generated sort list and
# SQLite without readline (external.mk), the launcher's "boot: first frame"
# came 1.366 s after init (median), against 1.439 s.
#
# The R36S's start is not measured with it, so its image does not read ahead.
set -eu
TARGET_DIR=${1:?usage: boot-read.sh TARGET_DIR SORT}
SORT=${2:?usage: boot-read.sh TARGET_DIR SORT}
LIST=etc/boot-read.txt
SPLASH='::sysinit:/etc/init.d/splash start'
READ="::sysinit:/bin/sh -c 'cd / && ionice -c 3 xargs cat < /$LIST > /dev/null 2>&1 &'"
INITTAB=$TARGET_DIR/etc/inittab

if ! grep -qxF "$SPLASH" "$INITTAB"; then
	echo "boot-read: $INITTAB has no \"$SPLASH\" line to read after" >&2
	exit 1
fi
cut -d' ' -f1 "$SORT" > "$TARGET_DIR/$LIST"
# The list itself with what it names, at the image's front
echo "$LIST 32767" >> "$SORT"
awk -v s="$SPLASH" -v r="$READ" '{ print } $0 == s { print r }' "$INITTAB" > "$INITTAB.new"
mv "$INITTAB.new" "$INITTAB"
