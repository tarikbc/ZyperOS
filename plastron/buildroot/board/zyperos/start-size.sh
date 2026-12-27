#!/bin/sh
# After the image is made (external.mk): whether it ends before the room that
# the fast start keeps its records in (ZyperOS's src/startword.h). One that
# reaches into it starts as well, only never fast, and nobody would see why:
#
#   sh start-size.sh IMAGE STARTWORD_H
set -eu
SIZE=$(wc -c < "${1:?usage: start-size.sh IMAGE STARTWORD_H}")
BLOCK=$(sed -n 's/^#define ROOM_WORD \([0-9]*\).*/\1/p' "${2:?usage: start-size.sh IMAGE STARTWORD_H}")
ROOM=$((${BLOCK:?no ROOM_WORD in $2} * 4096))
LEFT=$(((ROOM - SIZE) / 1048576))
if [ "$SIZE" -gt "$ROOM" ]; then
	echo "start-size: the image is $((SIZE / 1048576)) MB and reaches into the start's room at $((ROOM / 1048576)) MB: make it smaller, or move the room" >&2
	exit 1
fi
echo "start-size: $LEFT MB left before the start's room"
