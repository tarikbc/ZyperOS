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

ok()  { printf '  ok   %s\n' "$*"; }
bad() { printf '  FAIL %s\n' "$*"; fails=$((fails + 1)); }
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

# drive RAW COMMAND... -- WAIT SEND...: runs COMMAND, and each time its output
# shows the next WAIT, writes that SEND to its input. The input stays open
# until it has ended: at the end of its input macOS's script sends the terminal
# an end of file, which drops a line not read yet. The alarm only ends a check
# that would hang on a question nobody answers
cat > "$T/drive.py" <<'EOT'
import os, signal, subprocess, sys
raw, rest = sys.argv[1], sys.argv[2:]
cut = rest.index('--')
command, steps = rest[:cut], rest[cut + 1:]
signal.alarm(60)
p = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
seen, at = b'', 0
with open(raw, 'wb') as out:
    while True:
        more = os.read(p.stdout.fileno(), 4096)
        if not more:
            break
        out.write(more)
        seen += more
        while steps and steps[0].encode() in seen[at:]:
            at = seen.index(steps[0].encode(), at) + len(steps[0].encode())
            os.write(p.stdin.fileno(), steps[1].encode())
            steps = steps[2:]
sys.exit(p.wait())
EOT

# at_terminal RUN OUT WAIT SEND...: the sh script RUN on a terminal of its own,
# each SEND typed once the terminal shows its WAIT; OUT is what the terminal
# showed. script(1) takes its command one way on Linux (util-linux) and another
# on macOS
at_terminal() {
	run=$1
	shown=$2
	shift 2
	if script --version 2>/dev/null | grep -q util-linux; then
		python3 -I "$T/drive.py" "$run.raw" script -q -e -c "sh '$run'" /dev/null -- "$@"
	else
		python3 -I "$T/drive.py" "$run.raw" script -q /dev/null sh "$run" -- "$@"
	fi
	status=$?
	tr -d '\r' < "$run.raw" > "$shown"
	return $status
}

# Enter after the answer, typed when the question is there
ASKED='to sign: '
ENTER='
'

# tty NAME ANSWER ARG...: tools/board-test.sh ARG... at_terminal, ANSWER typed
# at its question; what it showed in $T/NAME.tty. The status is the command's
tty() {
	name=$1
	answer=$2
	shift 2
	{
		printf "exec sh '%s'" "$ROOT/tools/board-test.sh"
		for a in "$@"; do printf " '%s'" "$a"; done
		echo
	} > "$T/$name.run"
	at_terminal "$T/$name.run" "$T/$name.tty" "$ASKED" "$answer$ENTER"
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
[ ! -e "$T/other.zytest" ]; expect "and writes no file" $? 0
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
at_terminal "$T/piped.run" "$T/out" "$ASKED" "999$ENTER"
expect "the number on its input is not read" "$? $([ -e "$T/no.zytest" ] && echo file)" "1 "
says "the one typed is" "$T/out" "not signed"

# Output sent elsewhere does not hide what is being signed
cat > "$T/quiet.run" <<EOT
exec sh '$ROOT/tools/board-test.sh' sign '$T/head' '$T/script' '$T/quiet.zytest' '$KEY' > /dev/null 2>&1
EOT
at_terminal "$T/quiet.run" "$T/out" "$ASKED" "220$ENTER"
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

# A backslash in the file's words is a backslash on the screen: an echo that
# read \033[8m, \r or \c as written would hide the script under them
hname='Lights \033[8m \r \c end'
hsays='It says \033[8m and \r and \c, then this.'
{
	printf 'name %s\nsays %s\n' "$hname" "$hsays"
	grep -vE '^(name|says) ' "$T/head"
} > "$T/h"
tty escapes 220 sign "$T/h" "$T/script" "$T/escapes.zytest" "$KEY"
expect "words with backslashes are signed" $? 0
sh "$ROOT/tools/board-test.sh" show "$T/escapes.zytest" > "$T/escapes.out" 2>&1
expect "and shown" $? 0
for f in escapes.tty escapes.out; do
	says "$f: the name as it is written" "$T/$f" "Test 220: $hname"
	says "$f: what it says, to its end" "$T/$f" "$hsays"
	silent "$f: no escape byte" "$T/$f" "$(printf '\033')"
done
# The same for the reader's words, and for the name of the file written
cat > "$T/loud" <<'EOT'
#!/bin/sh
printf '%s\n' 'test: \033[8m \c the end'
exit 1
EOT
chmod +x "$T/loud"
(export BOARD_TEST_READER="$T/loud"; tty loud 220 sign "$T/head" "$T/script" "$T/no.zytest" "$KEY")
says "the reader's words as they are" "$T/loud.tty" 'test: \033[8m \c the end'
tty odd 220 sign "$T/head" "$T/script" "$T/a\cb.zytest" "$KEY"
says "the written file's name as it is" "$T/odd.tty" "signed $T/a\cb.zytest"

# A file that is there is not written over, and nothing is shown
echo old > "$T/there.zytest"
mkdir "$T/folder.zytest"
for out in there folder; do
	tty there 220 sign "$T/head" "$T/script" "$T/$out.zytest" "$KEY"
	expect "OUT that is a $out already ends with 1" $? 1
	says "$out: and says so" "$T/there.tty" "is there already"
	silent "$out: and shows nothing" "$T/there.tty" "The script,"
done
expect "the old file is as it was" "$(cat "$T/there.zytest")" old
expect "nothing went into the folder" "$(ls -A "$T/folder.zytest")" ""

# The finished file is made beside OUT and renamed there: the reader's last
# look is at it, and when it fails nothing is left
mkdir "$T/beside"
cat > "$T/last" <<EOT
#!/bin/sh
[ "\$1" != verify ] || { dirname "\$2" > "$T/last.dir"; echo "test: no"; exit 1; }
exec "$READER" "\$@"
EOT
chmod +x "$T/last"
(export BOARD_TEST_READER="$T/last"; tty last 220 sign "$T/head" "$T/script" "$T/beside/x.zytest" "$KEY")
expect "a finished file the reader refuses ends with 1" $? 1
expect "it was made in OUT's folder" "$(cat "$T/last.dir")" "$T/beside"
expect "and nothing is left there" "$(ls -A "$T/beside")" ""

# What was typed before the question does not answer it: the number is in the
# terminal before the command starts, and only Enter is typed at the question
cat > "$T/early.run" <<EOT
echo ready
read -r go < /dev/tty
exec sh '$ROOT/tools/board-test.sh' sign '$T/head' '$T/script' '$T/early.zytest' '$KEY'
EOT
at_terminal "$T/early.run" "$T/out" ready "go${ENTER}220$ENTER" "$ASKED" "$ENTER"
expect "the number typed ahead of the question does not sign" "$? $([ -e "$T/early.zytest" ] && echo file)" "1 "
says "it was not taken for the answer" "$T/out" "not signed"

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

# A first version with no suffix leaves its release candidates out, which the
# signer is told
says "a first version with no suffix is pointed out" "$T/good.tty" "release candidates of the first version are left out"

# The test in the tree signs as it is
tty which 220 sign "$ROOT/board-tests/which-light/head" "$ROOT/board-tests/which-light/test.sh" "$T/which.zytest" "$KEY"
expect "board-tests/which-light signs" $? 0
silent "and starts at a release candidate" "$T/which.tty" "are left out"
sed '1,/^sign /d' "$T/which.zytest" | cmp -s - "$ROOT/board-tests/which-light/test.sh"
expect "its script is the tree's" $? 0

# ---- the card's tests, listed ----

# variant NAME SED...: the head changed by SED, signed as $T/NAME.zytest
variant() {
	v=$1
	shift
	sed "$@" "$T/head" > "$T/$v.head"
	tty "$v" "$(sed -n 's/^item //p' "$T/$v.head")" sign "$T/$v.head" "$T/script" "$T/$v.zytest" "$KEY"
}
variant l-other -e 's/^item .*/item 900/' -e 's/^id .*/id 900-other/' -e 's/^name .*/name Another One/' \
	-e 's/^handheld .*/handheld brick/' &
variant l-fix -e 's/^kind .*/kind fix/' -e 's/^item .*/item 300/' -e 's/^id .*/id 300-fix/' -e 's/^name .*/name A Fix/' &
variant l-old -e 's/^id .*/id 220-old/' -e 's/^name .*/name An Old One/' -e 's/^version .*/version 1.1.4 1.2.0/' &
variant l-new -e 's/^id .*/id 220-new/' -e 's/^name .*/name A Newer One/' -e 's/^version .*/version 1.0.0 1.1.2/' &
variant l-ended -e 's/^id .*/id 220-ended/' -e 's/^name .*/name An Ended One/' -e 's/^ends .*/ends 2026-01-01/' &
variant l-linked -e 's/^id .*/id 220-linked/' -e 's/^name .*/name A Linked One/' &
wait

TESTS=$ROOT/build-native/zyperos-tests
C=$T/card
mkdir -p "$C/x.zytest" "$T/empty"
for f in other fix old new ended; do cp "$T/l-$f.zytest" "$C/$f.zytest"; done
cp "$T/good.zytest" "$C/good.zytest"
cp "$T/good.zytest" "$C/same.zytest"        # the same id under another name
cp "$T/good.zytest" "$C/._good.zytest"      # as a Mac leaves it
cp "$T/good.zytest" "$C/notes.txt"
sed 's/line_on blue/line_on glue/' "$T/good.zytest" > "$C/broken.zytest"
dd if=/dev/zero of="$C/huge.zytest" bs=1 count=0 seek=3000000000 2> /dev/null
mkfifo "$C/fifo.zytest"
ln -s "$T/l-linked.zytest" "$C/link.zytest"
# A name that would be two fields, or two lines, of the list
cp "$T/l-linked.zytest" "$C/$(printf 'a\tb.zytest')"
cp "$T/l-linked.zytest" "$C/$(printf 'a\nb.zytest')"
long=$(printf '%070d' 0 | tr 0 n)
echo junk > "$C/$long.zytest"

# list DIR OUT TODAY: with the throwaway key, on the board the head names. A
# list that waits on a file is ended
list() {
	python3 -I -c 'import subprocess, sys
sys.exit(subprocess.run(sys.argv[1:], timeout=30).returncode)' \
		"$TESTS" list "$1" --out "$2" --keys "$T/keys" --handheld r36s \
		--board "R36S clone: R36 Ultra V2" --version 1.1.3 --today "$3" > "$T/out" 2>&1
}
# line FIT KIND ITEM ID LIMIT LINES NAME SAYS FILE, and the file's SHA-256: none
# for the one too large to be read
line() {
	sum=
	[ "$9" = huge.zytest ] ||
		sum=$(python3 -I -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$C/$9")
	printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "$4" "$5" "$6" "$7" "$8" "$C/$9" "$sum"
}
says_it='It turns 5 lights on, one at a time, and asks what you see.'
{
	line other test 900 900-other 300 5 'Another One' "$says_it" other.zytest
	line fix fix 300 300-fix 300 5 'A Fix' "$says_it" fix.zytest
	line new test 220 220-new 300 5 'A Newer One' "$says_it" new.zytest
	line ended test 220 220-ended 300 5 'An Ended One' "$says_it" ended.zytest
	line old test 220 220-old 300 5 'An Old One' "$says_it" old.zytest
	line fits test 220 220-lights-1 300 5 'Which Light Is Which' "$says_it" good.zytest
	line damaged '' 0 '' 0 0 broken.zytest '' broken.zytest
	line damaged '' 0 '' 0 0 huge.zytest '' huge.zytest
	line damaged '' 0 '' 0 0 "$(printf '%.64s' "$long")" '' "$long.zytest"
} > "$T/want"
# The damaged ones have no item: by name, after all
{ sed -n '/^damaged/!p' "$T/want"; sed -n '/^damaged/p' "$T/want" | LC_ALL=C sort -t"$(printf '\t')" -k7,7; } > "$T/want.sorted"

list "$C" "$T/list" 20261222
expect "the card's tests are listed" "$? $(cat "$T/out")" "0 "
if diff "$T/want.sorted" "$T/list" > "$T/diff" 2>&1; then
	ok "one line a test, by item and name"
else
	bad "one line a test, by item and name:"; sed 's/^/       /' "$T/diff"
fi
list "$C" "$T/list" 0
says "a clock not known to be right ends no test" "$T/list" "$(printf 'fits\ttest\t220\t220-ended\t')"
list "$T/empty" "$T/list" 20261222
expect "an empty folder is an empty list" "$? $(wc -c < "$T/list" | tr -d ' ')" "0 0"
echo old > "$T/list"
list "$T/nowhere" "$T/list" 20261222
expect "a missing folder is an empty list" "$? $(wc -c < "$T/list" | tr -d ' ')" "0 0"
[ ! -e "$T/list.new" ]; expect "and nothing is left beside it" $? 0
list "$C" "$T/nowhere/list" 20261222
expect "a list that cannot be written ends with 1" $? 1
# What is no test by its name or its path: a folder each, so that nothing else
# stands in for it
mkdir "$T/shut"
chmod 000 "$T/shut"
if [ "$(id -u)" = 0 ]; then
	echo "  skip a folder that cannot be read: root reads it"
else
	list "$T/shut" "$T/list" 20261222
	expect "a folder that cannot be read ends with 1" $? 1
fi
chmod 700 "$T/shut"
mkdir "$T/latin1"
if cp "$T/l-linked.zytest" "$T/latin1/$(printf 'caf\351.zytest')" 2> /dev/null; then
	list "$T/latin1" "$T/list" 20261222
	expect "a name that is not UTF-8 is not listed" "$? $(wc -c < "$T/list" | tr -d ' ')" "0 0"
else
	echo "  skip a name that is not UTF-8: this file system takes none"
fi
# A folder of 245 bytes: a name of 9 more is a path the launcher holds, one of
# 22 more is not
start=$T/deep/
deep=$start$(printf "%0$((245 - ${#start}))d" 0 | tr 0 d)
mkdir -p "$deep"
cp "$T/l-linked.zytest" "$deep/a.zytest"
cp "$T/l-old.zytest" "$deep/bbbbbbbbbbbbbb.zytest"
list "$deep" "$T/list" 20261222
expect "a path over 255 bytes is not listed" "$? $(cut -f9 "$T/list")" "0 $deep/a.zytest"

"$TESTS" list "$C" --keys "$T/keys" > /dev/null 2>&1
expect "a list with no --out is used wrongly" $? 2

[ $fails = 0 ] || echo "check-board-test: $fails failed"
[ $fails = 0 ]
