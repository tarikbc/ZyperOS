#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# i18n-rule-check.sh: the rule that writes src/i18n_tables.c, as each makefile
# that has it says it, run by this computer's make in a folder of its own. The
# tables are not in git, so a file of res/strings that goes (a change of
# branch) must have them written again: the launcher would show wrong words
# with the IDs of one branch and the tables of another. And with nothing
# changed they are not written again.
cd "$(dirname "$0")/.." || exit 1
REPO=$PWD
MAKE=${MAKE:-make}
unset MAKEFLAGS MFLAGS MAKELEVEL
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
fails=0
ck() { if [ "$1" = 0 ]; then echo "  ok    $2"; else echo "  FAIL  $2"; fails=$((fails + 1)); fi; }
current() { $MAKE -q src/i18n_tables.c > /dev/null 2>&1; }
run() { $MAKE src/i18n_tables.c > log 2>&1 || { cat log; false; }; }
# Every time in the past, the tables' a minute after the rest: no row waits
# for the clock to move on
age() {
	touch -t 202001010000 res/strings/*.txt tools/i18n.py
	touch -t 202001010000 res/strings
	touch -t 202001010001 src/i18n_tables.c
}

for mk in Makefile mk/native.mk mk/cross.mk; do
	D=$T/$(basename "$mk")
	mkdir -p "$D/src" "$D/tools" "$D/res" && cd "$D" || exit 1
	cp -R "$REPO/res/strings" res/ && cp "$REPO/tools/i18n.py" tools/ || exit 1
	{
		echo 'I18N_TABLES := src/i18n_tables.c'
		awk '/^(src\/i18n_tables\.c|\$\(I18N_TABLES\)):.*tools\/i18n\.py/ { on = 1; print; next }
		     on && /^\t/ { print; next } { on = 0 }' "$REPO/$mk"
	} > Makefile
	echo "$mk:"
	[ "$(grep -c 'tools/i18n.py$' Makefile)" -ge 2 ]; ck $? "has the rule"
	run && [ -s src/i18n_tables.c ]; ck $? "the tables written"
	age
	current; ck $? "nothing changed: not written again"
	cp src/i18n_tables.c before
	rm res/strings/wifi.txt
	! current; ck $? "a file gone: they are old"
	run && ! cmp -s before src/i18n_tables.c; ck $? "and written without it"
	age
	cp "$REPO/res/strings/wifi.txt" res/strings/
	run && cmp -s before src/i18n_tables.c; ck $? "the file back: with it again"
	age
	touch res/strings
	run && current; ck $? "the folder's time alone: looked at once, not at each build"
	cd "$REPO" || exit 1
done
[ $fails = 0 ] || { echo "i18n-rule-check: $fails FAILED"; exit 1; }
echo "i18n-rule-check: the tables follow res/strings in every makefile"
