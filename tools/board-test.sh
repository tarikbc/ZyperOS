#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A signed test for Board Tests (boardtest/zytest.h). Its script runs as root
# on players' handhelds, so it is signed by a person who has read it.
#
#   tools/board-test.sh sign HEAD SCRIPT OUT [KEY]
#       HEAD holds the header's lines from "kind" to "limit". The words a
#       player reads and the whole script are shown on the terminal, and OUT
#       is written only when the item's number is typed there. KEY is the
#       System Update key (tools/update-key.sh).
#   tools/board-test.sh show FILE
#       A signed file's words and script.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PUBDIR=${ZYPEROS_UPDATE_KEYS:-$ROOT/res/update/keys}
# The handheld's own reader (build-native/zytest-check), built when not given
READER=${BOARD_TEST_READER:-}

die() { echo "board-test: $*" >&2; exit 1; }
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
	echo "$kind $(field item "$1"): $(field name "$1")"
	field says "$1"
	echo
	echo "Handhelds: $(field handheld "$1" | paste -s -d ' ' -)"
	if grep -q '^board ' "$1"; then
		sed -n 's/^board /Board: /p' "$1"
	else
		echo "Board: every board"
	fi
	echo "ZyperOS: $(field version "$1" | sed 's/ / to /')"
	echo "Ends: $(field ends "$1")"
	echo "Time: $(((limit + 59) / 60)) min at most ($limit seconds)"
	sed -n 's/^changes /Changes: /p' "$1"
	! grep -q '^at-start$' "$1" || echo "Runs at each start"
	echo "Id: $(field id "$1")"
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
	{
		show_test "$TMP/list" "$TMP/script"
		printf '\nType the item number to sign: '
	} > /dev/tty
	read -r typed < /dev/tty || typed=
	[ "$typed" = "$item" ] || die "not signed: the item's number is $item"

	sh "$ROOT/tools/update-key.sh" sign "$TMP/list" "$TMP/signed" "$key" > /dev/null
	cat "$TMP/script" >> "$TMP/signed"
	read_file verify "$TMP/signed" "$PUBDIR"
	mv "$TMP/signed" "$out"
	echo "signed $out"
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
trap 'rm -rf "$TMP"' EXIT
case $1 in
sign) sign "$2" "$3" "$4" "${5:-}" ;;
show) show "$2" ;;
esac
