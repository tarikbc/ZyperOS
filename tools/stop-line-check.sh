#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-stop-line: what the stop of plastron's zyperos.init
# (package/zyperos/zyperos.init) says of a Diatom that does not end when it is
# asked to. The init as it ships, its paths moved to a scratch folder, with a
# stand-in pidof, killall and sleep, and a /proc of its own. No real process
# is asked for or ended.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
INIT=${INIT:-$ROOT/plastron/buildroot/package/zyperos/zyperos.init}
T=$(mktemp -d "${TMPDIR:-/tmp}/stop-line-check.XXXXXX")
trap 'rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

CARD=$T/card
LOG=$CARD/.userdata/brick/logs/zyperos.log
mkdir -p "$T/bin" "$T/tmp" "$T/run"
# The scratch folder may be in /tmp, so that goes first
sed -e "s|/tmp/|$T/tmp/|g" -e "s|/run/|$T/run/|g" -e "s|^CARD=.*|CARD=$CARD|" \
	-e "s|/proc/|$T/proc/|g" -e "s|/usr/lib/zyperos/|$T/none/|g" -e "s|/dev/kmsg|$T/kmsg|g" "$INIT" > "$T/init"
# pidof: Diatom is there for the first $T/there asks. sleep: counted, no wait
cat > "$T/bin/pidof" << 'S'
#!/bin/sh
n=$(($(cat "$T/asks") + 1)); echo $n > "$T/asks"
[ $n -le "$(cat "$T/there")" ] && echo 41 || exit 1
S
printf '#!/bin/sh\necho "$1" >> "$T/slept"\n[ "$(wc -l < "$T/slept")" -lt "$(cat "$T/gone")" ] || rm -rf "$T/proc/41"\n' > "$T/bin/sleep"
printf '#!/bin/sh\necho "$*" >> "$T/killed"\n' > "$T/bin/killall"
chmod +x "$T/bin/pidof" "$T/bin/sleep" "$T/bin/killall"
export T

# stop ASKS-WITH-DIATOM-THERE ITS-OUTPUT SLEEPS-TILL-ITS-/proc-GOES
stop() {
	rm -rf "$CARD" "$T/proc" "$T/slept" "$T/killed"
	mkdir -p "${LOG%/*}" "$CARD/.plastron" "$T/proc/41/fd" "$T/proc/41/task/41" "$T/proc/41/task/43"
	echo "100.50 80.00" > "$T/proc/uptime"
	echo "before" > "$LOG"; echo "stage=L1" > "$CARD/.plastron/starting.txt"
	ln -s "$2" "$T/proc/41/fd/2"
	echo diatom > "$T/proc/41/task/41/comm"; printf futex_wait > "$T/proc/41/task/41/wchan"
	echo "SDL audio" > "$T/proc/41/task/43/comm"; printf snd_pcm_wait > "$T/proc/41/task/43/wchan"
	echo 0 > "$T/asks"; echo "$1" > "$T/there"; echo "$3" > "$T/gone"; : > "$T/slept"
	PATH=$T/bin:$PATH sh "$T/init" stop > "$T/out" 2>&1
	[ -s "$T/out" ] && bad "the stop said: $(head -n 1 "$T/out")"
	[ ! -e "$CARD/.plastron/starting.txt" ] && grep -q '^stop at ' "$CARD/.plastron/shutdown.txt" 2> /dev/null ||
		bad "the start's marker or shutdown.txt is not as a clean stop leaves it"
	[ "$(cat "$T/killed")" = "-TERM zyperos.elf mp4d diatom" ] || bad "killall was given: $(cat "$T/killed")"
}
lines() { grep -c '^stop: Diatom' "$LOG"; }

stop 1000 "$LOG" 1000
[ "$(tail -n 1 "$LOG")" = "stop: Diatom still runs 2 s after it was asked to end: diatom in futex_wait, SDL audio in snd_pcm_wait" ] &&
	[ "$(lines)" = 1 ] && [ "$(head -n 1 "$LOG")" = before ] &&
	ok "a Diatom that does not end: one line, with where its threads wait" || bad "the log has: $(cat "$LOG")"
[ "$(wc -l < "$T/slept" | tr -d ' ')" = 20 ] && [ "$(sort -u "$T/slept")" = 0.1 ] && ok "  ...after 20 waits of 0.1 s, as before" ||
	bad "it waited: $(sort "$T/slept" | uniq -c)"
stop 3 "$LOG" 1000
[ "$(lines)" = 0 ] && [ "$(wc -l < "$T/slept" | tr -d ' ')" = 3 ] && ok "one that ends in time: no line, no wait after its end" ||
	bad "a Diatom that ended: $(lines) lines, $(wc -l < "$T/slept") waits"
stop 0 "$LOG" 1000
[ "$(lines)" = 0 ] && ok "none there: no line" || bad "a line with no Diatom"
stop 1000 "$LOG" 20
[ "$(lines)" = 0 ] && ok "one that ends in the last moment: no line" || bad "a line for one that ended: $(tail -n 1 "$LOG")"
stop 1000 "$T/elsewhere" 1000
[ "$(lines)" = 0 ] && [ ! -e "$T/elsewhere" ] && ok "its output not on the card: nothing written" || bad "written beside the card"

[ "$fails" = 0 ] && echo "stop-line-check: all passed" || { echo "stop-line-check: $fails failed"; exit 1; }
