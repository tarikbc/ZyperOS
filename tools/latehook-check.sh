#!/bin/sh
# The card script's half of the device's late work (sd/zyperos/launch.sh): its own lines, taken from the script,
# with a stand-in device_late and stand-ins for the launcher (its word on the FIFO, its home's mark).
# device_late runs once a boot: on the launcher's word, or when a launcher ends with no home drawn; never twice.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d "${TMPDIR:-/tmp}/latehook.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
fails=0
ck() { if [ "$1" = "$2" ]; then :; else echo "  FAIL $3 (got '$1', want '$2')"; fails=$((fails + 1)); fi; }
# launch.sh's own lines: from LATE= to the last function's end, the FIFO's place given by each case
LINES=$(sed -n '/^LATE=\/run\/zyperos-late$/,/^late_wait$/p' sd/zyperos/launch.sh | sed '1d;$d')
for f in late_wait late_home late_no_home; do
	printf '%s\n' "$LINES" | grep -q "^$f() {"; ck $? 0 "launch.sh has $f"
done
grep -q '^device_late() { :; }' sd/zyperos/launch.sh; ck $? 0 "launch.sh has device_late's default, nothing"
# Where the loop uses them: the home asked right after the launcher ended; the word of the script only on the way
# of a launcher that ended on its own, after the ways of a power-off, a restart, USB Drive and a port
n_run=$(grep -n '^		\./zyperos\.elf >> "\$LOG" 2>&1$' sd/zyperos/launch.sh | cut -d: -f1)
n_home=$(grep -n '^	if late_home; then DREW=1; else DREW=0; fi$' sd/zyperos/launch.sh | cut -d: -f1)
n_port=$(grep -n '^		run_port "\$PORT"' sd/zyperos/launch.sh | cut -d: -f1)
n_word=$(grep -n '^	\[ "\$DREW" = 1 \] || late_no_home$' sd/zyperos/launch.sh | cut -d: -f1)
n_end=$(grep -n '^	now_s; END=\$NOW$' sd/zyperos/launch.sh | cut -d: -f1)
n_first=$(grep -n '^		early_wait$' sd/zyperos/launch.sh | cut -d: -f1)
# The launcher that was there first is waited for in the other half of the same if
ck "$((n_home - n_run)) $((n_run - n_first))" "2 3" "the loop asks for the home's mark right after the launcher ended"
[ "${n_port:-0}" -lt "${n_word:-0}" ] && [ "${n_word:-0}" -lt "${n_end:-0}" ]; ck $? 0 "the script's word is only on the way of a launcher that ended on its own"
ck "$(grep -c 'late_no_home$' sd/zyperos/launch.sh)" 1 "and nowhere else"

ran() { cat "$1/ran" 2> /dev/null | wc -l | tr -d ' '; }
settle() { i=0; while [ "$(ran "$1")" -lt "$2" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done; }
# A call that must come back at once: 0 it did, 1 it hung (and is stopped)
quick() { "$@" & q=$!; i=0; while kill -0 $q 2> /dev/null && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
	if kill -0 $q 2> /dev/null; then kill $q 2> /dev/null; return 1; fi; }
# A boot in folder $1: the lines of launch.sh on it
boot() { D=$1; mkdir -p "$D"; LATE=$D/late; LOG=$D/log; EARLY=; : >> "$LOG"; eval "$LINES"
	device_late() { echo "the device's late work ran"; echo ran >> "$D/ran"; }; }

# 1. The launcher's word
boot "$T/1"; late_wait; sleep 1
ck "$(ran "$D")" 0 "1: nothing runs before the launcher's word"
[ -p "$LATE" ]; ck $? 0 "1: the FIFO is there, and the job waits on it"
: > "$LATE.home"; echo 1 > "$LATE"          # a home drawn, and the launcher's word
settle "$D" 1
ck "$(ran "$D")" 1 "1: device_late ran once after the word"
ck "$(grep -c "the device's late work ran" "$LOG")" 1 "1: its output is in the log"
[ -e "$LATE" ]; ck $? 1 "1: the FIFO is gone after it"
[ -e "$LATE.done" ]; ck $? 0 "1: the boot's mark is there"
# 2. The launcher dies after its word (a home drawn, then no home at the next ones): never a second time
late_home; ck $? 0 "2: the launcher that ended had drawn its home"
[ -e "$LATE.home" ]; ck $? 1 "2: and its mark is taken away, so it is never an older launcher's"
late_home; ck $? 1 "2: the next launcher drew none"
quick late_no_home; ck $? 0 "2: the script's word after the launcher's does not wait"
sleep 0.5; ck "$(ran "$D")" 1 "2: a launcher that dies after the word does not run device_late twice"
# 2b. A launcher there before the script: its home's mark is this start's, and stays
boot "$T/2b"; EARLY=1; : > "$LATE.home"; late_wait
late_home; ck $? 0 "2b: the home of the launcher that was there first counts"
echo 1 1<> "$LATE"; settle "$D" 1

# 3. This script run again in the same boot (after USB Drive)
late_wait; sleep 0.5
[ -e "$LATE" ]; ck $? 1 "3: the script run again in the same boot makes no FIFO"
quick late_no_home; ck $? 0 "3: and its word does not wait"
ck "$(ran "$D")" 1 "3: device_late still ran once"

# 4. No home ever drawn: the script gives the word when the launcher ends
boot "$T/4"; late_wait; sleep 0.5
late_home; ck $? 1 "4: the launcher ended with no home drawn"
quick late_no_home; ck $? 0 "4: the script's word does not wait"
settle "$D" 1
ck "$(ran "$D")" 1 "4: device_late ran, with no home ever drawn"
ck "$(grep -c 'ended with no home drawn' "$LOG")" 1 "4: and the log says why"
# 5. ...and a launcher that fails again and again writes it once a boot
for k in 1 2 3 4; do late_home || quick late_no_home || ck hung ok "5: the word of failure $k waited"; done
sleep 0.5
ck "$(ran "$D")" 1 "5: five failures in a row run device_late once"
ck "$(grep -c 'ended with no home drawn' "$LOG")" 1 "5: and say so once"

# 6. A home drawn, and the launcher ends early (for a port, or it dies): the next launcher gives the word
boot "$T/6"; late_wait; sleep 0.5
: > "$LATE.home"
if late_home; then DREW=1; else DREW=0; fi
[ "$DREW" = 1 ] || late_no_home
sleep 0.5
ck "$(ran "$D")" 0 "6: a launcher that drew its home and ended early starts nothing"
[ -p "$LATE" ]; ck $? 0 "6: the job still waits"
echo 1 > "$LATE"; settle "$D" 1
ck "$(ran "$D")" 1 "6: and the next launcher's word runs it, once"

# 7. The job is gone and the FIFO is left (USB Drive stops this script's jobs): the word waits for nobody
boot "$T/7"; mkfifo "$LATE"
quick late_no_home; ck $? 0 "7: the script's word to a FIFO nobody reads does not wait"
wait 2> /dev/null
if [ $fails -gt 0 ]; then echo "FAIL: $fails of the device's late hook in launch.sh"; exit 1; fi
echo "ok: launch.sh runs device_late once a boot: on the launcher's word, or when it ends with no home drawn"
