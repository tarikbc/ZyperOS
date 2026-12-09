#!/bin/sh
# The squashfs root's file order for mksquashfs's -sort, made from a board's
# list of what its boot reads (board/<board>/boot-order.txt), as the image is
# packed (external.mk):
#
#   sh boot-sort.sh TARGET_DIR LIST READELF [skip-missing] > SORT
#
# The list names the boot's files in the order it reads them. Each is placed
# where the list has it, and after a program or a library come the libraries
# it loads that are not placed yet: its NEEDED, each resolved in TARGET_DIR's
# /lib and /usr/lib to the file its link leads to, depth first, as the loader
# maps them. "needs PATH" places PATH's libraries alone: a program the boot
# runs from the card (the launcher, Diatom), whose copy in the image
# (usr/share/zyperos/card) is not what the boot reads. "maybe PATH" is a file
# only some builds have (a release takes S50dropbear out, board/px2/
# post-build.sh), placed where it is there.
#
# Made at each build, not written by hand: a list of library files went stale
# with every version a library changed to (Mesa's libgallium-<version>.so),
# and it never had the libraries a library loads, so libbz2 (FreeType's) and
# liblzma (the launcher's and Diatom's) were read from wherever the image
# kept them, away from the rest of the boot. A path the list names that the
# image does not have stops the build, where a hand-kept list said nothing;
# with skip-missing it is left out instead, for a system that has only part
# of what the list names (the base system without ZyperOS, make base).
set -eu
TARGET_DIR=${1:?usage: boot-sort.sh TARGET_DIR LIST READELF [skip-missing]}
LIST=${2:?usage: boot-sort.sh TARGET_DIR LIST READELF [skip-missing]}
READELF=${3:?usage: boot-sort.sh TARGET_DIR LIST READELF [skip-missing]}
MISSING=${4:-}

placed=' '
prio=32767

# mksquashfs packs a higher priority first
put() {
	case $placed in *" $1 "*) return 0 ;; esac
	placed="$placed$1 "
	echo "$1 $prio"
	prio=$((prio - 1))
}

# A soname as the file it is, relative to TARGET_DIR
lib() {
	for d in lib usr/lib; do
		if [ -e "$TARGET_DIR/$d/$1" ]; then
			p=$(readlink -f "$TARGET_DIR/$d/$1")
			echo "${p#"$TARGET_DIR"/}"
			return 0
		fi
	done
	echo "boot-sort: $1, which $2 loads, is not in the image" >&2
	return 1
}

# A file's libraries, and theirs
libs() {
	for n in $("$READELF" -d "$TARGET_DIR/$1" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
		r=$(lib "$n" "$1")
		case $placed in *" $r "*) continue ;; esac
		put "$r"
		libs "$r"
	done
}

while read -r path more; do
	case $path in '' | '#'*) continue ;; esac
	only= maybe=
	case $path in
	needs) only=1 path=$more ;;
	maybe) maybe=1 path=$more ;;
	esac
	# A * in a path stands for a part that changes with a version (the
	# kernel's, in lib/modules/*/): each file it matches, in name order
	for g in "$TARGET_DIR"/$path; do
		if [ ! -e "$g" ]; then
			[ -n "$maybe" ] || [ "$MISSING" = skip-missing ] && continue
			echo "boot-sort: $LIST names $path, which is not in the image" >&2
			exit 1
		fi
		f=$(readlink -f "$g")
		f=${f#"$TARGET_DIR"/}
		[ -n "$only" ] || put "$f"
		if [ "$(head -c 4 "$TARGET_DIR/$f" | tr -d '\177')" = ELF ]; then
			libs "$f"
		fi
	done
done < "$LIST"
