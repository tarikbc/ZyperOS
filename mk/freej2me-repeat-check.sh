#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A built FreeJ2ME-Plus, its core and its Java app, run as Diatom runs them,
# held to how a held key repeats (tools/freej2me-repeat-check.c): a d-pad
# tap reaches the game as one press and one release with no repeat, and a
# held key repeats as upstream's c29f40f has it, 350 ms after the press and
# then about every 33 ms (mk/patches/freej2me-plus-key-repeat.patch). The
# game is KeyProbe (tools/freej2me-repeat-check/KeyProbe.java), compiled
# here against the app's own classes.
#
#   sh mk/freej2me-repeat-check.sh [core.so] [app.jar] [runtime.tar.gz]
#
# By default the ones in vendor/ (vendor/cores/freej2me_plus_libretro.so,
# vendor/freej2me/). mk/build-freej2me.sh runs it on the ones it builds,
# before it installs them. KeyProbe is compiled with the JDK that script
# builds with, the same file by its sha256 (from $WORK, /tmp/zyperos-j2me by
# default, or downloaded there). Run in the image that builds the core
# (mk/flycast2021.Dockerfile, linux/arm64); about 20 s, most of it the Java
# app's start.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/freej2me_plus_libretro.so}
JAR=${2:-$ROOT/vendor/freej2me/freej2me_plus-lr.jar}
RT=${3:-$ROOT/vendor/freej2me/freej2me_plus_runtime_linux-arm64.tar.gz}
WORK=${WORK:-/tmp/zyperos-j2me}
IMAGE=zyperos-flycast2021
NAME=${FREEJ2ME_CHECK_NAME:-zy-freej2me-repeat-check}

for f in "$SO" "$JAR" "$RT"; do
	[ -f "$f" ] || { echo "freej2me-repeat-check: no $f" >&2; exit 1; }
done

# The JDK mk/build-freej2me.sh pins, read from it so there is one pin
pin() { sed -n "s/^$1=//p" "$ROOT/mk/build-freej2me.sh" | head -1; }
JDK=$(pin JDK)
JDK_SHA=$(pin JDK_SHA)
JDK_URL=$(pin JDK_URL | sed "s#\$JDK#$JDK#")
mkdir -p "$WORK"
[ -f "$WORK/$JDK" ] || curl -sSfL -o "$WORK/$JDK" "$JDK_URL"
got=$(shasum -a 256 "$WORK/$JDK" | cut -d' ' -f1)
[ "$got" = "$JDK_SHA" ] || { echo "freej2me-repeat-check: $JDK sha256 $got, expected $JDK_SHA" >&2; exit 1; }

docker image inspect $IMAGE >/dev/null 2>&1 ||
	docker build --platform linux/arm64 -q -f "$ROOT/mk/flycast2021.Dockerfile" -t $IMAGE "$ROOT/mk" >/dev/null

# The system directory as a card's Bios/ holds them, and a save directory
W=$(mktemp -d "${TMPDIR:-/tmp}/freej2me-repeat-check.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
mkdir -p "$W/sys" "$W/save"
cp "$SO" "$W/core.so"
cp "$JAR" "$RT" "$W/sys/"
docker run --rm --platform linux/arm64 --name "$NAME" -v "$ROOT:/src:ro" -v "$W:/w" \
	-v "$WORK/$JDK:/jdk.tar.gz:ro" $IMAGE timeout 300 sh -c '
set -e
mkdir -p /tmp/jdk /w/kp
tar -xzf /jdk.tar.gz -C /tmp/jdk --strip-components=1
/tmp/jdk/bin/javac -nowarn --release 8 -Xlint:-options -cp /w/sys/freej2me_plus-lr.jar -d /w/kp \
	/src/tools/freej2me-repeat-check/KeyProbe.java
printf "%s\n" "MIDlet-1: KeyProbe, , KeyProbe" "MIDlet-Name: KeyProbe" "MIDlet-Vendor: ZyperOS" \
	"MIDlet-Version: 1.0" "MicroEdition-Profile: MIDP-2.0" "MicroEdition-Configuration: CLDC-1.1" > /w/manifest
/tmp/jdk/bin/jar cfm /w/KeyProbe.jar /w/manifest -C /w/kp .
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/freej2me-repeat-check.c -ldl
# The app keeps its settings and its log in freej2me_system/ under the
# directory it starts in: here, so the log is there to read when it fails
cd /w
/w/check /w/core.so /w/sys /w/save /w/KeyProbe.jar ||
	{ echo "  the app'"'"'s log (freej2me_system/FreeJ2ME.log):"; tail -25 /w/freej2me_system/FreeJ2ME.log 2>/dev/null; exit 1; }'
DONE=1
