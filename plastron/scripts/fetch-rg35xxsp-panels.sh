#!/bin/sh
# The RG35XX SP's two panel descriptors, fetched from ROCKNIX at one pinned
# commit and checked against sha256 before they are used. They are not in this
# repository: ROCKNIX publishes no licence text for them (board/rg35xxsp/
# README.md says so plainly), so they cannot be committed here. Both build
# paths fetch them through this script: build-rg35xxsp-kernel.sh for the
# kernel alone, and buildroot/external.mk for the card, before the kernel
# embeds them (CONFIG_EXTRA_FIRMWARE names both, relative to external-firmware).
#
#   sh fetch-rg35xxsp-panels.sh DESTDIR
#
# Leaves DESTDIR/panels/anbernic,rg35xx-plus-panel.panel and
# DESTDIR/panels/anbernic,rg35xx-sp-v2-panel.panel. Downloads are cached in
# PANEL_CACHE (default ${TMPDIR:-/tmp}/plastron/rg35xxsp-panels/dl), and every
# use, cached or fresh, is checked: a file that is not the bytes pinned below
# stops the build with the expected and actual hashes printed. Nothing is
# retried or accepted because it was there already.
set -eu
LC_ALL=C
export LC_ALL

COMMIT=e1ccfe503e722df800d8d5cc47280d4f9916739b
PANELS=https://raw.githubusercontent.com/ROCKNIX/distribution/$COMMIT/projects/ROCKNIX/packages/linux-firmware/kernel-firmware/extra-firmware/panels
CACHE=${PANEL_CACHE:-${TMPDIR:-/tmp}/plastron/rg35xxsp-panels/dl}

[ $# = 1 ] && [ -n "$1" ] || { echo "usage: $0 DESTDIR" >&2; exit 2; }
DESTDIR=$1

mkdir -p "$CACHE" "$DESTDIR/panels"

# $1 the file's name in ROCKNIX's folder, $2 its pinned sha256. A download that
# does not match is left in the cache and named, not replaced: whoever gets the
# next run's failure sees the same wrong bytes and the hash they should be.
fetch() {
	_dl=$CACHE/$1
	if [ ! -f "$_dl" ]; then
		wget -q -O "$_dl.part" "$PANELS/$1"
		mv "$_dl.part" "$_dl"
	fi
	_actual=$(sha256sum "$_dl" | cut -d' ' -f1)
	if [ "$_actual" != "$2" ]; then
		echo "fetch-rg35xxsp-panels: $_dl is not ROCKNIX's $1" \
			"at $COMMIT" >&2
		echo "fetch-rg35xxsp-panels: expected sha256 $2, got $_actual" >&2
		exit 1
	fi
	cp "$_dl" "$DESTDIR/panels/$1"
}

fetch anbernic,rg35xx-plus-panel.panel \
	9aaee6fe776a45cc83596bc8df76184c2f3fba8be1b551b2b8224b5bc347afaa
fetch anbernic,rg35xx-sp-v2-panel.panel \
	2251794f1454376faac2c50438a517c1ef76501509b6f4d505a2c5d64bcf6e4f
