#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A signed test for Board Tests (boardtest/zytest.h). Its script runs as root
# on players' handhelds, so it is signed by a person who has read it.
#
#   tools/board-test.sh sign HEAD SCRIPT OUT [KEY]
#       HEAD holds the header's lines from "kind" to "limit". The words a
#       player reads and the whole script are shown on the terminal, and OUT,
#       a new file, is written only when the item's number is typed there. KEY
#       is the System Update key (tools/update-key.sh).
#   tools/board-test.sh show FILE
#       A signed file's words and script.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PUBDIR=${ZYPEROS_UPDATE_KEYS:-$ROOT/res/update/keys}
# The handheld's own reader (build-native/zytest-check), built when not given
READER=${BOARD_TEST_READER:-}

# The file's words and the reader's go out through printf '%s' only: the echo
# of dash and of macOS's sh turns a written \033 or \c in them into the real
# thing, which can hide the script from the person who signs it
die() { printf 'board-test: %s\n' "$*" >&2; exit 1; }
usage() { sed -n '3,12p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }

# read_file parse FILE | verify FILE KEYS: stops with the reader's words
# unless it says the file is good. Where there is no OpenSSL 3 the build
# leaves a stand-in that ends with 0, so its word is asked for, not its status
read_file() {
	if [ -z "$READER" ]; then
		make -s -C "$ROOT" build-native/zytest-check >&2 || die "the reader does not build"
		READER=$ROOT/build-native/zytest-check
	fi
	said=$("$READER" "$@") || die "${said:-the reader failed}"
	[ "$said" = "zytest: ok" ] || die "the file was not checked: $said"
}

# plain FILE WHAT: only printable ASCII, tabs and newlines. A CR, an escape
# sequence or a mark that turns text around would have the terminal show
# something else than what is signed
plain() {
	[ "$(LC_ALL=C tr -d '\11\12\40-\176' < "$1" | wc -c | tr -d ' ')" != 0 ] || return 0
	cr=$(LC_ALL=C grep -a -n "$(printf '\r')\$" "$1" | head -n 1 | cut -d: -f1)
	[ -z "$cr" ] || die "line $cr of $2 ends in a CR (Windows line ends)"
	n=$(LC_ALL=C grep -a -n '[^[:print:][:blank:]]' "$1" | head -n 1 | cut -d: -f1)
	die "${n:+line $n of }$2 has a byte that is not plain text"
}

field() { sed -n "s/^$1 //p" "$2"; }

# show_test HEADER SCRIPT: the header's words as a player reads them, then the
# script with its lines numbered. HEADER has passed the reader
show_test() {
	kind=Test
	[ "$(field kind "$1")" != fix ] || kind=Fix
	limit=$(field limit "$1")
	printf '%s\n' "$kind $(field item "$1"): $(field name "$1")"
	field says "$1"
	echo
	printf '%s\n' "Handhelds: $(field handheld "$1" | paste -s -d ' ' -)"
	if grep -q '^board ' "$1"; then
		sed -n 's/^board /Board: /p' "$1"
	else
		echo "Board: every board"
	fi
	printf '%s\n' "ZyperOS: $(field version "$1" | sed 's/ / to /')"
	printf '%s\n' "Ends: $(field ends "$1")"
	printf '%s\n' "Time: $(((limit + 59) / 60)) min at most ($limit seconds)"
	sed -n 's/^changes /Changes: /p' "$1"
	! grep -q '^at-start$' "$1" || echo "Runs at each start"
	printf '%s\n' "Id: $(field id "$1")"
	echo
	echo "The script, $(wc -l < "$2" | tr -d ' ') lines:"
	awk '{ printf "%5d  %s\n", NR, $0 }' "$2"
	echo "(end of the script)"
}

sign() {
	head=$1 script=$2 out=$3 key=$4
	# Before anything else: nothing to read at and to type at, no signing
	( : < /dev/tty > /dev/tty ) 2>/dev/null ||
		die "no terminal: a test is signed by a person who reads it at one"
	# An old file there would be taken for the new one
	[ ! -e "$out" ] && [ ! -L "$out" ] || die "$out is there already"

	# Each file is read once, into a copy: what is shown is what is signed,
	# whatever happens to the files while the question waits
	cat "$head" > "$TMP/head"
	cat "$script" > "$TMP/script"
	plain "$TMP/head" "the header"
	plain "$TMP/script" "the script"
	[ -z "$(tail -c 1 "$TMP/head")" ] || die "the header does not end with a newline"
	[ -z "$(tail -c 1 "$TMP/script")" ] || die "the script does not end with a newline"
	[ "$(head -n 1 "$TMP/script")" = '#!/bin/sh' ] || die "the script's first line is not #!/bin/sh"
	! grep -qE '^(script|end|sign)( |$)' "$TMP/head" ||
		die "HEAD holds the lines from kind to limit: the script, end and sign lines are added here"

	{
		echo "zyperos-script 1"
		cat "$TMP/head"
		echo "script $(shasum -a 256 < "$TMP/script" | cut -c1-64) $(wc -c < "$TMP/script" | tr -d ' ')"
	} > "$TMP/list"
	echo "end $(wc -l < "$TMP/list" | tr -d ' ')" >> "$TMP/list"

	# The header as the handheld will read it, with a signature of the right
	# shape in place of the one not made yet
	{
		cat "$TMP/list"
		echo "sign 0000000000000000 $(printf '%086d' 0 | tr 0 A)=="
		cat "$TMP/script"
	} > "$TMP/unsigned"
	read_file parse "$TMP/unsigned"

	# To the terminal itself, so that no redirection hides it
	item=$(field item "$TMP/list")
	show_test "$TMP/list" "$TMP/script" > /dev/tty
	# 1.1.3-rc.1 is older than 1.1.3: a first version with no suffix leaves
	# the release candidates out
	field version "$TMP/list" | grep -q '^[^ ]*-' || printf '\nNote: release candidates of the first version are left out\n' > /dev/tty
	# Only what is typed at the question answers it: what the terminal holds
	# from before, typed while the script scrolled by, is dropped
	python3 -I -c 'import sys, termios; termios.tcflush(sys.stdin, termios.TCIFLUSH)' < /dev/tty
	printf '\nType the item number to sign: ' > /dev/tty
	read -r typed < /dev/tty || typed=
	[ "$typed" = "$item" ] || die "not signed: the item's number is $item"

	sh "$ROOT/tools/update-key.sh" sign "$TMP/list" "$TMP/signed" "$key" > /dev/null
	# Made beside OUT and renamed, so OUT is whole or not there
	part=$(mktemp "$(dirname "$out")/.board-test.XXXXXX")
	cat "$TMP/signed" "$TMP/script" > "$part"
	chmod 644 "$part"
	read_file verify "$part" "$PUBDIR"
	mv "$part" "$out"
	printf '%s\n' "signed $out"
}

show() {
	cat "$1" > "$TMP/file"
	plain "$TMP/file" "the file"
	read_file verify "$TMP/file" "$PUBDIR"
	sed '/^sign /q' "$TMP/file" > "$TMP/list"
	sed '1,/^sign /d' "$TMP/file" > "$TMP/script"
	show_test "$TMP/list" "$TMP/script"
}

case ${1:-} in
sign) [ $# = 4 ] || [ $# = 5 ] || usage ;;
show) [ $# = 2 ] || usage ;;
*) usage ;;
esac
TMP=$(mktemp -d)
part=
trap 'rm -rf "$TMP"; [ -z "$part" ] || rm -f "$part"' EXIT
# A signal ends through the trap above, which dash would not run by itself
trap 'exit 1' HUP INT TERM
case $1 in
sign) sign "$2" "$3" "$4" "${5:-}" ;;
show) show "$2" ;;
esac
