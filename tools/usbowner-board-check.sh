#!/bin/sh
# check-usbowner's plastron half: on the TrimUI Brick and the Smart Pro, which
# runs the Brick's root, usbrole is the gadget's link's one owner, and nothing
# else in their images writes the USB controller.
#
# Two writers raced on the one controller there: usbgadget's watch on the
# cable's power wrote soft_connect within a second of each change, and ZyperOS
# bound or unbound the gadget within 0.2 s of the same change; a connect in the
# middle of a bind stopped a Brick (2026-12-05). check-usbowner's C half holds
# the launcher and usbdrive to requests; this holds the images:
# 1. no script of theirs writes a UDC file or soft_connect (usbgadget makes
#    the gadget and binds nothing; no watch on the cable's power);
# 2. usbrole is in both images, started by init with respawn after
#    usbgadget's sysinit line (which makes the gadget and says Developer Mode);
# 3. the Brick's /etc/default/usbrole makes it the owner: a port whose role
#    it follows from the Type-C state (PIN=cc, the otg manager's otg_role)
#    or a device for good (ROLE=device), never one it stops on for want of a
#    role switch; the cable's power the AXP2202's USB input usbdrive reads
#    too, and LINK_GADGET the gadget usbgadget makes and usbdrive and ZyperOS
#    use;
# 4. ZyperOS (brick.c) and usbdrive ask it in the folder it owns, and usbrole
#    builds its link job.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
code() { sed -e 's/^[[:space:]]*#.*//' "$1"; }
# A string #define of usbdrive's Brick block (device.h's USBDRIVE_BRICK branch,
# its own #ifdef's inside it passed over)
brickdef() {
	awk -v k="$1" '
		/^#elif defined\(USBDRIVE_BRICK\)/ { on = 1; depth = 0; next }
		!on { next }
		/^#if/ { depth++; next }
		/^#endif/ { if (depth == 0) exit; depth--; next }
		/^#(else|elif)/ { if (depth == 0) exit; next }
		$1 == "#define" && $2 == k { v = $0; sub(/^[^"]*"/, "", v); sub(/".*$/, "", v); print v; exit }
	' $B/package/usbdrive/src/device.h
}

# The overlays the two images take, in their order
overlays() { # board
	sed -n 's/^BR2_ROOTFS_OVERLAY="\(.*\)"$/\1/p' $B/configs/$1_defconfig |
		tr ' ' '\n' | sed -n 's|^\$(BR2_EXTERNAL_PX2_PATH)/||p'
}
for b in brick smartpro; do
	case $b in brick) n=Brick ;; *) n="Smart Pro" ;; esac
	o=$(overlays $b)
	[ -n "$o" ] || { bad "the $n's image has no rootfs overlay in configs/${b}_defconfig"; continue; }
	echo "$o" | grep -qx 'board/brick/rootfs-overlay' ||
		bad "the $n's image does not take the Brick's root (board/brick/rootfs-overlay): this check holds the wrong files"

	# 1. No writer of the controller among the overlays' scripts
	w=
	for d in $o; do
		for f in $(find "plastron/buildroot/$d" -type f 2> /dev/null); do
			head -c 2 "$f" | grep -q '^#!' || continue
			code "$f" | grep -Eq '(>|tee)[^#]*(/UDC|soft_connect)|(/UDC|soft_connect)[^#]*<' && w="$w ${f#plastron/buildroot/}"
		done
	done
	[ -z "$w" ] && ok "no script in the $n's image writes a UDC file or soft_connect" ||
		bad "scripts in the $n's image write the controller, beside usbrole:$w"

	# 2. usbrole in the image, and started after usbgadget
	grep -qx 'BR2_PACKAGE_USBROLE=y' $B/configs/${b}_defconfig &&
		ok "usbrole is in the $n's image (configs/${b}_defconfig)" ||
		bad "configs/${b}_defconfig has no BR2_PACKAGE_USBROLE=y: nothing owns the $n's link"
	it=
	for d in $o; do [ -f "$B/$d/etc/inittab" ] && it="$B/$d/etc/inittab"; done
	if [ -z "$it" ]; then
		bad "the $n's image has no inittab in its overlays"
	else
		g=$(grep -n '^::sysinit:/etc/init.d/usbgadget start$' "$it" | cut -d: -f1)
		r=$(grep -n '^::respawn:/usr/sbin/usbrole$' "$it" | cut -d: -f1)
		[ -n "$g" ] && [ -n "$r" ] &&
			ok "the $n's init starts usbrole with respawn, after usbgadget's sysinit line (${it#$B/})" ||
			bad "the $n's inittab (${it#$B/}) does not start usbrole with respawn beside usbgadget's sysinit line"
	fi

	# 3. The defaults that make it the owner, as the image has them
	df=
	for d in $o; do [ -f "$B/$d/etc/default/usbrole" ] && df="$B/$d/etc/default/usbrole"; done
	if [ -z "$df" ]; then
		bad "the $n's image has no /etc/default/usbrole: usbrole would look for a role switch and stop"
		continue
	fi
	key() { sed -n "s/^$1=//p" "$df" | tail -n 1; }
	vbus=$(brickdef DEV_VBUS_IN)
	gad=$(brickdef DEV_GADGET)
	ug=$(code $B/board/brick/rootfs-overlay/etc/init.d/usbgadget | sed -n 's/^[[:space:]]*g=\(.*\)$/\1/p' | head -n 1)
	if [ "$(key ROLE)" = device ]; then
		ok "usbrole holds the $n's port a device for good (ROLE=device), with no role to set"
	elif [ -z "$(key ROLE)" ] && [ "$(key PIN)" = cc ]; then
		ok "usbrole follows the $n's port's role from its Type-C state (PIN=cc: the otg manager's otg_role)"
	else
		bad "${df#$B/} has neither ROLE=device nor PIN=cc: on this kernel's port usbrole would look for a role switch and stop"
	fi
	[ -n "$(key SUPPLY)" ] && [ "/sys/class/power_supply/$(key SUPPLY)/online" = "$vbus" ] &&
		ok "usbrole reads the cable's power where usbdrive does ($vbus)" ||
		bad "${df#$B/}'s SUPPLY '$(key SUPPLY)' is not the power usbdrive reads ('$vbus')"
	[ -n "$(key LINK_GADGET)" ] && [ "$(key LINK_GADGET)" = "$gad" ] && [ "$(key LINK_GADGET)" = "$ug" ] &&
		ok "usbrole owns the gadget usbgadget makes and usbdrive uses (LINK_GADGET=$gad)" ||
		bad "${df#$B/}'s LINK_GADGET '$(key LINK_GADGET)' is not usbgadget's '$ug' and usbdrive's '$gad': no link owner"
done

# 4. The askers ask in usbrole's folder, and usbrole builds its link job
run=$(sed -n 's|^#define RUN_DIR *"\(.*\)"$|\1|p' $B/package/usbrole/src/usbrole.c)
own=$(sed -n 's|^#define CABLE_OWNER "\(.*\)"$|\1|p' src/device/brick.c)
dro=$(brickdef DEV_LINK_OWNER)
[ -n "$run" ] && [ "$own" = "$run" ] && [ "$dro" = "$run" ] &&
	ok "ZyperOS's brick.c (CABLE_OWNER) and usbdrive (DEV_LINK_OWNER) ask in usbrole's own folder ($run)" ||
	bad "brick.c's CABLE_OWNER '$own' and usbdrive's DEV_LINK_OWNER '$dro' are not usbrole's RUN_DIR '$run'"
grep -q 'link\.c' $B/package/usbrole/usbrole.mk && grep -q 'linkio\.c' $B/package/usbrole/usbrole.mk &&
	ok "usbrole builds its link job (usbrole.mk: link.c, linkio.c)" ||
	bad "usbrole.mk does not build link.c and linkio.c: the image's usbrole has no link job"

echo "usbowner-board: $fails failed"
[ "$fails" = 0 ]
