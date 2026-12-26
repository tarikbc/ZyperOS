#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-portstate: a port's save states from outside the port
# (tools/portstate.c), as far as a machine without CRIU and a display can
# hold it. The saves and loads themselves run in the Simulator VM, where a
# real port is saved, loaded and resumed.
#
# 1. The image carries it where the handheld runs ports: mk/cross.mk builds
#    it for the helper "ports", plastron's package/zyperos puts it in
#    /usr/lib/zyperos.
# 2. On Linux, it and the check's two sides (tools/portstate-check.c) build
#    with every warning an error, as the device's build does.
# 3. On Linux: it ends with its script's exit status, with and without a
#    process number space of its own. As root (sudo -n where it may), with a
#    number space: the socket answers "no notlisted" to can and to save for
#    a script that is on no list, "none" to why, "back" to goon with nothing
#    let go, "no failed" to a word it does not know, leaves no state behind,
#    and TERM ends the script with it. Elsewhere it says what it skipped.
set -u
cd "$(dirname "$0")/.."
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
echo "check-portstate: tools/portstate.c"

# 1.
grep -q '^\$(BUILD)/portstate: \$(PORTSTATE_SRC) src/procstates.h src/leftover.h src/safemove.h$' mk/cross.mk &&
	grep -q '\$(if \$(filter ports,\$(ZYDEV_HELPERS)),\$(BUILD)/portstate)' mk/cross.mk &&
	ok "mk/cross.mk builds portstate for the helper \"ports\"" ||
	bad "mk/cross.mk does not build portstate for the helper \"ports\""
Z=plastron/buildroot/package/zyperos/zyperos.mk
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/portstate $(TARGET_DIR)/usr/lib/zyperos/portstate' $Z &&
	grep -q '$(if $(filter ports,$(ZYDEV_HELPERS)),$(ZYPEROS_INSTALL_PORTSTATE))' $Z &&
	ok "plastron's package/zyperos puts portstate in /usr/lib/zyperos for a device with ports" ||
	bad "plastron's package/zyperos does not put portstate in /usr/lib/zyperos for a device with ports"

if [ "$(uname -s)" != Linux ]; then
	echo "  skip the build and the runs: portstate is a Linux program (this is $(uname -s))"
	[ "$fails" -eq 0 ] && { echo "check-portstate: ok"; exit 0; }
	echo "check-portstate: $fails failure(s)"; exit 1
fi

# 2.
B=build-native
mkdir -p $B
SRC="tools/portstate.c diatom/src/procfile.c diatom/src/statekey.c diatom/src/statefile.c diatom/vendor/lz4/lz4.c"
${CC:-cc} -O2 -Wall -Wextra -Werror -std=gnu11 -iquote src -iquote diatom/src -iquote diatom/vendor/lz4 -o $B/portstate $SRC &&
	${CC:-cc} -O2 -Wall -Wextra -Werror -std=gnu11 -o $B/portstate-check tools/portstate-check.c &&
	ok "portstate and portstate-check build with no warning" ||
	{ bad "portstate or portstate-check does not build"; echo "check-portstate: $fails failure(s)"; exit 1; }

# 3.
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
printf '#!/bin/bash\nexit 7\n' > "$T/seven.sh"
printf '#!/bin/bash\necho started > "%s/started"\nsleep 30\n' "$T" > "$T/sleeps.sh"
chmod +x "$T/seven.sh" "$T/sleeps.sh"
"$PWD/$B/portstate" run --sock "$T/s.sock" --work "$T/work" -- /bin/bash "$T/seven.sh" 2> "$T/plain.err"
rc=$?
[ "$rc" = 7 ] && ok "its exit status is the script's (7), started as this user" || bad "its exit status was $rc, not the script's 7"

SUDO=
[ "$(id -u)" = 0 ] || { sudo -n true 2> /dev/null && SUDO="sudo -n"; }
if [ "$(id -u)" != 0 ] && [ -z "$SUDO" ]; then
	echo "  skip the socket's words: a process number space needs root, and sudo asks for a password"
elif ! $SUDO unshare --pid --fork true 2> /dev/null; then
	echo "  skip the socket's words: this root may not make a process number space (a container without the right)"
else
	$SUDO "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/seven.sh" 2> "$T/root.err"
	rc=$?
	[ "$rc" = 7 ] && ok "its exit status is the script's (7), in a number space of its own" || bad "in a number space its exit status was $rc, not 7"
	$SUDO env PORTSTATE_LIST="$T/empty-list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/sleeps.sh" 2> "$T/run.err" &
	i=0
	while [ ! -f "$T/started" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	ask() { $SUDO "$PWD/$B/portstate-check" ask "$T/r.sock" "$1" 2> /dev/null; }
	said() { got=$(ask "$1"); [ "$got" = "$2" ] && ok "$3" || bad "$3: it said \"$got\""; }
	said can "no notlisted" "can: no for a script on no list"
	said "save $T/x.1.state" "no notlisted" "save: no for a script on no list"
	[ ! -e "$T/x.1.state" ] && [ ! -e "$T/x.1.state.tmp" ] && ok "and no state is left behind" || bad "a refused save left a file"
	TAB=$(printf '\t')
	said "save $T/x.1.state${TAB}120 3" "no notlisted" "save with its two numbers: read, and no for the same reason"
	said "save $T/x.1.state${TAB}120" "no failed" "save with one number of the two: no failed"
	said "save $T/x.1.state${TAB}12x 3" "no failed" "save with a number that is none: no failed"
	said "save $T/x.1.state${TAB}5 0" "no failed" "save with 0 as its second number: no failed"
	said why none "why: none for a port that was started"
	# A port with gl32's server in its tree is not saved: on the list, and still no
	printf 'sleeps.sh\n' > "$T/list"
	$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
	wait 2> /dev/null
	rm -f "$T/started"
	cp /bin/sleep "$T/gl32-server"
	printf '#!/bin/bash\n"%s/gl32-server" 30 &\necho started > "%s/started"\nsleep 30\n' "$T" "$T" > "$T/sleeps.sh"
	$SUDO env PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/sleeps.sh" 2> "$T/run2.err" &
	i=0
	while [ ! -f "$T/started" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	sleep 0.3
	said can "no gl" "can: no gl for a port whose OpenGL ES gl32's server draws"
	said goon back "goon: back at once with nothing let go"
	said "what is this" "no failed" "a word it does not know: no failed"
	$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
	i=0
	while $SUDO pgrep -f "$T/sleeps.sh" > /dev/null 2>&1 && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done
	$SUDO pgrep -f "$T/sleeps.sh" > /dev/null 2>&1 && bad "TERM to the helper left its script running" || ok "TERM to the helper ends its script"
	wait 2> /dev/null
	[ ! -e "$T/r.sock" ] && ok "and its socket is gone" || bad "its socket was left"
	$SUDO rm -rf "$T/rwork" "$T/rwork.keep" "$T/r.sock.pid" 2> /dev/null
fi

[ "$fails" -eq 0 ] && { echo "check-portstate: ok"; exit 0; }
echo "check-portstate: $fails failure(s)"
exit 1
