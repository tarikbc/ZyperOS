#!/bin/sh
# The start's first program (package/zystart) put into the image, as it is
# packed (external.mk), on the handhelds whose config asks for it:
#
#   sh start-first.sh TARGET_DIR SORT HOT_LIST DEVICE_FRAMES
#
# TARGET_DIR is the image's own copy of the root, new at each image, so
# without the package nothing of this is in it. It goes in here and not with
# the package, because the overlays come after the packages, and because its
# list of what a start reads is made from the finished files.
set -eu
TARGET_DIR=${1:?usage: start-first.sh TARGET_DIR SORT HOT_LIST FRAMES}
SORT=${2:?usage: start-first.sh TARGET_DIR SORT HOT_LIST FRAMES}
HOT=${3:?usage: start-first.sh TARGET_DIR SORT HOT_LIST FRAMES}
FRAMES=${4:?usage: start-first.sh TARGET_DIR SORT HOT_LIST FRAMES}
SCRIPTS=$(dirname "$0")/../../../scripts
INITTAB=$TARGET_DIR/etc/inittab
LIB=usr/lib/zyperos

# In /sbin/init's place; it starts busybox's init itself
rm -f "$TARGET_DIR/sbin/init"
cp "$TARGET_DIR/$LIB/zystart" "$TARGET_DIR/sbin/init"
rm -f "$TARGET_DIR/$LIB/zystart"
chmod 0755 "$TARGET_DIR/sbin/init"
python3 -I "$SCRIPTS/start-hot.py" fill "$TARGET_DIR/sbin/init" "$TARGET_DIR" "$HOT"

# The logo at rest, from the splash's own frames
for t in dark: light:-light; do
	python3 -I "$SCRIPTS/start-logo.py" "$FRAMES/frames${t#*:}.bin" "$TARGET_DIR/$LIB/logo-${t%%:*}.pic"
done

# What it has mounted is not mounted again: tmpfs over tmpfs would hide what
# the launcher wrote. A line that is not there as it is here stops the build
once() {
	if [ "$(grep -cxF "::sysinit:$1" "$INITTAB")" != 1 ]; then
		echo "start-first: $INITTAB has no one line \"::sysinit:$1\"" >&2
		exit 1
	fi
	awk -v l="::sysinit:$1" -v n="::sysinit:/bin/sh -c '[ -e /dev/early.mounts ] || $1'" \
		'$0 == l { print n; next } { print }' "$INITTAB" > "$INITTAB.new"
	mv "$INITTAB.new" "$INITTAB"
}
once "/bin/mount -t proc proc /proc"
once "/bin/mount -a"

python3 -I "$SCRIPTS/start-hot.py" files "$TARGET_DIR" "$HOT" > "$SORT.hot"
# Its files first in the squashfs, in the order it reads them; the rest as
# SORT has it. A file has one line, its first
{
	printf '%s\n' sbin/init $LIB/logo-dark.pic $LIB/logo-light.pic
	cat "$SORT.hot"
	printf '%s\n' usr/share/zyperos/card/ZyperOS/menu.ttf usr/share/zyperos/card/ZyperOS/title.ttf
	cut -d' ' -f1 "$SORT"
} | awk '!seen[$0]++ { print $0, 32767 - n++ }' > "$SORT.new"
mv "$SORT.new" "$SORT"
rm -f "$SORT.hot"

# The launcher and System Update ask for this file: here is a first program
# that knows the room behind the image
mkdir -p "$TARGET_DIR/etc/zyperos"
echo "zystart: the room behind the image is this system's (ZyperOS's src/startword.h)" > "$TARGET_DIR/etc/zyperos/start-room"
