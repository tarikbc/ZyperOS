#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-full-card: a card with no room for the image's newer ZyperOS
# keeps its own and starts it (plastron's package/zyperos/zyperos.init). It
# used to lose launch.sh to a copy that then found the card full, and stayed
# on the boot animation at every start after.
#
# The init as it ships, its paths moved to a scratch folder, with a card of a
# set size: df says what is left of it, and a cp that goes past the end leaves
# its file cut short and fails, as on a full card. update/apply.sh is the real
# one. Each version's launch.sh writes down that it started, and with which
# launcher.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
INIT=$ROOT/plastron/buildroot/package/zyperos/zyperos.init
D=$ROOT/build-native/full-card
CARD=$D/card
SEED=$D/seed
fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }

rm -rf "$D"
mkdir -p "$D/bin" "$D/tmp" "$D/lib" "$D/gone" || exit 1
cp "$ROOT/update/apply.sh" "$D/lib/update-apply.sh"
printf 'device pixel2\nversion 1.1.3\n' > "$D/system"
echo "/dev/data $CARD exfat rw 0 0" > "$D/mounts"
export ZYPEROS_UPDATE_SYSTEM="$D/system" ZYPEROS_UPDATE_CMDLINE=/dev/null ZYPEROS_MOUNTS="$D/mounts"
export FULL_CARD="$CARD" FULL_SIZE="$D/size" FULL_SAYS="$D/says" REAL_PATH="$PATH"

# The card's end: $D/size in KB; $D/says, when there, is what df says is free
cat > "$D/bin/df" <<'S'
#!/bin/sh
if [ -s "$FULL_SAYS" ]; then read -r free < "$FULL_SAYS"; else
	read -r size < "$FULL_SIZE"
	set -- $(PATH=$REAL_PATH du -sk "$FULL_CARD")
	free=$((size - $1))
	[ $free -ge 0 ] || free=0
fi
echo "Filesystem 1K-blocks Used Available Use% Mounted on"
echo "card 1 1 $free 1% $FULL_CARD"
S
cat > "$D/bin/cp" <<'S'
#!/bin/sh
PATH=$REAL_PATH
cp "$@" || exit 1
for to; do :; done
case $to in "$FULL_CARD"*) ;; *) exit 0 ;; esac
read -r size < "$FULL_SIZE"
set -- $(du -sk "$FULL_CARD")
[ "$1" -gt "$size" ] || exit 0
echo "cp: $to: No space left on device" >&2
[ -f "$to" ] && : > "$to"
exit 1
S
# The scratch card is no card: a sync here would wait for the computer's disk
printf '#!/bin/sh\n' > "$D/bin/sync"
chmod +x "$D/bin/df" "$D/bin/cp" "$D/bin/sync"

eval "$(sed -n '/^version_of()/,/^}/p' "$INIT")"
version() { # DIR VERSION KB-OF-ITS-LAUNCHER KB-OF-A-CORE
	mkdir -p "$1/cores" "$1/res/two words"
	echo "$2" > "$1/VERSION"
	echo "device $2" > "$1/device.sh"
	echo "systems $2" > "$1/systems.cfg"
	echo "text $2" > "$1/res/two words/a b.txt"
	{ echo "launcher $2"; dd if=/dev/zero bs=1024 count="$3" 2> /dev/null; } > "$1/zyperos.elf"
	{ echo "core $2"; dd if=/dev/zero bs=1024 count="$4" 2> /dev/null; } > "$1/cores/a.so"
	printf 'echo "launch %s, $(head -1 "%s/ZyperOS/zyperos.elf"), $(cat "%s/ZyperOS/systems.cfg")" >> "%s/ran"\n' \
		"$2" "$CARD" "$CARD" "$D" > "$1/launch.sh"
}
version "$SEED/ZyperOS" 1.1.3 700 1200
mkdir -p "$SEED/Licenses" "$SEED/Roms/GB"
echo notice > "$SEED/Licenses/A notice.txt"
version_of "$SEED/ZyperOS/VERSION" || exit 1
# /tmp first: the scratch folder may be in it
sed -e "s|/tmp/|$D/tmp/|g" -e "s|^CARD=.*|CARD=$CARD|" -e "s|^SEED=.*|SEED=$SEED|" -e "s|^SEED_V=.*|SEED_V=$v|" \
	-e "s|/usr/lib/zyperos/|$D/lib/|g" -e "s|/dev/kmsg|$D/kmsg|g" \
	-e "s|/usr/sbin/|$D/none/|g" -e "s|/etc/default/|$D/none/|g" -e "s|/run/|$D/tmp/|g" \
	"$INIT" > "$D/init"

# What a case or a start leaves is put away, and removed once, at the end:
# with a removal for each of them, a computer whose rm asks somebody first
# took two minutes for this check
gone=0
away() {
	[ -e "$1" ] || return 0
	gone=$((gone + 1))
	mv "$1" "$D/gone/$gone"
}
# card VERSION: a card with that version and a game, at its full size
card() {
	away "$CARD"; : > "$D/says"
	mkdir -p "$CARD/Roms/GB"
	echo "a game" > "$CARD/Roms/GB/game.gb"
	version "$CARD/ZyperOS" "$1" 600 1000
}
size() { # KB left free
	set -- "$1" $(du -sk "$CARD")
	echo $(($2 + $1)) > "$D/size"
}
start() {
	: > "$D/ran"; : > "$D/kmsg"
	away "$D/tmp"; mkdir -p "$D/tmp"
	PATH="$D/bin:$PATH" sh "$D/init" start 2> "$D/err"
	for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$D/ran" ] && break; sleep 0.1; done
	ran=$(cat "$D/ran")
}
sums() { (cd "$CARD/$1" && find . -type f ! -name '.*' -exec cksum {} + | sort -k 3); }
# Each case said as it ends: these are many starts, and on a busy computer a
# check that writes nothing looks like one that hangs (tools/check-run.py)
started() { # WHAT VERSION
	[ "$ran" = "launch $2, launcher $2, systems $2" ] || fail "$1: starts $2, not '$ran'"
	[ "$(cat "$CARD/Roms/GB/game.gb")" = "a game" ] || fail "$1: the player's game changed"
	echo "  $1: ${ran:-nothing started}"
}
told() { [ -s "$D/tmp/zyperos-no-room" ]; }
as_image() {
	diff -r "$SEED/ZyperOS" "$CARD/ZyperOS" | grep -v '^Only in .*card/ZyperOS: \.' > "$D/diff"
	[ ! -s "$D/diff" ] || fail "$1: the card's ZyperOS is the image's: $(head -3 "$D/diff")"
}

for free in 0 100 1500; do
	card 1.1.2; size $free; was=$(sums ZyperOS)
	for n in first second; do
		what="a newer image, $free KB free, $n start"
		start; started "$what" 1.1.2
		[ "$(sums ZyperOS)" = "$was" ] || fail "$what: the card's ZyperOS changed"
		[ ! -e "$CARD/ZyperOS.next" ] || fail "$what: ZyperOS.next left"
		told || fail "$what: the launcher is not told"
	done
done
[ "$(cut -d' ' -f1 "$D/tmp/zyperos-no-room" 2> /dev/null)" = 1.1.3 ] || fail "the launcher is told the version"
size 20000; start; started "then room is made" 1.1.3
told && fail "then room is made: the launcher is still told"

card 1.1.2; size 5700; start
started "room for its files, not for a second folder" 1.1.3
as_image "room for its files, not for a second folder"
[ -f "$CARD/Licenses/A notice.txt" ] || fail "the other folders came along"
[ ! -e "$CARD/ZyperOS.prev" ] || fail "that was no second folder"

card 1.1.2; size 20000; start
started "room for a second folder" 1.1.3
[ "$(cat "$CARD/ZyperOS.prev/VERSION" 2> /dev/null)" = 1.1.2 ] || fail "room for a second folder: 1.1.2 kept for Roll Back"

[ "$(cat "$CARD/ZyperOS/.system" 2> /dev/null)" = 1.1.3 ] || fail "room for a second folder: the folder says which system it came with"

# A start on the other slot for one time (U-Boot's zyperos.once=1): the player
# went back to 1.1.2, whose slot the card did not read now. The newer image
# starts the card's folder and copies nothing; as the slot that starts from
# now on, it does
echo "root=/dev/mmcblk0p4 zyperos.slot=b zyperos.trial=0 zyperos.once=1" > "$D/cmdline"
card 1.1.2; size 20000; was=$(sums ZyperOS)
ZYPEROS_UPDATE_CMDLINE=$D/cmdline; start
started "a newer image, for this start only" 1.1.2
[ "$(sums ZyperOS)" = "$was" ] || fail "a newer image, for this start only: the card's ZyperOS changed"
[ ! -e "$CARD/ZyperOS.next" ] && [ ! -e "$CARD/ZyperOS.prev" ] || fail "a newer image, for this start only: a folder was made"
echo "root=/dev/mmcblk0p4 zyperos.slot=b zyperos.trial=0 zyperos.once=10" > "$D/cmdline"; start
started "a word that only looks like it" 1.1.3
rm -f "$CARD/ZyperOS/launch.sh" "$CARD/ZyperOS/zyperos.elf"
echo "root=/dev/mmcblk0p4 zyperos.slot=b zyperos.once=1 zytheme=-" > "$D/cmdline"; start
started "for this start only, the card's launcher gone: its files again" 1.1.3
ZYPEROS_UPDATE_CMDLINE=/dev/null

# The other slot's 1.2.0 was kept and given up later, and this image starts
# from now on: the card's folder needs that system. The one before it goes back
# in, and with none that runs here, the image's own does.
card 1.2.0; size 20000; echo 1.2.0 > "$CARD/ZyperOS/MIN-SYSTEM"
version "$CARD/ZyperOS.prev" 1.1.4 600 1000; echo 1.1.3 > "$CARD/ZyperOS.prev/MIN-SYSTEM"
start; started "a folder that needs a newer system, one before it" 1.1.4
[ "$(cat "$CARD/ZyperOS.prev/VERSION" 2> /dev/null)" = 1.2.0 ] || fail "a folder that needs a newer system, one before it: it is not kept"
start; started "...and the start after it" 1.1.4
card 1.2.1; size 20000; echo 1.2.0 > "$CARD/ZyperOS/MIN-SYSTEM"
version "$CARD/ZyperOS.prev" 1.2.0 600 1000; echo 1.2.0 > "$CARD/ZyperOS.prev/MIN-SYSTEM"
start; started "a folder that needs a newer system, and so does the one before it" 1.1.3
start; started "...and the start after it, too" 1.1.3
card 1.2.1; size 20000; echo 1.2.0 > "$CARD/ZyperOS/MIN-SYSTEM"
start; started "a folder that needs a newer system, and no other" 1.1.3
card 1.2.1; size 20000; echo 1.1.2 > "$CARD/ZyperOS/MIN-SYSTEM"; was=$(sums ZyperOS)
start; started "a newer folder that runs here" 1.2.1
[ "$(sums ZyperOS)" = "$was" ] || fail "a newer folder that runs here: it changed"
echo "root=/dev/mmcblk0p4 zyperos.slot=b zyperos.trial=0 zyperos.once=1" > "$D/cmdline"; ZYPEROS_UPDATE_CMDLINE=$D/cmdline
card 1.2.1; size 20000; echo 1.2.0 > "$CARD/ZyperOS/MIN-SYSTEM"
start; started "a folder that needs a newer system, for this start only" 1.2.1
ZYPEROS_UPDATE_CMDLINE=/dev/null

# The card full after all, half way: whatever is on it, launch.sh is, and the
# next start does the rest
card 1.1.2; size 900; echo 5700 > "$D/says"; start
[ -f "$CARD/ZyperOS/launch.sh" ] || fail "a copy that failed half way: launch.sh is gone"
[ "$(cat "$CARD/ZyperOS/VERSION")" = 1.1.2 ] || fail "a copy that failed half way: VERSION says it is done"
[ -s "$CARD/ZyperOS/zyperos.elf" ] && [ -s "$CARD/ZyperOS/cores/a.so" ] || fail "a copy that failed half way: a file was cut short"
: > "$D/says"; size 5700; start
started "the start after it" 1.1.3; as_image "the start after it"

# The power cut while a file was being written: its half is not in the way of
# the next start, nor kept in what Roll Back goes to
card 1.1.2; size 5700
dd if=/dev/zero of="$CARD/ZyperOS/.seed-new" bs=1024 count=4000 2> /dev/null; start
started "the start after a power cut" 1.1.3; as_image "the start after a power cut"
card 1.1.2; size 20000; echo half > "$CARD/ZyperOS/.seed-new"; start
[ ! -e "$CARD/ZyperOS.prev/.seed-new" ] || fail "half a file went into the version kept for Roll Back"

for f in systems.cfg zyperos.elf; do
	card 1.1.2; away "$CARD/ZyperOS"; cp -R "$SEED/ZyperOS" "$CARD/ZyperOS"
	rm "$CARD/ZyperOS/$f"; size 800; start
	started "$f missing, room for it" 1.1.3; as_image "$f missing, room for it"
done
version "$CARD/ZyperOS.prev" 1.1.2 600 1000; rm "$CARD/ZyperOS/zyperos.elf"; size 0; start
started "zyperos.elf missing, no room but for the version before" 1.1.3
away "$CARD/ZyperOS.prev"; rm "$CARD/ZyperOS/zyperos.elf"; size 0; was=$(sums ZyperOS); start
[ -z "$ran" ] || fail "zyperos.elf missing, no room at all: started '$ran'"
[ "$(sums ZyperOS)" = "$was" ] || fail "zyperos.elf missing, no room at all: the card's ZyperOS changed"
size 800; start; started "and once there is room" 1.1.3

away "$CARD"; mkdir -p "$CARD"; size 20000; start
[ "$ran" = "launch 1.1.3, launcher 1.1.3, systems 1.1.3" ] || fail "a new card: '$ran'"
start; [ "$ran" = "launch 1.1.3, launcher 1.1.3, systems 1.1.3" ] || fail "a new card, its second start: '$ran'"
echo "  a new card, both starts: ${ran:-nothing started}"

rm -rf "$D/gone"
[ $fails = 0 ] || { echo "check-full-card: $fails failed"; exit 1; }
echo "ok: a card with no room for the image's ZyperOS keeps its own and starts it, and one with room gets the image's"
