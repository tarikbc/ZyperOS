#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A start U-Boot refuses, on the boards whose boot.scr has the loop of
# board/zyperos/start-tries.cmd: their whole script, put together as
# post-image-slots.sh does it, run with stand-ins for U-Boot's commands on a
# made-up boot partition. booti here refuses what U-Boot's refuses (a kernel
# that is none, a device tree fdt apply gave up on) and comes back; on a good
# pair it is where the script stops.
#
# What it holds: a good slot starts at once and nothing is written; a slot
# that does not start is tried twice, then the other slot starts, with its own
# root and slot on the kernel's line. Files that U-Boot read and refused
# (one damaged, a tree the panel's overlay cannot go on) say so in
# bootstate.txt, on trial or not: that slot fell. Files that did not load are
# for this start only, nothing written: the next one tries the slot again, and
# a trial's third start goes back as it does for any system that never came up.
# Never one slot's kernel on the other slot's root; with no system in the other
# slot, or neither that starts, or on a slot a fallback chose, the handheld
# turns off and never ends at U-Boot's prompt with a prompt's dark screen.
#
#   tools/refused-start-check.sh [BOARD...]
set -u
cd "$(dirname "$0")/.." || exit 1
B=$(pwd)/plastron/buildroot/board
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
if [ $# = 0 ]; then # every board, each on its own
	for BOARD in px2 r36s g350 qemu; do sh tools/refused-start-check.sh $BOARD > "$T/$BOARD" 2>&1 || : > "$T/bad" & done
	wait
	cat "$T/px2" "$T/r36s" "$T/g350" "$T/qemu"
	[ ! -e "$T/bad" ]
	exit
fi
fails=0 n=0

# start CARD: the board's script, as U-Boot would run it on that partition
start() {
	(
		CARD=$1 MEM=$T/mem
		rm -rf "$MEM"
		mkdir -p "$MEM"
		devtype=mmc devnum=0 distro_bootpart=1 scriptaddr=script fdtcontroladdr=control
		kernel_addr_r=kernel fdt_addr_r=tree filesize=0
		zy_panel= zy_clone= zy_board= zy_board_id= zy_own_board= zy_light= zy_audio= zy_charge= zy_reset= zy_handheld=
		zy_pmicrst= zy_panel_default= zy_off=
		echo 'tree of the machine' > "$MEM/control"
		setenv() { k=$1; shift; eval "$k=\$*"; }
		kernels=0
		load() { # DEV PART ADDR PATH
			[ -f "$CARD$4" ] || return 1
			# UNREAD: which of the slot b kernel's reads the card fails
			if [ "$4" = /b/Image ]; then
				kernels=$((kernels + 1))
				case " ${UNREAD:-} " in *" $kernels "*) return 1 ;; esac
			fi
			cp "$CARD$4" "$MEM/$3"
			filesize=$(wc -c < "$MEM/$3" | tr -d ' ')
		}
		size() { [ -f "$CARD$3" ]; }
		setexpr() { case $2 in *[!0-9]*) eval "$1=\"$2$3$4\"" ;; *) eval "$1=\$(($2 $3 $4))" ;; esac; } # an address stays a name
		itest() { case $2 in -ge) [ "$1" -ge "$3" ] ;; *) [ "$1" "$2" "$3" ] ;; esac; }
		env() {
			case $1 in
			import)
				shift 2
				crlf=
				if [ "$1" = -r ]; then crlf=1; shift; fi
				head -c "$2" "$MEM/$1" > "$MEM/text"; shift 2
				# -r: a line's end as Windows writes it is one too; without it that mark stays in the
				# value. As many old bytes stay behind the text, and a last line with no end gets them
				if [ -n "$crlf" ]; then
					perl -0777 -pe '$o = $_; s/\r\n/\n/g; $_ .= (split /\n/, substr($o, length))[0] // "" unless /\n\z/' "$MEM/text" > "$MEM/short"
					mv "$MEM/short" "$MEM/text"
				fi
				while IFS='=' read -r k v || [ -n "$k" ]; do
					case $k in '' | '#'*) continue ;; esac
					[ $# = 0 ] || case " $* " in *" $k "*) ;; *) continue ;; esac
					eval "$k=\$v"
				done < "$MEM/text" ;;
			export)
				at=$3; shift 3
				for k in "$@"; do eval "echo \"$k=\$$k\""; done > "$MEM/$at"
				filesize=$(wc -c < "$MEM/$at" | tr -d ' ') ;;
			*) exit 9 ;;
			esac
		}
		fatwrite() { cp "$MEM/$3" "$CARD$4"; echo "wrote $4"; }
		zypmicrst() { :; }
		fdt() {
			case $1 in
			addr) at=$2 ;;
			# U-Boot takes the tree's magic away when an overlay did not go on
			apply) case $(cat "$MEM/$at") in *nosymbols*) echo damaged > "$MEM/$at"; return 1 ;; esac ;;
			esac
		}
		booti() {
			case $(cat "$MEM/$1") in kernel*) ;; *) echo "refused: no kernel"; return 1 ;; esac
			case $(cat "$MEM/$3") in tree*) ;; *) echo "refused: no tree"; return 1 ;; esac
			echo "started $(cat "$MEM/$1"), $(cat "$MEM/$3"), $bootargs"
			exit 0
		}
		run() { eval "eval \"\$$1\""; }
		poweroff() { echo "turned off"; exit 0; }
		md_l() { :; }
		mw_b() { # ADDR+N 0a: a line's end right behind a file of N bytes
			[ "$2" = 0a ] && [ "${1#*+}" = "$(wc -c < "$MEM/${1%+*}" | tr -d ' ')" ] || exit 9
			echo >> "$MEM/${1%+*}"
		}
		mw_l() { # the RK3326's I2C0: a start, then 0x20, 0xf4 and 0x21 sent is the RK817's power-off
			case "$1 $2" in
			"ff180000 9") I2C=start ;;
			"ff180100 21f440" | "ff180000 1") I2C="$I2C $2" ;;
			"ff180010 3") [ "$I2C" != "start 21f440 1" ] || poweroff ;;
			esac
		}
		. "$T/boot.cmd"
		echo "AT THE PROMPT"
	) 2>&1
}

# card DIR STATE: both slots whole, bootstate.txt as said
card() {
	rm -rf "$1"
	mkdir -p "$1/a" "$1/b" "$1/overlays"
	for s in a b; do
		echo "kernel $s" > "$1/$s/Image"
		[ -z "$DTB" ] || echo "tree $s" > "$1/$s/$DTB"
	done
	echo overlay > "$1/overlays/panel-4.dtbo"
	echo overlay > "$1/overlays/panel-0.dtbo"
	# shellcheck disable=SC2086 # a word a line
	printf '%s\n' $2 > "$1/bootstate.txt"
}

is() { # WHAT OUTPUT PATTERN...: each is there; one with ! in front is not
	what=$1 out=$2
	shift 2
	n=$((n + 1))
	for p in "$@"; do
		case $p in
		!*) case $out in *"${p#!}"*) ;; *) continue ;; esac ;;
		*) case $out in *"$p"*) continue ;; esac ;;
		esac
		echo "  FAIL $BOARD: $what: '$p'"
		echo "$out" | sed 's/^/       /'
		fails=$((fails + 1))
		return
	done
}

for BOARD; do
	P=$B/$BOARD/boot-prelude.cmd TAIL=$B/$BOARD/boot-slots.cmd
	[ -f "$TAIL" ] || TAIL=$B/zyperos/boot-slots.cmd
	grep -q '^setenv zy_off ' "$P" || { echo "  FAIL $BOARD: its prelude does not say how it turns off"; fails=$((fails + 1)); continue; }
	cat "$P" "$B/zyperos/bootstate.cmd" "$B/zyperos/start-tries.cmd" "$TAIL" "$B/zyperos/start-refused.cmd" |
		sed -e 's/mw\.l/mw_l/g' -e 's/mw\.b/mw_b/g' -e 's/md\.l/md_l/g' > "$T/boot.cmd" # a dot is no letter of a name in sh
	DTB=$(sed -n 's/^setenv zy_dtb \(..*\)$/\1/p' "$P" | head -1)
	ROOT=$(sed -n 's/^setenv zy_root //p' "$P")
	C=$T/card
	KEPT='slot=b trial=0 try=0 fell=- a=1.1.2 b=1.1.3'
	NEW='slot=b trial=1 try=0 fell=- a=1.1.2 b=1.1.3'

	card "$C" "$KEPT"
	is "a good slot starts at once" "$(start "$C")" "started kernel b" "root=${ROOT}4 " "zyperos.slot=b" "!zyperos.once" "!did not start" "!wrote"
	card "$C" "$NEW"
	is "a good new system starts on trial, its start counted" "$(start "$C"; cat "$C/bootstate.txt")" "started kernel b" "zyperos.trial=1" "try=1" "fell=-"

	for how in "no kernel" "a damaged kernel" "no tree" "a damaged tree" "a tree with no symbols"; do
		[ -n "$DTB" ] || case $how in *tree*) continue ;; esac
		for state in "$KEPT" "$NEW"; do
			card "$C" "$state"
			case $how in
			"no kernel") rm "$C/b/Image" ;;
			"a damaged kernel") echo junk > "$C/b/Image" ;;
			"no tree") rm "$C/b/$DTB" ;;
			"a damaged tree") echo junk > "$C/b/$DTB" ;;
			"a tree with no symbols")
				# only a board that lays an overlay on its tree
				grep -q 'fdt apply' "$TAIL" || continue
				echo "tree b nosymbols" > "$C/b/$DTB"
				case $BOARD in r36s) echo 'zy_panel=4' > "$C/r36s-boot.txt" ;; esac ;;
			esac
			case $state in *trial=1*) on="on trial" ;; *) on="kept" ;; esac
			case $how:$on in
			no\ *:kept) is "$how in a slot $on: twice, then the other one, for this start only" "$(start "$C"; cat "$C/bootstate.txt")" \
				"slot b did not start (first)" "slot b did not start (again)" "started kernel a" "root=${ROOT}2 " "zyperos.slot=a zyperos.trial=0" \
				"zyperos.once=1" "!wrote" "slot=b" "fell=-" "a=1.1.2" "b=1.1.3" "!PROMPT" ;;
			no\ *) is "$how in a slot $on: twice, then the other one, the trial goes on" "$(start "$C"; cat "$C/bootstate.txt")" \
				"slot b did not start (first)" "slot b did not start (again)" "started kernel a" "root=${ROOT}2 " "zyperos.slot=a zyperos.trial=0" \
				"zyperos.once=1" "slot=b" "trial=1" "try=1" "fell=-" "a=1.1.2" "b=1.1.3" "!PROMPT"
				start "$C" > /dev/null
				is "$how in a slot $on: the third start goes back for good" "$(start "$C"; cat "$C/bootstate.txt")" \
					"started kernel a" "!did not start" "!zyperos.once" "slot=a" "trial=0" "try=0" "fell=b" ;;
			*) is "$how in a slot $on: twice, then the other one" "$(start "$C"; cat "$C/bootstate.txt")" \
				"slot b did not start (first)" "slot b did not start (again)" "started kernel a" "root=${ROOT}2 " "zyperos.slot=a zyperos.trial=0" \
				"!zyperos.once" "slot=a" "trial=0" "try=0" "fell=b" "a=1.1.2" "b=1.1.3" "!PROMPT" ;;
			esac
			[ -z "$DTB" ] || is "$how in a slot $on: the other slot's own tree" "$(start "$C")" "tree a"
		done
	done

	# The player's switch for plain starts (r36s-boot.txt): that word alone, on
	# the kernel's line once, whatever else the card says; anything else, the
	# line's own comment and a damaged file start as a card without it
	if [ "$BOARD" = r36s ]; then
		card "$C" "$KEPT"
		plainly=$(start "$C")
		cp "$B/r36s/r36s-boot.txt" "$C/"
		is "the card's own file as it comes" "$([ "$(start "$C")" = "$plainly" ] || echo differs)" "!differs"
		sed 's/^#zy_start=/zy_start=/' "$B/r36s/r36s-boot.txt" > "$C/r36s-boot.txt"
		is "zy_start=plain, its # taken off" "$(start "$C")" "started kernel b" " zyperos.start=plain " "watchdog.open_timeout=60" "!start=plain zyperos.start"
		printf 'zy_args=ro rootwait\nzy_start=plain\nzy_clone=ss2601\n' > "$C/r36s-boot.txt"
		mkdir -p "$C/overlays"
		echo overlay > "$C/overlays/clone-ss2601.dtbo"
		echo "tree y" > "$C/b/rk3326-gameconsole-r36s-y3506-zyperos.dtb"
		is "zy_start=plain beside a clone and a line of the card's own" "$(start "$C")" "started kernel b" " ro rootwait zyperos.start=plain zyusbrole=pin "
		printf 'zy_args=ro rootwait\r\n\r\nzy_start=plain\r\n#zy_audio=SPK\r\n' > "$C/r36s-boot.txt"
		is "zy_start=plain in a file that Windows wrote" "$(start "$C")" "started kernel b" " ro rootwait zyperos.start=plain " "!$(printf '\r')"
		printf 'zy_args=ro rootwait\r\n#zy_audio=SPK\r\nzy_start=plain' > "$C/r36s-boot.txt"
		is "the same with no line end behind the last word" "$(start "$C")" "started kernel b" " ro rootwait zyperos.start=plain " "!$(printf '\r')"
		printf 'zy_args=ro rootwait\nzy_start=plain' > "$C/r36s-boot.txt"
		is "a file with no line end behind the last word" "$(start "$C")" "started kernel b" " ro rootwait zyperos.start=plain "
		for v in zy_start= zy_start=fast zy_start=Plain zy_start=plain2 zy_start zy_star=plain '#zy_start=plain'; do
			printf '%s\n' "$v" > "$C/r36s-boot.txt"
			is "$v: as without it" "$([ "$(start "$C")" = "$plainly" ] || echo differs)" "!differs"
		done
	fi

	# a card that reads badly now and then, its files whole
	card "$C" "$KEPT"
	is "a kernel not read once: the slot, at the second try" "$(UNREAD=1 start "$C"; cat "$C/bootstate.txt")" \
		"slot b did not start (first)" "started kernel b" "root=${ROOT}4 " "!zyperos.once" "!wrote" "slot=b" "fell=-"
	is "a kernel not read twice: the other slot" "$(UNREAD='1 2' start "$C"; cat "$C/bootstate.txt")" \
		"started kernel a" "root=${ROOT}2 " "zyperos.slot=a" "zyperos.once=1" "!wrote" "slot=b" "fell=-"
	is "and the slot again at the next start" "$(start "$C")" "started kernel b" "root=${ROOT}4 " "zyperos.slot=b" "!did not start"
	card "$C" "$KEPT"
	echo junk > "$C/b/Image"
	for UNREAD in 1 2; do
		is "refused once and not read once (try $UNREAD): for this start only" "$(start "$C"; cat "$C/bootstate.txt")" \
			"started kernel a" "zyperos.slot=a" "zyperos.once=1" "!wrote" "slot=b" "fell=-"
	done
	UNREAD=

	card "$C" "slot=a trial=0 try=0 fell=- a=1.1.3 b=1.1.2"
	echo junk > "$C/a/Image"
	is "slot a does not start: slot b does" "$(start "$C"; cat "$C/bootstate.txt")" "started kernel b" "root=${ROOT}4 " "fell=a" "slot=b"
	card "$C" "slot=a trial=0 try=0 fell=- a=1.1.3 b=1.1.2"
	rm "$C/a/Image"
	is "slot a does not load: slot b, for this start" "$(start "$C"; cat "$C/bootstate.txt")" "started kernel b" "root=${ROOT}4 " "zyperos.slot=b" "zyperos.once=1" "!wrote" "fell=-" "slot=a"
	card "$C" "slot=a trial=0 try=0 fell=b a=1.1.2 b=1.1.3"
	is "a slot a fallback chose, not read: off, never the one that fell" "$(rm "$C/a/Image"; start "$C"; cat "$C/bootstate.txt")" \
		"slot a did not start (again)" "turned off" "!started" "!slot b" "!wrote" "slot=a" "fell=b"
	card "$C" "slot=a trial=0 try=0 fell=- a=1.1.3 b=-"
	rm "$C/a/Image"
	is "no system in the other slot: off, nothing written" "$(start "$C"; cat "$C/bootstate.txt")" "turned off" "!started" "!PROMPT" "!wrote" "slot=a"
	card "$C" "$KEPT"
	rm "$C/a/Image" "$C/b/Image"
	is "neither loads: off, nothing written" "$(start "$C"; cat "$C/bootstate.txt")" "slot b did not start (again)" "slot a did not start (other)" "turned off" "!started" "!PROMPT" "!wrote" "slot=b" "fell=-"
	card "$C" "$NEW"
	echo junk > "$C/a/Image"
	echo junk > "$C/b/Image"
	is "neither starts: off" "$(start "$C")" "slot b did not start (again)" "slot a did not start (other)" "turned off" "!started" "!PROMPT"
	is "and off again at the next start, no slot after slot" "$(start "$C")" "slot a did not start (again)" "turned off" "!slot b" "!PROMPT"
	# the third start of a trial, which goes back, on a card whose old system is gone too
	card "$C" "slot=b trial=1 try=2 fell=- a=1.1.2 b=1.1.3"
	rm "$C/a/Image"
	is "a trial's third start, the old system gone: off" "$(start "$C"; cat "$C/bootstate.txt")" "slot a did not start (again)" "turned off" "!started" "fell=b"
	card "$C" "$KEPT"
	rm "$C/a/Image" "$C/b/Image"
	is "a U-Boot with no poweroff: no loop, it ends" "$(sed -i.bak 's/^setenv zy_off .*/setenv zy_off none-of-it/' "$T/boot.cmd"; start "$C")" "slot a did not start (other)" "PROMPT"
done
if [ $fails -gt 0 ]; then
	echo "refused-start-check: $fails of $n failed on $*"
	exit 1
fi
echo "refused-start-check: $n cases on $*, all as they should be"
