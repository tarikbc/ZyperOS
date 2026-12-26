#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# launch.sh never starts a second Diatom beside one that is there: its
# diatom_running and start_resident (sd/zyperos/launch.sh), run by sh against
# a /proc of the check's own and a Diatom that only writes down that it was
# started. What the pid file can name:
#
#   - a Diatom;
#   - one start_resident has just forked, which is a copy of launch.sh under
#     launch.sh's name until its exec has read the file from the card. Taken
#     for none, a second one started beside it, and both stayed (measured
#     2026-10-01). The launcher asks by the same rule (src/diatompid.c);
#   - a process that has the number by now: another script's copy, a program
#     launch.sh started, launch.sh itself, or none.
D=$(mktemp -d "${TMPDIR:-/tmp}/zyperos-launch-diatom.XXXXXX") || exit 1
trap 'rm -rf "$D"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

for f in diatom_running start_resident; do
	sed -n "/^$f() {/,/^}/p" sd/zyperos/launch.sh
done | sed -e "s#/proc/#$D/proc/#g" -e "s#/tmp/diatom.pid#$D/diatom.pid#g" > "$D/funcs.sh"
[ "$(grep -c '^}' "$D/funcs.sh")" = 2 ] && grep -q "$D/proc/" "$D/funcs.sh" && grep -q "$D/diatom.pid" "$D/funcs.sh" ||
	{ echo "launch-diatom-check: launch.sh's diatom_running or start_resident not found"; exit 1; }

mkdir -p "$D/ZyperOS"
printf '#!/bin/sh\necho started >> "%s/starts"\n' "$D" > "$D/ZyperOS/diatom"
chmod +x "$D/ZyperOS/diatom"
ZYPEROS_DIR=$D/ZyperOS ZYPEROS_DIATOM_SOCKET=$D/diatom.sock ZYPEROS_DIATOM_PIDFILE=$D/diatom.pid USERDATA_PATH=$D LOG=$D/log
CORES_PATH=$D SAVES_PATH=$D BIOS_PATH=$D
. "$D/funcs.sh"

# put PID NAME STATE PARENT: a process
put() {
	mkdir -p "$D/proc/$1"
	echo "$2" > "$D/proc/$1/comm"
	echo "$1 ($2) $3 $4 5 5 0 -1 4194304" > "$D/proc/$1/stat"
}
put $$ launch.sh S 1
put 1907 diatom S 1
put 1908 launch.sh D $$
put 1909 launch.sh S 77
put 1910 sleep S $$
put 1911 launch.sh Z $$

# asked PID WANT WHAT: start_resident with the pid file naming PID; WANT is
# how many Diatoms it may start
asked() {
	rm -f "$D/starts"
	echo "$1" > "$D/diatom.pid"
	start_resident
	wait
	n=$(grep -c started "$D/starts" 2> /dev/null)
	[ "${n:-0}" = "$2" ] && ok "$3" || bad "$3: started ${n:-0}"
}
echo "launch.sh's start of Diatom, by what the pid file names:"
asked 1907 0 "a Diatom: no other"
asked 1908 0 "one just forked, its file not read yet: no other"
asked 1909 1 "another script's copy: started"
asked 1910 1 "a program launch.sh started: started"
asked 1911 1 "a copy that has ended: started"
asked $$ 1 "launch.sh itself: started"
asked 1999 1 "a process that is gone: started"
rm -f "$D/starts" "$D/diatom.pid"
start_resident
wait
[ "$(cat "$D/starts" 2> /dev/null)" = started ] && ok "no file: started" || bad "no file: not started"
[ "$fails" = 0 ] || { echo "launch-diatom-check: $fails failed"; exit 1; }
