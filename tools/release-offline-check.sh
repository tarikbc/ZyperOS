#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-release-offline: a build that publishes nothing asks GitHub for
# nothing. tools/release.sh reads origin/main only to say what a published
# release is made from, so a kit or a release that is only built gets past its
# checks with no network, and --publish without one stops before the build.
#
# In a repository of its own with the files those checks read, whose origin
# is a folder that is not there. The stand-in vendor has no cores, which is
# what release.sh looks at next: its word for that is the word that it came
# past the checks. Nothing is built.
set -eu
cd "$(dirname "$0")/.."
ROOT=$PWD
T=$(mktemp -d "${TMPDIR:-/tmp}/zyperos-release-offline.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$T"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
trap 'exit 1' HUP INT TERM
bad=0

mkdir "$T/repo" "$T/vendor"
for f in Makefile config/devices src/device/brick_profile.c \
	installer/src-tauri/Cargo.toml installer/src-tauri/Cargo.lock android/app/build.gradle.kts \
	tools/release.sh tools/release-devices.sh tools/check-version.sh tools/set-version.sh; do
	mkdir -p "$T/repo/$(dirname "$f")"
	cp "$ROOT/$f" "$T/repo/$f"
done
cd "$T/repo"
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE 2>/dev/null || :
git init -q .
git config user.name check
git config user.email check@localhost
git config commit.gpgsign false
git remote add origin "$T/not-there"

# at VERSION: the repository at that version, committed
at() {
	sh tools/set-version.sh "$1" > /dev/null
	git add -A
	git commit -q -m "$1"
}
# row NAME WANTED ARGUMENTS...: release.sh ends with a failure and WANTED in
# what it says
row() {
	name=$1 want=$2
	shift 2
	rc=0
	ZYPEROS_VENDOR=$T/vendor bash tools/release.sh "$@" > "$T/said" 2>&1 < /dev/null || rc=$?
	if [ "$rc" -ne 0 ] && grep -qF "$want" "$T/said"; then
		echo "  ok   $name"
	else
		echo "  BAD  $name: rc $rc, not \"$want\" but:"
		sed 's/^/         /' "$T/said" | tail -5
		bad=1
	fi
}

at 9.9.9-kit.1
row "a kit that is only built comes past its checks with no network" "no cores in $T/vendor/cores" --kit brick
row "a kit that is published stops without one, before the build" "$T/not-there" --kit brick --publish
at 9.9.9
row "a release that is only built comes past its checks too" "no cores in $T/vendor/cores"
row "a release that is published stops without one, before the build" "$T/not-there" --publish

[ $bad = 0 ] || exit 1
echo "ok: tools/release.sh asks GitHub only when it publishes"
DONE=1
