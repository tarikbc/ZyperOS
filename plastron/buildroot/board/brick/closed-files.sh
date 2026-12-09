#!/bin/sh
# The Brick's closed files, as closed-files.txt beside this lists them, for
# the packages that need them (pvr-ge8300, xr829-firmware) and for make
# brick-fetch:
#
#   closed-files.sh verify                  every line well made: five
#                                           fields, a SHA-256, the name on
#                                           the card by its rule, an https
#                                           URL, no name twice
#   closed-files.sh check PACKAGE DIR       each of PACKAGE's files in DIR
#                                           (at its path) has its SHA-256
#   closed-files.sh link PACKAGE PATH DEST  DEST a link to that file's place
#                                           on the card, /boot/closed/<name>
#   closed-files.sh list PACKAGE DIR        the image's list of PACKAGE's
#                                           files, a line each: its size (of
#                                           the file in DIR), its name on the
#                                           card, its SHA-256 and its URL
#
# CLOSED_FILES names another list (ZyperOS's check-brick-closed). Runs in
# the build container and on a Mac (sha256sum or shasum).
set -eu
LIST=${CLOSED_FILES:-$(cd "$(dirname "$0")" && pwd)/closed-files.txt}

sum() { if command -v sha256sum > /dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
die() { echo "closed-files: $*" >&2; exit 1; }
# The list's lines, without its comments and blank lines
rows() { [ -f "$LIST" ] || die "no $LIST"; grep -v '^[[:space:]]*\(#\|$\)' "$LIST"; }
# PACKAGE's lines, each as awk prints `fields` of it; none is an error
of() {
	out=$(rows | awk -v p="$1" "\$1 == p { print $2 }")
	[ -n "$out" ] || die "no files of $1 in $LIST"
	printf '%s\n' "$out"
}

verify() {
	rows | awk '
		function bad(why) { printf "closed-files: line \"%s\": %s\n", $0, why > "/dev/stderr"; failed = 1 }
		{
			if (NF != 5) { bad("not five fields"); next }
			if ($3 !~ /^[0-9a-f]+$/ || length($3) != 64) bad("not a SHA-256")
			name = $2; sub(/.*\//, "", name)
			if ($4 != substr($3, 1, 16) "-" name) bad("its name on the card is not " substr($3, 1, 16) "-" name)
			if ($5 !~ /^https:\/\/[^ ]+$/) bad("not an https URL")
			if (seen[$4]++) bad("its name on the card twice")
			if (path[$1 " " $2]++) bad("its package and path twice")
		}
		END { exit failed }'
}

case ${1:-} in
verify)
	verify
	;;
check)
	[ $# -eq 3 ] || die "check PACKAGE DIR"
	verify
	sums=$(of "$2" '$3 "  " $2')
	printf '%s\n' "$sums" | (cd "$3" && sum -c -) > /dev/null 2>&1 || {
		printf '%s\n' "$sums" | (cd "$3" && sum -c -) 2>&1 | grep -v ': OK$' >&2 || true
		die "$2's files in $3 are not the ones $LIST names"
	}
	;;
link)
	[ $# -eq 4 ] || die "link PACKAGE PATH DEST"
	name=$(of "$2" '$2, $4' | awk -v f="$3" '$1 == f { print $2 }')
	[ -n "$name" ] || die "$3 is not one of $2's files in $LIST"
	ln -sfn "/boot/closed/$name" "$4"
	;;
list)
	[ $# -eq 3 ] || die "list PACKAGE DIR"
	verify
	of "$2" '$2, $4, $3, $5' | while read -r path name sha url; do
		[ -f "$3/$path" ] || die "no $3/$path"
		echo "$(wc -c < "$3/$path" | tr -d ' ') $name $sha $url"
	done
	;;
*)
	die "verify | check PACKAGE DIR | link PACKAGE PATH DEST | list PACKAGE DIR"
	;;
esac
