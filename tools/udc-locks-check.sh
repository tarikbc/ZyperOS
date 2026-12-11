#!/bin/sh
# The A133's 4.9 kernel (TrimUI Brick, Smart Pro) with upstream's locks
# between the gadget's bind and unbind and what runs beside them:
#
# - usb_udc_softconn_store() under udc_lock, as upstream c28095bc9907 ("usb:
#   udc: core: Use lock when write to soft_connect", Brick patch 0053). Two
#   writers drive the one controller at each change of the cable's power:
#   plastron's usbgadget writes soft_connect within a second of it, and
#   ZyperOS binds or unbinds the gadget's UDC within 0.2 s. Without the lock
#   a "connect" inside udc_bind_to_driver() starts the controller early; the
#   bind's own start then fails with -EBUSY and unbinds the composite
#   driver, and the computer's first setup request reaches android_setup()
#   with no gadget data, in interrupt context.
# - configfs's gadget lock and unbind flag, as upstream 1a1c851bbd70 ("usb:
#   gadget: configfs: fix concurrent issue between composite APIs", 0054)
#   and 093edc2baad2 (its spin_lock_init(), 0055): a setup, a disconnect, a
#   suspend or a resume that comes while the composite driver unbinds does
#   nothing, in android_setup() and android_disconnect() too, which this
#   kernel's template takes (CONFIG_USB_CONFIGFS_UEVENT).
# - A panic restarts the handheld 10 s later (CONFIG_PANIC_TIMEOUT=10, 0056
#   and the Smart Pro's 0009), as the Pixel 2's and the R36S's panic=10 do,
#   rather than leaving it stopped until POWER is held.
#
# Read from the patches as scripts/build-brick-kernel.sh applies them (the
# Brick's, then the board's own for the Smart Pro), with no kernel tree:
# each change as the ordered lines of its hunks' new side, in the function
# the hunk header names; no later patch touches those functions or takes a
# lock line out; and the defconfigs as their patches leave them.
set -u
cd "$(dirname "$0")/.."
P=plastron
B=$P/buildroot
# shellcheck disable=SC2034 # scripts/flavor.sh reads it
PLASTRON_BOARDS=$B/board
. $P/scripts/flavor.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# The A133's boards: plastron's flavors with SOC=a133, by board folder, the
# Brick's first (its patches are the series the others take theirs after)
boards=$(for f in $B/board/*/*.flavor; do
	[ "$(flavor_get "$f" SOC)" = a133 ] || continue
	b=${f%/*}
	echo "${b##*/}"
done | sort -u | grep -vx brick | tr '\n' ' ')
boards="brick $boards"
CORE=drivers/usb/gadget/udc/core.c
CFS=drivers/usb/gadget/configfs.c

# Every diff line of the series in the two files, as "patch, file, hunk's
# function, line" with the unit separator between, in the order they apply;
# a tab in the line is written <T>
U=$(printf '\037')
for p in $(for b in $boards; do ls "$B/board/$b/linux/patches/"*.patch 2> /dev/null; done); do
	awk -v p="$p" -v u="$U" '
		/^\+\+\+ / { f = $2; sub(/^b\//, "", f); fn = ""; next }
		/^--- / { next }
		/^@@ / { fn = $0; sub(/^@@ [^@]* @@ ?/, "", fn); next }
		/^[-+ ]/ { if (f != "") { l = $0; gsub(/\t/, "<T>", l); print p u f u fn u l } }
	' "$p"
done | grep -F -e "$U$CORE$U" -e "$U$CFS$U" > "$T/lines"

# want FILE FUNCTION: the lines on stdin (exact, "+" added or " " kept,
# <T> a tab) in this order among the new side of that function's hunks, in
# one patch; prints that patch
want() {
	cat > "$T/want"
	awk -F "$U" -v f="$1" -v fn="$2" '
		FNR == NR { w[++n] = $0; next }
		$2 != f || index($3, fn) != 1 || $4 ~ /^-/ { next }
		$1 != cur { cur = $1; i = 1 }
		i <= n && $4 == w[i] { i++; if (i > n) { print $1; exit } }
	' "$T/want" "$T/lines"
}
found=
note() { # description, the patch found or nothing
	if [ -n "$2" ]; then ok "$1 ($(basename "$2"))"; found="$found $2"; else bad "$1: not in any patch"; fi
}

# 1. soft_connect under udc_lock, its early returns through the unlock
r=$(want $CORE "static ssize_t usb_udc_softconn_store(" <<'EOF'
+<T>mutex_lock(&udc_lock);
 <T>if (!udc->driver) {
+<T><T>ret = -EOPNOTSUPP;
+<T><T>goto out;
 <T>if (sysfs_streq(buf, "connect")) {
+<T><T>ret = -EINVAL;
+<T><T>goto out;
+<T>ret = n;
+out:
+<T>mutex_unlock(&udc_lock);
+<T>return ret;
EOF
)
note "usb_udc_softconn_store() takes udc_lock before it reads udc->driver and lets it go on every way out (upstream c28095bc9907)" "$r"
soft=$r

# 2. configfs: the gadget's lock and unbind flag
r=$(want $CFS "struct gadget_info {" <<'EOF'
+<T>spinlock_t spinlock;
+<T>bool unbind;
EOF
)
note "struct gadget_info has the lock and the unbind flag (upstream 1a1c851bbd70)" "$r"
r=$(want $CFS "static int configfs_composite_bind(" <<'EOF'
+<T>gi->unbind = 0;
 <T>cdev->gadget = gadget;
 <T>set_gadget_data(gadget, cdev);
EOF
)
note "configfs_composite_bind() clears the flag before it sets the gadget data" "$r"
r=$(want $CFS "static void configfs_composite_unbind(" <<'EOF'
+<T>spin_lock_irqsave(&gi->spinlock, flags);
+<T>gi->unbind = 1;
+<T>spin_unlock_irqrestore(&gi->spinlock, flags);
 <T>purge_configs_funcs(gi);
+<T>spin_lock_irqsave(&gi->spinlock, flags);
 <T>cdev->gadget = NULL;
 <T>set_gadget_data(gadget, NULL);
+<T>spin_unlock_irqrestore(&gi->spinlock, flags);
EOF
)
note "configfs_composite_unbind() sets the flag before it takes the functions down, and drops the gadget data under the lock" "$r"
for w in suspend resume; do
	r=$(want $CFS "static void configfs_composite_unbind(" <<EOF
+static void configfs_composite_$w(struct usb_gadget *gadget)
+<T>spin_lock_irqsave(&gi->spinlock, flags);
+<T>cdev = get_gadget_data(gadget);
+<T>if (!cdev || gi->unbind) {
+<T>composite_$w(gadget);
+<T>spin_unlock_irqrestore(&gi->spinlock, flags);
EOF
)
	note "configfs_composite_$w() does nothing once unbind has begun, and calls composite_$w() under the lock" "$r"
done
r=$(want $CFS "static int android_setup(" <<'EOF'
+<T>if (!cdev)
+<T><T>return 0;
+<T>spin_lock_irqsave(&gi->spinlock, gi_flags);
+<T>cdev = get_gadget_data(gadget);
+<T>if (!cdev || gi->unbind) {
+<T><T>spin_unlock_irqrestore(&gi->spinlock, gi_flags);
+<T><T>return 0;
 <T>spin_lock_irqsave(&cdev->lock, flags);
 <T>spin_unlock_irqrestore(&cdev->lock, flags);
+<T>spin_unlock_irqrestore(&gi->spinlock, gi_flags);
 <T>return value;
EOF
)
note "android_setup() checks the gadget data and the flag under the gadget's lock before anything, with flags of its own beside cdev->lock's" "$r"
r=$(want $CFS "static void android_disconnect(" <<'EOF'
+<T>spin_lock_irqsave(&gi->spinlock, flags);
+<T>cdev = get_gadget_data(gadget);
+<T>if (!cdev || gi->unbind) {
+<T><T>spin_unlock_irqrestore(&gi->spinlock, flags);
+<T><T>return;
 <T>composite_disconnect(gadget);
+<T>spin_unlock_irqrestore(&gi->spinlock, flags);
EOF
)
note "android_disconnect() does nothing once unbind has begun, and runs composite_disconnect() under the gadget's lock" "$r"
r=$(want $CFS "static const struct usb_gadget_driver configfs_driver_template = {" <<'EOF'
+<T>.suspend<T>= configfs_composite_suspend,
+<T>.resume<T><T>= configfs_composite_resume,
EOF
)
note "the driver template's suspend and resume are the checked ones" "$r"
r=$(want $CFS "static struct config_group *gadgets_make(" <<'EOF'
+<T>spin_lock_init(&gi->spinlock);
 <T>mutex_init(&gi->lock);
EOF
)
note "gadgets_make() initializes the lock (upstream 093edc2baad2)" "$r"

# 3. Nothing after them changes these functions or takes a lock line out
if [ -n "$soft" ]; then
	last=$(for p in $found; do echo "$p"; done | sort | tail -1)
	later=$(awk -F "$U" -v g="$last" '
		$1 == g { seen = 1; next }
		seen && ($3 ~ /^static ssize_t usb_udc_softconn_store\(/ || $3 ~ /^struct gadget_info \{/ ||
		         $3 ~ /^static (int|void) (configfs_composite_|android_)/ ||
		         $3 ~ /^static const struct usb_gadget_driver configfs_driver_template/ ||
		         $3 ~ /^static struct config_group \*gadgets_make\(/) { print $1 }
	' "$T/lines" | sort -u)
	[ -z "$later" ] && ok "no patch after them touches these functions (the Smart Pro's included)" ||
		bad "patches after them touch these functions, check the locks still hold: $(echo $later | xargs -n1 basename | tr '\n' ' ')"
fi
cut -d "$U" -f 4 "$T/lines" | grep -Eq '^-.*(udc_lock|gi->spinlock|gi->unbind)' &&
	bad "a patch takes a udc_lock, gi->spinlock or gi->unbind line out" ||
	ok "no patch takes a udc_lock, gi->spinlock or gi->unbind line out"

# 4. Every other A133 board's kernel is the Brick's patches, then its own;
# each builds the UEVENT template (the android_ functions above) and restarts
# on a panic
S=$P/scripts/build-brick-kernel.sh
grep -q '^BOARD=/src/buildroot/board/brick/linux$' $S &&
	grep -q '^for p in "\$BOARD"/patches/\*\.patch; do patch -p1 -F0' $S &&
	grep -q '^	for p in /src/buildroot/board/\$DEV/linux/patches/\*\.patch; do patch -p1 -F0' $S &&
	ok "an A133 board's kernel takes the Brick's patches, then its own (scripts/build-brick-kernel.sh, SOC=a133)" ||
	bad "scripts/build-brick-kernel.sh no longer gives an A133 board the Brick's patches: this check holds the wrong thing"
patched() { # the folder, then the boards whose patches it takes, in order
	o=$T/$1
	shift
	mkdir -p "$o"
	for b in "$@"; do
		for p in "$PWD/$B/board/$b/linux/patches/"*.patch; do
			(cd "$o" && git apply --include='arch/arm64/configs/*' "$p") || return 1
		done
	done
}
for b in $boards; do
	n="$b board"
	if [ $b = brick ]; then patched brick brick; else patched "$b" brick "$b"; fi ||
		{ bad "the $n's kernel patches do not apply"; continue; }
	f=$T/$b/arch/arm64/configs/${b}_defconfig
	if [ ! -f "$f" ]; then bad "the $n's kernel has no ${b}_defconfig after its patches"; continue; fi
	grep -qx 'CONFIG_USB_CONFIGFS_UEVENT=y' "$f" &&
		ok "the $n's kernel builds configfs's UEVENT template, whose android_setup() and android_disconnect() are checked above" ||
		bad "the $n's kernel (${b}_defconfig after its patches) has no CONFIG_USB_CONFIGFS_UEVENT=y: the checked functions are not the ones it runs"
	v=$(sed -n 's/^CONFIG_PANIC_TIMEOUT=//p' "$f")
	[ -n "$v" ] && [ "$v" -gt 0 ] 2> /dev/null &&
		ok "the $n's kernel restarts $v s after a panic (CONFIG_PANIC_TIMEOUT)" ||
		bad "the $n's kernel (${b}_defconfig after its patches) stays stopped after a panic: no CONFIG_PANIC_TIMEOUT above 0"
done

echo "udc-locks: $fails failed"
[ "$fails" = 0 ]
