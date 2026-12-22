#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Signing a test (tools/board-test.sh, make check-board-test), with keys made
# for the run and thrown away. What is signed is what was shown: the command
# wants a real terminal, which script(1) gives it here, and the item's number
# typed at it; a file that terminal would show as something else than its
# bytes is refused; and the signed file passes the handheld's own reader
# (build-native/zytest-check), which refuses it changed, cut, added to or
# signed by another key.
#
# Needs OpenSSL 3 or newer (Ed25519 signing) and its libcrypto; skips without.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$ROOT/build-native/board-test-check
READER=$ROOT/build-native/zytest-check
OPENSSL=${OPENSSL:-openssl}
fails=0

case $("$OPENSSL" version 2>/dev/null) in
"OpenSSL "[3-9]*|"OpenSSL "[1-9][0-9]*) ;;
*) echo "check-board-test: signing skipped (needs OpenSSL 3)"; exit 0 ;;
esac
pkg-config --atleast-version=3.0 libcrypto 2>/dev/null || { echo "check-board-test: signing skipped (needs OpenSSL 3)"; exit 0; }
[ -x "$READER" ] || { echo "FAIL no $READER: make build-native/zytest-check first" >&2; exit 1; }

ok()  { echo "  ok   $*"; }
bad() { echo "  FAIL $*"; fails=$((fails + 1)); }
expect() { # expect WHAT ACTUAL WANTED
	if [ "$2" = "$3" ]; then ok "$1"; else bad "$1: got '$2', wanted '$3'"; fi
}
says() { # says WHAT FILE WORDS: FILE holds WORDS
	if grep -qF -- "$3" "$2"; then ok "$1"; else bad "$1: no '$3' in:"; sed 's/^/       /' "$2"; fi
}
silent() { # silent WHAT FILE WORDS: FILE does not hold them
	if grep -qF -- "$3" "$2"; then bad "$1: '$3' is in $2"; else ok "$1"; fi
}

rm -rf "$T"
mkdir -p "$T"
# Never the real key, also where a call names none
export ZYPEROS_UPDATE_KEYS="$T/keys"
export ZYPEROS_UPDATE_KEY="$T/key.pem"
KEY=$T/key.pem
sh "$ROOT/tools/update-key.sh" new "$KEY" > /dev/null || { echo "FAIL the throwaway key" >&2; exit 1; }
ZYPEROS_UPDATE_KEYS=$T/other sh "$ROOT/tools/update-key.sh" new "$T/other.pem" > /dev/null ||
	{ echo "FAIL the second throwaway key" >&2; exit 1; }

cat > "$T/head" <<'EOT'
kind test
item 220
id 220-lights-1
name Which Light Is Which
says It turns 5 lights on, one at a time, and asks what you see.
handheld r36s
board R36S clone: R36 Ultra
version 1.1.3 1.2.0
ends 2027-01-20
limit 300
EOT
cat > "$T/script" <<'EOT'
#!/bin/sh
case $1 in
test)	line_on blue ;;
undo)	lines_release ;;
esac
EOT

# at_terminal ANSWER RUN OUT: the sh script RUN on a terminal of its own, with
# ANSWER typed at it; OUT is what the terminal showed. script(1) takes its
# command one way on Linux (util-linux) and another on macOS. Its input stays
# open until it has ended: at the end of its input macOS's script sends the
# terminal an end of file, which drops a line not read yet. The cat holds it
# open and goes when the fifo is opened and closed after script
mkfifo "$T/ended"
at_terminal() {
	{ printf '%s\n' "$1"; cat "$T/ended"; } | {
		if script --version 2>/dev/null | grep -q util-linux; then
			script -q -e -c "sh '$2'" /dev/null > "$2.raw" 2>&1
		else
			script -q /dev/null sh "$2" > "$2.raw" 2>&1
		fi
		status=$?
		: > "$T/ended"
		exit $status
	}
	status=$?
	tr -d '\r' < "$2.raw" > "$3"
	return $status
}

# tty NAME ANSWER ARG...: tools/board-test.sh ARG... at_terminal, what it
# showed in $T/NAME.tty. The status is the command's
tty() {
	name=$1
	answer=$2
	shift 2
	{
		printf "exec sh '%s'" "$ROOT/tools/board-test.sh"
		for a in "$@"; do printf " '%s'" "$a"; done
		echo
	} > "$T/$name.run"
	at_terminal "$answer" "$T/$name.run" "$T/$name.tty"
}

# refused WHAT WORDS HEAD SCRIPT: sign ends with 1 and those words, asks
# nothing and writes no file
refused() {
	rm -f "$T/no.zytest"
	tty refused 220 sign "$3" "$4" "$T/no.zytest" "$KEY"
	s=$?
	if [ $s = 1 ] && [ ! -e "$T/no.zytest" ] && grep -qF -- "$2" "$T/refused.tty" &&
	   ! grep -q 'to sign:' "$T/refused.tty"; then
		ok "$1"
	else
		bad "$1: status $s, wanted '$2' and no question:"
		sed 's/^/       /' "$T/refused.tty"
	fi
}

# The reader as sign builds it, this once; the other cases use the built one
tty good 220 sign "$T/head" "$T/script" "$T/good.zytest" "$KEY"
expect "the item's number typed at the terminal signs" $? 0
if [ ! -f "$T/good.zytest" ]; then
	sed 's/^/       /' "$T/good.tty" 2>/dev/null
	bad "no signed file: nothing more to check"
	exit 1
fi
export BOARD_TEST_READER="$READER"

says "the question" "$T/good.tty" "Type the item number to sign:"
says "the item and its name" "$T/good.tty" "Test 220: Which Light Is Which"
says "what it says it does" "$T/good.tty" "It turns 5 lights on, one at a time, and asks what you see."
says "the handheld" "$T/good.tty" "Handhelds: r36s"
says "the board" "$T/good.tty" "Board: R36S clone: R36 Ultra"
says "the versions" "$T/good.tty" "ZyperOS: 1.1.3 to 1.2.0"
says "the end date" "$T/good.tty" "Ends: 2027-01-20"
says "the time limit" "$T/good.tty" "Time: 5 min at most (300 seconds)"
says "the script's length" "$T/good.tty" "The script, 5 lines:"
says "the script, line by line" "$T/good.tty" "    4  undo)	lines_release ;;"
order=$(grep -nE 'Test 220:|    1  #!/bin/sh|    5  esac|to sign:' "$T/good.tty" |
	sed 's/.*Test 220.*/words/; s/.*#!.*/first/; s/.*esac.*/last/; s/.*to sign.*/ask/' | tr '\n' ' ')
expect "the words, the whole script, then the question" "$order" "words first last ask "

"$READER" verify "$T/good.zytest" "$T/keys" > "$T/out" 2>&1
expect "the signed file passes the handheld's reader" "$? $(cat "$T/out")" "0 zytest: ok"
sed '1,/^sign /d' "$T/good.zytest" | cmp -s - "$T/script"
expect "its script is the one given" $? 0

# changed WHAT WORDS FILE [KEYS]: the reader refuses it, with those words
changed() {
	"$READER" verify "$3" "${4:-$T/keys}" > "$T/out" 2>&1
	s=$?
	if [ $s = 1 ] && grep -qF -- "$2" "$T/out"; then ok "$1"; else bad "$1: status $s: $(cat "$T/out")"; fi
}
sed 's/^name Which/name which/' "$T/good.zytest" > "$T/bad.zytest"
changed "a byte of the header changed" "the signature does not match" "$T/bad.zytest"
sed 's/line_on blue/line_on glue/' "$T/good.zytest" > "$T/bad.zytest"
changed "a byte of the script changed" "the script is not the one the header names" "$T/bad.zytest"
{ cat "$T/good.zytest"; echo; } > "$T/bad.zytest"
changed "a byte added at the end" "the script is not the one the header names" "$T/bad.zytest"
head -c $(($(wc -c < "$T/good.zytest") - 1)) "$T/good.zytest" > "$T/bad.zytest"
changed "the last byte cut" "the script is not the one the header names" "$T/bad.zytest"
tty other 220 sign "$T/head" "$T/script" "$T/other.zytest" "$T/other.pem"
expect "a key whose public half is not the system's does not sign" $? 1
(export ZYPEROS_UPDATE_KEYS="$T/other"; tty other 220 sign "$T/head" "$T/script" "$T/other.zytest" "$T/other.pem")
expect "signed with another key" $? 0
changed "a file signed with another key" "which this system does not have" "$T/other.zytest"

# No terminal at all: a session of its own has none
echo 220 | python3 -c 'import subprocess, sys
sys.exit(subprocess.run(sys.argv[1:], start_new_session=True).returncode)' \
	sh "$ROOT/tools/board-test.sh" sign "$T/head" "$T/script" "$T/no.zytest" "$KEY" > "$T/out" 2>&1
expect "with no terminal it ends with 1" $? 1
says "and says why" "$T/out" "no terminal"
silent "and shows nothing to sign" "$T/out" "to sign:"
[ ! -e "$T/no.zytest" ]; expect "and writes no file" $? 0

for typed in 221 22 ""; do
	tty wrong "$typed" sign "$T/head" "$T/script" "$T/no.zytest" "$KEY"
	expect "'$typed' typed for 220 ends with 1" $? 1
	says "'$typed' typed: the answer to the question" "$T/wrong.tty" "not signed"
	[ ! -e "$T/no.zytest" ]; expect "'$typed' typed: no file" $? 0
done

# The number on the command's input is not the number typed at the terminal
cat > "$T/piped.run" <<EOT
echo 220 | sh '$ROOT/tools/board-test.sh' sign '$T/head' '$T/script' '$T/no.zytest' '$KEY'
EOT
at_terminal 999 "$T/piped.run" "$T/out"
expect "the number on its input is not read" "$? $([ -e "$T/no.zytest" ] && echo file)" "1 "
says "the one typed is" "$T/out" "not signed"

# Output sent elsewhere does not hide what is being signed
cat > "$T/quiet.run" <<EOT
exec sh '$ROOT/tools/board-test.sh' sign '$T/head' '$T/script' '$T/quiet.zytest' '$KEY' > /dev/null 2>&1
EOT
at_terminal 220 "$T/quiet.run" "$T/out"
expect "with its output thrown away it signs" $? 0
says "and the terminal still shows the script" "$T/out" "    3  test)	line_on blue ;;"
says "and the question" "$T/out" "to sign:"

# What a terminal shows as something else than the bytes
awk 'NR == 3 { $0 = $0 "\r" } { print }' "$T/script" > "$T/s"
refused "a CR at a line's end" "line 3 of the script ends in a CR" "$T/head" "$T/s"
printf '#!/bin/sh\nreboot #\rsleep 1         \n' > "$T/s"
refused "a CR that draws over a line" "line 2 of the script has a byte that is not plain text" "$T/head" "$T/s"
printf '#!/bin/sh\nreboot\033[2K\necho hi\n' > "$T/s"
refused "an escape sequence" "line 2 of the script has a byte that is not plain text" "$T/head" "$T/s"
printf '#!/bin/sh\necho \342\200\256 hi\n' > "$T/s"
refused "text that reads right to left" "line 2 of the script has a byte that is not plain text" "$T/head" "$T/s"
printf '#!/bin/sh\necho a\000b\n' > "$T/s"
refused "a NUL" "the script has a byte that is not plain text" "$T/head" "$T/s"
{ printf 'name Which\342\200\256\n'; grep -v '^name ' "$T/head"; } > "$T/h"
refused "a hidden mark in the header's words" "of the header has a byte that is not plain text" "$T/h" "$T/script"
sed 1d "$T/script" > "$T/s"
refused "no #!/bin/sh first" "the script's first line is not #!/bin/sh" "$T/head" "$T/s"
printf '#!/bin/bash\necho hi\n' > "$T/s"
refused "another shell first" "the script's first line is not #!/bin/sh" "$T/head" "$T/s"
printf '#!/bin/sh\necho hi' > "$T/s"
refused "a script that does not end its last line" "the script does not end with a newline" "$T/head" "$T/s"
sed 's/^limit 300/limit 901/' "$T/head" > "$T/h"
refused "a header the handheld refuses" "bad limit line" "$T/h" "$T/script"
{ cat "$T/head"; echo "end 11"; } > "$T/h"
refused "an end line of its own" "HEAD holds the lines from kind to limit" "$T/h" "$T/script"

# Each file is read once: what is changed while the question waits is not
# signed. The reader's first call comes after that reading and before the
# showing
cat > "$T/change" <<EOT
#!/bin/sh
[ "\$1" != parse ] || { echo 'echo later' >> "$T/changing"; sed -i.old 's/^limit 300/limit 900/' "$T/changing-head"; }
exec "$READER" "\$@"
EOT
chmod +x "$T/change"
cp "$T/script" "$T/changing"
cp "$T/head" "$T/changing-head"
(export BOARD_TEST_READER="$T/change"; tty change 220 sign "$T/changing-head" "$T/changing" "$T/changed.zytest" "$KEY")
expect "files changed after they were read: it signs" $? 0
says "the script did change meanwhile" "$T/changing" "echo later"
sed '1,/^sign /d' "$T/changed.zytest" | cmp -s - "$T/script"
expect "the script signed is the one shown" $? 0
says "the header signed is the one shown" "$T/changed.zytest" "limit 300"

# A reader that could not be built says so and passes everything: nothing is
# signed on its word
printf '#!/bin/sh\necho "check-board-test: skipped (needs OpenSSL 3)"\n' > "$T/noreader"
chmod +x "$T/noreader"
(export BOARD_TEST_READER="$T/noreader"; tty noreader 220 sign "$T/head" "$T/script" "$T/no.zytest" "$KEY")
expect "with no reader nothing is signed" "$? $([ -e "$T/no.zytest" ] && echo file)" "1 "
says "and it says the file was not checked" "$T/noreader.tty" "the file was not checked"

# A fix's own two lines are shown
sed 's/^kind test/kind fix/' "$T/head" > "$T/h"
printf 'changes light-rest blue\nat-start\n' >> "$T/h"
tty fix 220 sign "$T/h" "$T/script" "$T/fix.zytest" "$KEY"
expect "a fix is signed" $? 0
says "as a fix" "$T/fix.tty" "Fix 220: Which Light Is Which"
says "with what it changes" "$T/fix.tty" "Changes: light-rest blue"
says "and that it runs at each start" "$T/fix.tty" "Runs at each start"

sh "$ROOT/tools/board-test.sh" show "$T/good.zytest" > "$T/out" 2>&1
expect "show a signed file" $? 0
says "its words" "$T/out" "Test 220: Which Light Is Which"
says "its script" "$T/out" "    5  esac"
silent "and asks nothing" "$T/out" "to sign:"
sed 's/line_on blue/line_on glue/' "$T/good.zytest" > "$T/bad.zytest"
sh "$ROOT/tools/board-test.sh" show "$T/bad.zytest" > "$T/out" 2>&1
expect "show a changed file ends with 1" $? 1
silent "and does not show it as signed" "$T/out" "line_on"
printf 'zyperos-script 1\n\033[2J\n' > "$T/bad.zytest"
sh "$ROOT/tools/board-test.sh" show "$T/bad.zytest" > "$T/out" 2>&1
expect "show an escape sequence ends with 1" $? 1
silent "and does not send it to the terminal" "$T/out" "$(printf '\033')"

[ $fails = 0 ] || echo "check-board-test: $fails failed"
[ $fails = 0 ]
