#!/bin/sh
# The Link Cable's cut (src/linknet.h's linknet_cut, SOCK_DESTROY): every
# handheld with the Link Cable has the kernel options it needs, and on a
# Linux computer the cut lets a read go at once (tools/linkcut-check.c).
#
# 1. The kernel of every handheld whose profile has the Link Cable
#    (link_wifi or link_cable), each read from the config it is built from,
#    found from its plastron flavor (tools/kernelcfg.sh): the Pixel 2's
#    linux.config, which the R36S's takes with its fragment, and
#    brick_defconfig and smartpro_defconfig as their patch series leave
#    them: INET_DIAG, INET_TCP_DIAG and INET_DIAG_DESTROY, each "=y" as the
#    last word on it. Without the last the kernel answers the cut with
#    EOPNOTSUPP, and a core waiting on a lost link waits on. A handheld with
#    the Link Cable whose kernel config is not found that way fails.
# 2. On Linux, the stand-in: as root through sudo -n when it may, else in a
#    namespace of its own, else it says it skipped.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
PLASTRON_BOARDS=$B/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

CUT="INET_DIAG INET_TCP_DIAG INET_DIAG_DESTROY"
linked=0
for d in $(kernel_handhelds); do
	p=src/device/${d}_profile.c
	[ -f "$p" ] || { bad "$d (config/handhelds) has no $p"; continue; }
	grep -Eq '^[[:space:]]*\.link_(wifi|cable)[[:space:]]*=[[:space:]]*true' "$p" || continue
	linked=$((linked + 1))
	if ! kernel_configs "$d" "$T"; then
		bad "$p has the Link Cable, and $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # the options and plastron's paths, one a word
	miss=$(kernel_unset $CUT -- $KCFG)
	if [ -z "$miss" ]; then
		ok "$d's kernel ($KWHAT) can cut the Link Cable's socket"
	else
		bad "$d has the Link Cable, and its kernel ($KWHAT) lacks:$miss"
	fi
done
[ "$linked" -gt 0 ] || bad "no profile in config/handhelds has the Link Cable: this check read no kernel"
# The Pixel 2's linux.config is made from its fragment of changes
# (scripts/kernel-config.sh): the option must be there too, or the next
# make kernel-config drops it
grep -q 'CONFIG_INET_DIAG_DESTROY=y' $B/board/px2/linux-px2.config &&
	ok "the Pixel 2's fragment of changes says it (board/px2/linux-px2.config)" ||
	bad "board/px2/linux-px2.config does not say CONFIG_INET_DIAG_DESTROY=y: scripts/kernel-config.sh would drop it"
# The Brick's kernel before the cut came (its patches before 0050) fails here
if f=$(kernel_a133 brick "$T/before" 0050-) && [ -n "$(kernel_unset $CUT -- "$f")" ]; then
	ok "the Brick's kernel before it could cut a socket (its patches before 0050) fails"
else
	bad "the Brick's kernel before its patch 0050 can cut a socket: this check holds the wrong thing"
fi

# The launcher cuts through it, on the core's port
grep -q 'linknet_cut' src/link_screen.c && grep -q 'SOCK_DESTROY' src/linknet.c &&
	ok "the launcher cuts the game's link with SOCK_DESTROY (src/link_screen.c, src/linknet.c)" ||
	bad "src/link_screen.c or src/linknet.c no longer cut with SOCK_DESTROY: this check holds the wrong thing"

# 2. The stand-in, where there is a kernel to ask
mkdir -p build-native
${CC:-cc} -std=gnu11 -Wall -Wextra -O1 -o build-native/linkcut-check tools/linkcut-check.c src/linknet.c -lpthread ||
	{ bad "tools/linkcut-check.c does not build"; echo "linkcut: $fails failed"; exit 1; }
if [ "$(uname -s)" = Linux ] && [ "$(id -u)" != 0 ] && sudo -n true 2>/dev/null; then
	sudo -n ./build-native/linkcut-check || fails=$((fails + 1))
else
	./build-native/linkcut-check || fails=$((fails + 1))
fi

echo "linkcut: $fails failed"
[ "$fails" = 0 ]
