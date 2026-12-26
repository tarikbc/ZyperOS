#!/bin/sh
# make check-gone-links: a network that is gone leaves no name server behind
# (plastron's /usr/share/udhcpc/default.script.d/gone-links), on a stand-in
# resolv.conf and /sys/class/net, with the lines Buildroot's default.script
# writes. Runs with the computer's sh; the devices' is busybox 1.37's ash.
set -u
HOOK=$PWD/plastron/buildroot/board/px2/rootfs-overlay/usr/share/udhcpc/default.script.d/gone-links
T=$(mktemp -d "${TMPDIR:-/tmp}/gone-links-check.XXXXXX")
trap 'rm -rf "$T"' EXIT
fails=0
mkdir "$T/net"
# is NAME WANT: resolv.conf after the hook, its lines joined by |
is() {
	RESOLV_CONF=$T/resolv.conf NET_DIR=$T/net CONF_DIR=$T/conf sh "$HOOK" bound
	got=$(tr '\n' '|' < "$T/resolv.conf")
	if [ "$got" = "$2" ]; then echo "  ok   $1"
	else echo "  FAIL $1: '$got', not '$2'"; fails=$((fails + 1)); fi
}

touch "$T/net/phone0" "$T/net/lo"
printf 'nameserver 10.105.72.88 # phone0\n' > "$T/resolv.conf"
is "the phone's own lease stays" "nameserver 10.105.72.88 # phone0|"

# the phone unplugged (its client ended, no deconfig), then Wi-Fi's lease
rm "$T/net/phone0"
touch "$T/net/wlan0"
printf 'search lan # wlan0\nnameserver 192.168.1.1 # wlan0\nnameserver 1.1.1.1 # wlan0\n' >> "$T/resolv.conf"
is "the phone's line goes when Wi-Fi joins after it" \
	"search lan # wlan0|nameserver 192.168.1.1 # wlan0|nameserver 1.1.1.1 # wlan0|"

printf 'search casa # phone0\nnameserver 10.0.0.1 # phone0\nnameserver 192.168.1.1 # wlan0\n' > "$T/resolv.conf"
touch "$T/net/phone0"
is "both there: nothing goes, the order kept" \
	"search casa # phone0|nameserver 10.0.0.1 # phone0|nameserver 192.168.1.1 # wlan0|"

# the phone shares no more and keeps its interface: only the link is down
rm "$T/net/phone0"; mkdir -p "$T/net/phone0" "$T/conf/phone0" "$T/conf/wlan0"
echo 1 > "$T/conf/phone0/ignore_routes_with_linkdown"
echo 1 > "$T/net/phone0/carrier"
is "a phone with its link up stays" \
	"search casa # phone0|nameserver 10.0.0.1 # phone0|nameserver 192.168.1.1 # wlan0|"
echo 0 > "$T/net/phone0/carrier"
is "its link down: its lines go, as the kernel takes no route over it" "nameserver 192.168.1.1 # wlan0|"
echo 0 > "$T/conf/wlan0/ignore_routes_with_linkdown"
rm "$T/net/wlan0"; mkdir "$T/net/wlan0"; echo 0 > "$T/net/wlan0/carrier"
is "Wi-Fi between two access points: its lines stay" "nameserver 192.168.1.1 # wlan0|"
rm "$T/net/phone0/carrier"; rmdir "$T/net/phone0"; touch "$T/net/phone0"

printf '# from the player\nnameserver 9.9.9.9\noptions timeout:1\nnameserver 10.0.0.1 # phone0' > "$T/resolv.conf"
rm "$T/net/phone0"
is "a line with no interface stays, a last line with no newline read" \
	"# from the player|nameserver 9.9.9.9|options timeout:1|"

# the devices' is a link into /run: written through, never replaced
mv "$T/resolv.conf" "$T/run.conf"
ln -s run.conf "$T/resolv.conf"
printf 'nameserver 10.0.0.1 # phone0\nnameserver 192.168.1.1 # wlan0\n' > "$T/run.conf"
is "written through the link" "nameserver 192.168.1.1 # wlan0|"
[ -L "$T/resolv.conf" ] && echo "  ok   the link is still one" || { echo "  FAIL the link was replaced"; fails=$((fails + 1)); }

: > "$T/run.conf"
is "an empty file stays empty" ""
[ -x "$HOOK" ] || { echo "  FAIL the hook can't be run: default.script passes it over"; fails=$((fails + 1)); }
grep -q 'default.script.d/gone-links' plastron/buildroot/board/brick/post-build.sh ||
	{ echo "  FAIL the TrimUI ones' images don't get it (board/brick/post-build.sh)"; fails=$((fails + 1)); }

[ $fails = 0 ] || { echo "gone-links-check: $fails failed"; exit 1; }
echo "gone-links-check: all passed"
