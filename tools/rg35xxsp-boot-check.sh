#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RG35XX SP's boot script, run the way U-Boot runs it: the handful of
# commands the script uses are stubbed, the slot's files come from a made-up
# card, and a boot is where the script stops (in U-Boot it transfers control
# and never comes back). No board is needed, which is the only way this script
# gets run at all here.
#
# What it holds: the prelude reads rg35xxsp-boot.txt from the card's boot
# partition and picks one of the two panel device trees (plus by default, v2
# when the file says so); a slot with its files loads and boots. A slot that
# does not start is refused-start-check.sh's, for every board.
#
#   tools/rg35xxsp-boot-check.sh [SCRIPT]
#
# SCRIPT is another copy of the script to run instead (a boot.scr's own text,
# dumped with `tail -c +65`), so what the card carries can be checked too.
#
# The stubs are exactly the script's vocabulary: setenv, run, load, unlz4,
# setexpr, mw.b, setexpr.l and mw.l on port H's registers, env import, booti,
# and sh's test/echo/if. A command the script gains that
# this does not know makes the run fail loudly, never pass.
set -u
cd "$(dirname "$0")/.."
BOARD=plastron/buildroot/board/rg35xxsp
SCRIPT=${1:-$BOARD/boot-slot.cmd}
[ -f "$SCRIPT" ] || { echo "check-rg35xxsp-boot: no $SCRIPT" >&2; exit 1; }
SCRIPT=$(cd "$(dirname "$SCRIPT")" && pwd)/$(basename "$SCRIPT")
PRELUDE=$BOARD/boot-prelude.cmd
[ -f "$PRELUDE" ] || { echo "check-rg35xxsp-boot: no $PRELUDE" >&2; exit 1; }
PRELUDE=$(cd "$(dirname "$PRELUDE")" && pwd)/$(basename "$PRELUDE")

fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# stage DIR FILE...: a card with those files in it, empty
stage() {
	d=$1
	shift
	mkdir -p "$d"
	for f in "$@"; do
		mkdir -p "$d/$(dirname "$f")"
		: > "$d/$f"
	done
}

# dry CARD SLOT: run the script as U-Boot would, bootstate's slot in place.
# The prelude runs first, unless SCRIPT is a whole boot.scr, which carries it.
dry() {
	(
		set +u
		cd "$1" || exit 1
		CARD=$(pwd)
		slot=$2
		case $slot in
		a) zy_part=2 ;;
		b) zy_part=4 ;;
		esac
		trial=0
		zy_panel= zy_dtb=
		zy_theme='zytheme=- zyzone=- zylang=- zybright=-'
		devtype=mmc devnum=0 distro_bootpart=1
		kernel_comp_addr_r=0x44000000 kernel_addr_r=0x40200000
		ramdisk_addr_r=0x4FF00000 fdt_addr_r=0x4FA00000
		filesize=0
		MEM=$T/mem
		rm -rf "$MEM"
		mkdir -p "$MEM"
		setenv() {
			if [ $# -eq 1 ]; then unset "$1"; return 0; fi
			eval "$1=\$2"
		}
		load() {
			if [ -f "$CARD$4" ]; then
				filesize=$(wc -c < "$CARD$4" | tr -d ' ')
				cp "$CARD$4" "$MEM/$3"
				echo "load $4 ($filesize bytes)"
				return 0
			fi
			echo "load $4: no such file"
			return 1
		}
		unlz4() { echo "unlz4 $1 -> $2 (at most $3)"; return 0; }
		# setexpr NAME A + B, B in hex as U-Boot takes it; an address stays ADDR+N, for mw.b
		setexpr() {
			[ "$3" = + ] || exit 9
			case $2 in
			0x*) eval "$1=$2+$4" ;;
			*) eval "$1=$(($2 + $4))" ;;
			esac
		}
		mw_b() { # ADDR+N 0a: a line's end right behind a file of N bytes
			[ "$2" = 0a ] && [ "${1#*+}" = "$(wc -c < "$MEM/${1%+*}" | tr -d ' ')" ] || exit 9
			echo >> "$MEM/${1%+*}"
		}
		# Port H's registers, where the memory's pins are, as made-up memory: the
		# data register answers $STRAP only while the four pins are inputs, pulled up
		reg() { cat "$MEM/reg-$(printf %x "$1")" 2>/dev/null || echo "$2"; }
		peek() {
			case $(($1)) in
			$((0x0300b10c)))
				if [ $(($(peek 0x0300b0fc) & 0xff000000 | $(peek 0x0300b100) & 0xf0f)) -eq 0 ] &&
					[ $(($(peek 0x0300b118) & 0x33f000)) -eq $((0x115000)) ]; then
					echo $((${STRAP:-0x5c0} | 0x3))
				else
					echo 3
				fi ;;
			$((0x0300b0fc))) reg 0x0300b0fc $((0x77777722)) ;;
			$((0x0300b100))) reg 0x0300b100 $((0x77777777)) ;;
			$((0x0300b118))) reg 0x0300b118 $((0x00222005)) ;;
			*) echo "a register the check does not know: $1" >&2; exit 9 ;;
			esac
		}
		# U-Boot's own: a number is hex, with 0x or without, and so is the result
		num() { case $1 in \**) peek "${1#\*}" ;; 0x*) echo $(($1)) ;; *) echo $((0x$1)) ;; esac; }
		setexpr_l() {
			name=$1
			v=$(num "$2") || exit 9
			case ${3:-} in
			'') ;;
			'&') v=$((v & $(num "$4"))) ;;
			'|') v=$((v | $(num "$4"))) ;;
			*) exit 9 ;;
			esac
			eval "$name=$(printf %x "$v")"
		}
		mw_l() {
			case $1 in 0x0300b0fc | 0x0300b100 | 0x0300b118) ;; *) exit 9 ;; esac
			num "$2" > "$MEM/reg-$(printf %x "$1")"
		}
		# env import -t -r ADDR LEN: the KEY=VALUE lines at ADDR, as U-Boot's, with
		size() { [ -f "$CARD$3" ]; }
		# env import -t -r ADDR LEN VAR...: KEY=VALUE lines at ADDR, as U-Boot's
		# Windows' line ends too (what -r does to the text: plastron/scripts/ubootsh.py)
		env() {
			case $1 in
			import)
				[ "$2 $3" = "-t -r" ] && [ "$5" = "$(wc -c < "$MEM/$4" | tr -d ' ')" ] || exit 9
				echo "env import -t -r $4 $5"
				addr=$4
				shift 5
				tr -d '\r' < "$MEM/$addr" > "$MEM/text"
				while IFS= read -r line; do
					case $line in
					'' | '#'*) continue ;;
					esac
					case $line in
					*=*)
						k=${line%%=*}
						if [ $# -gt 0 ]; then
							allow=0
							for w in "$@"; do [ "$w" = "$k" ] && allow=1; done
							[ $allow -eq 1 ] || continue
						fi
						setenv "$k" "${line#*=}" ;;
					esac
				done < "$MEM/text"
				;;
			*) return 1 ;;
			esac
		}
		booti() {
			echo "port H $(printf '%x %x %x' "$(peek 0x0300b0fc)" "$(peek 0x0300b100)" "$(peek 0x0300b118)")"
			echo "booti $1 $2 $3"
			echo "bootargs $bootargs"
			exit 0
		}
		run() {
			eval "v=\$$1"
			eval "$v"
		}
		if ! grep -q 'rg35xxsp-boot.txt' "$SCRIPT"; then
			sed -E 's/(mw|setexpr)\.([bl])/\1_\2/g' "$PRELUDE" > "$MEM/prelude" # a dot is no letter of a name in sh
			. "$MEM/prelude"
		fi
		sed -E 's/(mw|setexpr)\.([bl])/\1_\2/g' "$SCRIPT" > "$MEM/script"
		. "$MEM/script"
		echo "no boot"
	)
}

expect() { # LABEL OUTPUT PATTERN...
	what=$1 out=$2
	shift 2
	for p in "$@"; do
		case $out in
		*"$p"*) ;;
		*) bad "$what: no '$p'"; echo "$out" | sed 's/^/       /'; return 1 ;;
		esac
	done
	ok "$what"
}

# 1. Slot a whole, and no rg35xxsp-boot.txt: the default panel, plus, and its
# device tree
D=$T/good
stage "$D" a/Image a/Image.lz4 a/initramfs.cpio.gz a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb b/Image
out=$(dry "$D" a)
expect "a card with no boot text gets the plus panel's device tree" "$out" \
	"load /rg35xxsp-boot.txt: no such file" \
	"load /a/Image.lz4" "unlz4 0x44000000 -> 0x40200000" "load /a/initramfs.cpio.gz" "load /a/rg35xxsp.dtb" \
	"zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti 0x40200000 0x4FF00000:"
case $out in
*"no boot"*) bad "a whole slot a boots at the first try" ;;
*) ok "a whole slot a boots at the first try" ;;
esac

# The memory's pins on the kernel's line, and port H as it was before
for s in 5c0 580; do
	out=$(STRAP=0x$s; dry "$D" a)
	expect "the memory's pins, $s, on the kernel's line, and port H as it was" "$out" \
		" zystrap=$s" "port H 77777722 77777777 222005"
done

# 2. rg35xxsp-boot.txt: the prelude loads it and imports it, and zy_panel=v2
# loads the v2 panel's device tree
D=$T/v2
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb \
	b/Image b/rg35xxsp.dtb b/rg35xxsp-v2panel.dtb
printf '%s\n' '#zy_panel=plus' 'zy_panel=v2' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "zy_panel=v2 on the card loads the v2 panel's device tree" "$out" \
	"load /rg35xxsp-boot.txt" "env import -t -r 0x40200000" \
	"load /a/rg35xxsp-v2panel.dtb" "zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti"
case $out in
*"load /a/rg35xxsp.dtb"*) bad "zy_panel=v2 does not keep the plus panel's tree" ;;
*) ok "zy_panel=v2 does not keep the plus panel's tree" ;;
esac

# 3. An explicit plus, and a name the card does not know, are the plus panel's
# device tree
D=$T/plus
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb
printf '%s\n' 'zy_panel=plus' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "zy_panel=plus on the card loads the plus panel's device tree" "$out" \
	"load /a/rg35xxsp.dtb" "booti"

D=$T/unknown
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb
printf '%s\n' 'zy_panel=nonsense' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "an unknown zy_panel is the plus panel" "$out" \
	"load /a/rg35xxsp.dtb" "booti"

# 4. Carried handheld: zy_handheld=rg35xxplus boots rg35xxplus.dtb with
# zyperos.handheld=rg35xxplus when the slot has it, and falls back otherwise
D=$T/plus_hh
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb a/rg35xxplus.dtb
printf '%s\n' 'zy_handheld=rg35xxplus' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "zy_handheld=rg35xxplus loads rg35xxplus.dtb and passes handheld arg" "$out" \
	"load /a/rg35xxplus.dtb" "zyperos.handheld=rg35xxplus" "booti"

D=$T/plus_missing
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb
printf '%s\n' 'zy_handheld=rg35xxplus' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "missing carried dtb falls back to sp dtb" "$out" \
	"load /a/rg35xxsp.dtb" "booti"
case $out in
*"zyperos.handheld="*) bad "missing carried dtb does not set zyperos.handheld" ;;
*) ok "missing carried dtb does not set zyperos.handheld" ;;
esac

if [ $fails -gt 0 ]; then
	echo "check-rg35xxsp-boot: $fails failed"
	exit 1
fi
echo "check-rg35xxsp-boot: all passed"
