#!/bin/sh
# Whether each line of a kernel config fragment came out in the config the
# kernel is built with:
#
#   sh kernel-fragment-check.sh MADE_CONFIG FRAGMENT
#
# merge_config.sh puts the lines in, and olddefconfig then drops, without a
# word, what its other options do not allow: an option whose dependency is
# missing, or the member of a choice whose old one is still on. The build
# stops here (external.mk) and does not make an image without them.
set -eu
MADE=${1:?usage: kernel-fragment-check.sh MADE_CONFIG FRAGMENT}
FRAGMENT=${2:?usage: kernel-fragment-check.sh MADE_CONFIG FRAGMENT}
[ -s "$MADE" ] && [ -s "$FRAGMENT" ] || { echo "kernel-fragment-check: no $MADE or no $FRAGMENT" >&2; exit 1; }
awk -v frag="$FRAGMENT" '
	function name(l) { sub(/^# /, "", l); sub(/[= ].*/, "", l); return l }
	function off(l) { return l ~ /^# CONFIG_[A-Za-z0-9_]+ is not set$/ }
	FNR == 1 { f++ }
	!(/^CONFIG_/ || off($0)) { next }
	f == 1 { if (!off($0)) made[name($0)] = $0; next }
	{ n++; k = name($0) }
	{ has = (k in made) ? made[k] : "# " k " is not set" }
	off($0) ? k in made : has != $0 {
		print "kernel-fragment-check: " frag " asks for \"" $0 "\", the kernel has \"" has "\"" > "/dev/stderr"
		bad = 1
	}
	END { if (!n) { print "kernel-fragment-check: no line in " frag > "/dev/stderr"; bad = 1 }; exit bad }
' "$MADE" "$FRAGMENT"
