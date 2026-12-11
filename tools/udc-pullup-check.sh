#!/bin/sh
# The A133's USB device controller leaves a pull-up that is already on alone
# (the Brick's kernel patch 0052, as dwc3 does since 69e131d1ac4e "usb:
# dwc3: gadget: Prevent repeat pullup()"). Without it a connect written to
# soft_connect while a computer has the gadget configured, as plastron's
# usbgadget writes when the cable's power comes back, sets the gadget's
# speed to unknown on a bus the computer sees no change on, and the link
# moves nothing until an unbind and a bind.
#
# Read from the patches as the builds apply them (scripts/build-brick-kernel.sh:
# the Brick's, then the board's own for the Smart Pro), with no kernel tree:
# 1. a patch adds the guard to sunxi_udc_set_pullup() before it enables or
#    disables, keeps the state in struct sunxi_udc, sets it in
#    sunxi_udc_enable() and clears it in sunxi_udc_disable();
# 2. no later patch, the Smart Pro's included, touches the driver;
# 3. the Smart Pro's kernel takes the Brick's patches, and every A133
#    handheld (its flavor's SOC=a133: the Brick and the Smart Pro) builds
#    the driver (CONFIG_USB_SUNXI_UDC0=y in its defconfig as its patches
#    leave it, tools/kernelcfg.sh).
set -u
cd "$(dirname "$0")/.."
P=plastron
B=$P/buildroot
PLASTRON_BOARDS=$B/board
. $P/scripts/flavor.sh
. tools/kernelcfg.sh
# The A133's handhelds (each by the flavor of the image it runs, its own or
# the one config/handhelds says carries it), and the boards whose patches go
# over the Brick's, each once
A133=
BOARDS=
for d in $(kernel_handhelds); do
	fl=$(flavor_of_device "$(handheld_image "$d")")
	[ -n "$fl" ] && [ "$(flavor_get "$fl" SOC)" = a133 ] || continue
	A133="$A133 $d"
	b=${fl%/*}
	b=${b##*/}
	case " brick$BOARDS " in *" $b "*) ;; *) BOARDS="$BOARDS $b" ;; esac
done
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
C=drivers/usb/sunxi_usb/udc/sunxi_udc.c
H=drivers/usb/sunxi_usb/include/sunxi_udc.h

# Each line of the series that touches the driver, as "patch, file, hunk's
# function, line" with the unit separator between (a patch line has tabs),
# in the order they apply
U=$(printf '\037')
# shellcheck disable=SC2086 # board names, one a word
for p in $B/board/brick/linux/patches/*.patch $(for b in $BOARDS; do echo $B/board/$b/linux/patches/*.patch; done); do
	awk -v p="$p" -v u="$U" '
		/^\+\+\+ / { f = $2; sub(/^b\//, "", f); fn = ""; next }
		/^--- / { next }
		/^@@ / { fn = $0; sub(/^@@ [^@]* @@ ?/, "", fn); next }
		/^[-+ ]/ { if (f != "") print p u f u fn u $0 }
	' "$p"
done | grep -F -e "$U$C$U" -e "$U$H$U" > "$T/lines"

# 1. The guard, in the order it must be in its hunk: the test, the return,
# then the function's own "if (is_on) {" as it was
guard=$(awk -F "$U" -v c="$C" '
	$2 != c || $3 !~ /^static int sunxi_udc_set_pullup\(/ { s = 0; next }
	s == 0 && $4 ~ /^\+[ \t]*if \(!!is_on == udc->pullup_on\)$/ { s = 1; next }
	s == 1 && $4 ~ /^\+[ \t]*return 0;$/ { s = 2; next }
	s == 2 && $4 ~ /^\+[ \t]*$/ { next }
	s == 2 && $4 ~ /^ [ \t]*if \(is_on\) \{$/ { print $1; exit }
	s > 0 && $4 !~ /^\+[ \t]*\*/ { s = 0 }
' "$T/lines")
[ -n "$guard" ] &&
	ok "sunxi_udc_set_pullup() returns before it enables or disables when the pull-up is as asked ($(basename "$guard"))" ||
	bad "no patch adds 'if (!!is_on == udc->pullup_on) return 0;' to sunxi_udc_set_pullup() just before its 'if (is_on) {'"

# After the D+ command of each, so the state is the one the hardware is in
after() { # function, the context line before it, the line added
	awk -F "$U" -v c="$C" -v fn="$1" -v ctx="$2" -v add="$3" '
		$2 != c || index($3, fn) != 1 { s = 0; next }
		$4 == " \t" ctx { s = 1; next }
		s == 1 && $4 ~ /^\+[ \t]*(\/\*.*\*\/)?$/ { next }
		s == 1 && $4 == "+\t" add { print $1; exit }
		{ s = 0 }
	' "$T/lines"
}
e=$(after "static void sunxi_udc_enable(" "cfg_udc_command(SW_UDC_P_ENABLE);" "dev->pullup_on = dev->driver != NULL;")
[ -n "$e" ] && ok "sunxi_udc_enable() keeps the pull-up on after its connect, with a gadget driver only, as cfg_udc_command() pulls up" ||
	bad "no patch sets dev->pullup_on = dev->driver != NULL after sunxi_udc_enable()'s cfg_udc_command(SW_UDC_P_ENABLE)"
d=$(after "static void sunxi_udc_disable(" "cfg_udc_command(SW_UDC_P_DISABLE);" "dev->pullup_on = 0;")
[ -n "$d" ] && ok "sunxi_udc_disable() clears it after its disconnect" ||
	bad "no patch clears dev->pullup_on after sunxi_udc_disable()'s cfg_udc_command(SW_UDC_P_DISABLE)"
grep -F "$U$H$U" "$T/lines" | cut -d "$U" -f 4 | grep -Eq '^\+[[:space:]]+u8[[:space:]]+pullup_on;' &&
	ok "struct sunxi_udc has the state (u8 pullup_on, a field of its own, not a bit beside ones the interrupt writes)" ||
	bad "no patch adds u8 pullup_on to struct sunxi_udc"

# 2. Nothing after it takes it out or changes the driver under it
if [ -n "$guard" ]; then
	later=$(awk -F "$U" -v g="$guard" '$1 == g { seen = 1; next } seen { print $1 }' "$T/lines" | sort -u)
	[ -z "$later" ] && ok "no patch after it touches the driver (the Smart Pro's included)" ||
		bad "patches after the guard touch the driver, check the guard still holds: $(echo $later | xargs -n1 basename | tr '\n' ' ')"
fi
cut -d "$U" -f 4 "$T/lines" | grep -q '^-.*pullup_on' &&
	bad "a patch takes a pullup_on line out" || ok "no patch takes a pullup_on line out"

# 3. The Smart Pro's kernel is the Brick's patches, then its own
S=$P/scripts/build-brick-kernel.sh
grep -q '^BOARD=/src/buildroot/board/brick/linux$' $S &&
	grep -q '^for p in "\$BOARD"/patches/\*\.patch; do patch -p1 -F0' $S &&
	grep -q '^	for p in /src/buildroot/board/\$DEV/linux/patches/\*\.patch; do patch -p1 -F0' $S &&
	grep -qx 'SOC=a133' $B/board/smartpro/smartpro.flavor &&
	ok "the Smart Pro's kernel takes the Brick's patches, then its own (scripts/build-brick-kernel.sh, SOC=a133)" ||
	bad "scripts/build-brick-kernel.sh or board/smartpro/smartpro.flavor no longer give the Smart Pro the Brick's patches: this check holds the wrong thing"
[ -n "$A133" ] || bad "no handheld in config/handhelds has a flavor with SOC=a133: this check read no kernel"
for d in $A133; do
	if ! kernel_configs "$d" "$T"; then
		bad "$d (SOC=a133): $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # plastron's paths, no spaces
	[ -z "$(kernel_unset USB_SUNXI_UDC0 -- $KCFG)" ] &&
		ok "$d's kernel builds the driver ($KWHAT)" ||
		bad "$d's kernel ($KWHAT) has no CONFIG_USB_SUNXI_UDC0=y"
done

echo "udc-pullup: $fails failed"
[ "$fails" = 0 ]
