#!/bin/sh
# A GKD Pixel 2 fed by another ZyperOS handheld's port (the Link Cable,
# 2026-12-03): its PHY sees a computer's port there (BC1.2: SDP) and its
# RK817 took 1.5 A, which the other one's boost drew from its battery on top
# of its own game, and the host restarted on its RK817's undervoltage reset
# (ON_SOURCE 0x14). A computer's port keeps its 1.5 A; the two ends tell each
# other apart by the gadget's second configuration. usbrole's own rule is
# replayed by check-usbrole (ur_fed_*); here, what the other pieces must say
# for that rule to hold, read from the files as they are, and the kernel's
# pick of the input limit taken out of its patch and run:
#  1. board/px2's S40usbgadget offers configuration 2, "Fed by a handheld",
#     with the same NCM function at 450 mA, after configuration 1, which a
#     computer takes when both are NCM, and Windows' OS descriptors stay on
#     configuration 1;
#     usbrole's UR_FED_CONFIG is that number, and the Pixel 2's cap
#     (FED_INPUT_UA) is that configuration's MaxPower;
#  2. the kernel says which configuration the host set (the gadget's
#     "configuration", set before the state usbrole is woken by), where
#     usbrole reads it; and on the other end the feeding handheld's kernel
#     sets it at the first SET_CONFIGURATION (9-px2-usbfed-3's zyperos-fed,
#     a device driver's choose_configuration, its pick taken out of the
#     patch and run), built into the kernels that feed (the Pixel 2's and
#     the R36S's; the Brick's, whose 4.9 core has no such hook, the same
#     pick first in usb_choose_configuration, its patch 0062), with no
#     switch from userspace after it, which showed the fed one a computer's
#     configuration for a moment;
#  3. the RK817's input_current_limit can be written, a cap for the cable
#     that is in, let go at its plug-in and plug-out, and its pick of the
#     table's step (rk817_ilim_pick), replayed for each port and cap;
#  4. a gadget bound with no answer is not the player's consent: usbrole
#     binds it at a computer's power and nothing more (no usb0, no address,
#     no DHCP), S40usbgadget configures usb0 only with its own Developer
#     Mode bind, and the launcher (src/gadget.c's gadget_ours, replayed here
#     on fake controller files, and src/device/pixel2.c) brings usb0 up only
#     on its own request (File Transfer, Developer (SSH), the Link Cable's
#     host end) at the unit's own address and MACs (src/cableid.h, the boot
#     helper's in S40usbgadget, set before any bind), puts usb0's address back after the Link Cable's join only
#     with that or Developer Mode's boot bind behind it, and when it lets
#     the link go takes usb0 down, its address off and the cable's udhcpd
#     stopped, so no past answer's network can come back. Down, the
#     kernel's NCM queues no receive (u_ether's gether_connect starts it
#     only for a running netdev), so nothing a computer sends reaches the
#     handheld: no SSH, no File Transfer, no IPv6 link-local;
#  5. Computer Connected is not said of a handheld: usbrole says which
#     host configured the gadget (fed= in its state line, ur_fed_word, the
#     same words the launcher reads) at each change of the UDC's state, and
#     the launcher's look waits for it and says nothing of "handheld"
#     (the plugs themselves are replayed by check-usblink, the lines by
#     check-usbpower, the words by check-usbrole);
#  6. USB Drive offers the drive alone: usbdrive's export sets every
#     configuration but c.1 aside before the drive goes in c.1 and makes
#     them again after (src/cfgaside.c, replayed by check-usbdrive). With c.2
#     left beside it, a Mac set configuration 2 (2026-12-03, my Pixel
#     2): no drive on the Mac, and the input held to 450 mA as for a handheld.
# No Docker, no kernel, no device.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
G=$B/board/px2/rootfs-overlay/etc/init.d/S40usbgadget
D=$B/board/px2/rootfs-overlay/etc/default/usbrole
K=$B/board/px2/patches/linux
COMPOSITE=$K/9-px2-usbfed-1-gadget-configuration.patch
CAP=$K/9-px2-usbfed-2-rk817-input-cap.patch
HOST=$K/9-px2-usbfed-3-host-configuration.patch
R=$B/package/usbrole/src
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# Lines that are not comments
sh_code() { sed -e 's/^[[:space:]]*#.*//' "$1"; }

# 1. The gadget's two configurations
[ -r "$G" ] || { bad "no $G"; echo "usbfed-check: $fails failed"; exit 1; }
FED_N=$(sh_code "$G" | sed -n 's#.*"Fed by a handheld" > configs/c\.\([0-9][0-9]*\)/strings/0x409/configuration.*#\1#p')
[ -n "$FED_N" ] && ok "S40usbgadget offers \"Fed by a handheld\" as configuration $FED_N" ||
	bad "S40usbgadget has no configuration named \"Fed by a handheld\""
FED_N=${FED_N:-2}
sh_code "$G" | grep -q "ln -s \"\$GADGET/functions/ncm.usb0\" configs/c.$FED_N/" &&
	ok "configuration $FED_N has the NCM function (usb0, the Link Cable's network)" ||
	bad "configuration $FED_N does not link functions/ncm.usb0"
MAXP=$(sh_code "$G" | sed -n "s#.*echo \([0-9][0-9]*\) > configs/c\.$FED_N/MaxPower.*#\1#p")
[ -n "$MAXP" ] && [ "$MAXP" -le 500 ] &&
	ok "configuration $FED_N asks $MAXP mA, within a USB 2 port's 500 (the host's root port budget)" ||
	bad "configuration $FED_N's MaxPower is not set, or over 500 mA: '$MAXP'"
C1=$(sh_code "$G" | grep -n 'mkdir -p configs/c.1/' | head -n1 | cut -d: -f1)
CN=$(sh_code "$G" | grep -n "mkdir -p configs/c.$FED_N/" | head -n1 | cut -d: -f1)
[ -n "$C1" ] && [ -n "$CN" ] && [ "$C1" -lt "$CN" ] && [ "$FED_N" != 1 ] &&
	ok "configuration 1 is made first, so a computer takes it (index 0)" ||
	bad "configuration 1 is not made before configuration $FED_N"
sh_code "$G" | grep -q 'os_desc/c\.1\|"$GADGET/configs/c.1" os_desc/' &&
	! sh_code "$G" | grep -q "configs/c.$FED_N\" os_desc/" &&
	ok "Windows' OS descriptors stay on configuration 1" ||
	bad "os_desc does not link configuration 1 alone"
RN=$(sed -n 's/^#define UR_FED_CONFIG[[:space:]]*\([0-9][0-9]*\).*/\1/p' $R/rule.h)
[ "$RN" = "$FED_N" ] && ok "usbrole's UR_FED_CONFIG is configuration $FED_N" ||
	bad "usbrole's UR_FED_CONFIG '$RN' is not S40usbgadget's configuration $FED_N"
UA=$(sed -n 's/^FED_INPUT_UA=\([0-9][0-9]*\)$/\1/p' "$D" 2>/dev/null)
[ -n "$UA" ] && [ -n "$MAXP" ] && [ "$UA" = "$((MAXP * 1000))" ] &&
	ok "the Pixel 2's cap, FED_INPUT_UA $UA, is what configuration $FED_N asks" ||
	bad "the Pixel 2's FED_INPUT_UA '$UA' is not configuration $FED_N's MaxPower '$MAXP' mA"

# 2. The configuration the host set, in the kernel and in usbrole
[ -r "$COMPOSITE" ] && ok "the kernel has $(basename "$COMPOSITE")" || bad "no $COMPOSITE"
awk '/^[-+ ]/ && /cdev->config = c;/ && !/^-/ { c = NR } /^\+.*usb_gadget_set_state\(gadget, USB_STATE_CONFIGURED\);/ { s = NR }
     END { exit !(c && s && c < s) }' "$COMPOSITE" 2>/dev/null &&
	grep -q '^-	usb_gadget_set_state(gadget, USB_STATE_CONFIGURED);' "$COMPOSITE" &&
	ok "set_config sets cdev->config before the state that wakes usbrole" ||
	bad "the composite patch does not move usb_gadget_set_state after cdev->config = c"
grep -q '^+static DEVICE_ATTR_RO(configuration);' "$COMPOSITE" 2>/dev/null &&
	grep -q '^+	ret = device_create_file(&gadget->dev, &dev_attr_configuration);' "$COMPOSITE" &&
	grep -q '^+	device_remove_file(&cdev->gadget->dev, &dev_attr_configuration);' "$COMPOSITE" &&
	grep -q '^+	value = cdev->config ? cdev->config->bConfigurationValue : 0;' "$COMPOSITE" &&
	ok "the gadget's \"configuration\" is made, removed and reads bConfigurationValue" ||
	bad "the composite patch does not make the gadget's \"configuration\" attribute"
grep -q '"%s/%s/configuration", dir, e->d_name' $R/usbrole.c &&
	grep -q '"/sys/class/udc/%s/device", udc' $R/usbrole.c &&
	ok "usbrole reads the gadget's \"configuration\" beside its controller" ||
	bad "usbrole does not read /sys/class/udc/<udc>/device/gadget*/configuration"
grep -q '"/sys/class/udc/%s/state"' $R/usbrole.c && grep -q 'POLLPRI' $R/usbrole.c &&
	ok "usbrole is woken by the controller's state (POLLPRI), no timer" ||
	bad "usbrole does not poll the UDC's state for POLLPRI"
# The feeding end: its kernel's own choice, not a switch after it
[ -r "$HOST" ] && ok "the kernel has $(basename "$HOST")" || bad "no $HOST"
grep -q '^+	.match = zyperos_fed_match,' "$HOST" 2>/dev/null &&
	grep -q '^+	.choose_configuration = zyperos_fed_choose,' "$HOST" &&
	grep -q '^+	.generic_subclass = 1,' "$HOST" &&
	grep -q '^+	return usb_register_device_driver(&zyperos_fed_driver, THIS_MODULE);' "$HOST" &&
	ok "the feeding end's kernel chooses the configuration itself (choose_configuration), the generic driver doing the rest" ||
	bad "$(basename "$HOST") does not register a device driver with match, choose_configuration and generic_subclass"
grep -q '^+obj-$(CONFIG_USB_ZYPEROS_FED)[[:space:]]*+= zyperos-fed.o$' "$HOST" 2>/dev/null &&
	awk '/^\+config USB_ZYPEROS_FED$/ { c = 1; next } c && /^\+\tbool / { b = 1 } c && /^\+\tdepends on USB=y$/ { d = 1 }
	     c && /^\+$/ { exit } END { exit !(b && d) }' "$HOST" &&
	grep -qx 'CONFIG_USB_ZYPEROS_FED=y' $B/board/px2/linux-px2.config &&
	grep -qx 'CONFIG_USB_ZYPEROS_FED=y' $B/board/px2/linux.config &&
	ok "zyperos-fed is built in (a bool on USB=y: no ID table to load a module by), in linux-px2.config and linux.config" ||
	bad "CONFIG_USB_ZYPEROS_FED is not a built-in bool, set in linux-px2.config and linux.config"
grep -qx 'BR2_LINUX_KERNEL_PATCH="$(BR2_EXTERNAL_PX2_PATH)/board/px2/patches/linux"' $B/configs/r36s_defconfig &&
	grep -qx 'BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE="$(BR2_EXTERNAL_PX2_PATH)/board/px2/linux.config"' $B/configs/r36s_defconfig &&
	! grep -q 'USB_ZYPEROS_FED\|CONFIG_USB=\|CONFIG_USB is not set' $B/board/r36s/linux-r36s.fragment &&
	ok "the R36S's kernel feeds the same way (board/px2's patches and linux.config, its fragment leaves zyperos-fed on)" ||
	bad "the R36S's kernel does not take board/px2's patches and linux.config, or its fragment changes zyperos-fed or USB"
! grep -q 'bConfigurationValue' $R/usbrole.c &&
	ok "no configuration set from userspace after the kernel's own (the fed one would see configuration 1 first)" ||
	bad "usbrole.c writes bConfigurationValue: a switch after the kernel's choice shows the fed one a computer first"
KN=$(sed -n 's/^+#define ZYPEROS_FED_CONFIG[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$HOST" 2>/dev/null)
[ "$KN" = "$FED_N" ] && ok "zyperos-fed sets configuration $FED_N, S40usbgadget's \"Fed by a handheld\"" ||
	bad "zyperos-fed's ZYPEROS_FED_CONFIG '$KN' is not S40usbgadget's configuration $FED_N"
# The TrimUI Brick's port feeds too (its USB host, board/brick's kernel
# patches, which the Smart Pro's applies first): its 4.9 core has no device
# drivers' choose_configuration, so the same pick sits first in
# usb_choose_configuration (its patch's new side, in order)
BHOST=$(ls $B/board/brick/linux/patches/*-usb-core-a-ZyperOS-handheld-this-port-feeds*.patch 2>/dev/null | head -1)
[ -n "$BHOST" ] && awk '/^\+\+\+ b\/drivers\/usb\/core\/generic.c$/ { f = 1 } f && /^[+ ]int usb_choose_configuration\(/ { c = 1 }
	c && /usb_device_is_owned/ { o = NR } c && o && /^\+\ti = zyperos_fed_config\(udev\);$/ { z = NR }
	c && z && /^\+\t\treturn i;$/ { r = NR } c && /^[+ ]\tbest = NULL;$/ { b = NR; exit }
	END { exit !(o && z && r && b && o < z && z < r && r < b) }' "$BHOST" &&
	ok "the Brick's kernel picks it first in usb_choose_configuration ($(basename "$BHOST"))" ||
	bad "the Brick's kernel does not pick the fed configuration first in usb_choose_configuration"
BKN=$(sed -n 's/^+#define ZYPEROS_FED_CONFIG[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$BHOST" 2>/dev/null)
[ "$BKN" = "$FED_N" ] && ok "the Brick's kernel sets configuration $FED_N too" ||
	bad "the Brick's ZYPEROS_FED_CONFIG '$BKN' is not S40usbgadget's configuration $FED_N"
# zyperos_fed_pick as each patch has it, run on its own
T=build-native/usbfed-check
mkdir -p $T
for HP in "$HOST" "$BHOST"; do
{
	echo '#include <errno.h>'
	echo '#include <stdbool.h>'
	echo '#include <stdio.h>'
	echo '#include <string.h>'
	echo 'typedef unsigned char u8;'
	sed -n 's/^+\(#define ZYPEROS_FED_CONFIG[[:space:]]\)/\1/p' "$HP" 2>/dev/null
	sed -n '/^+static int zyperos_fed_pick(/,/^+}/s/^+//p' "$HP" 2>/dev/null
	cat <<'PICK'
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
int main(void)
{
	static const u8 two[] = { 1, 2 }, back[] = { 2, 1 }, one[] = { 1 }, other[] = { 1, 3 };

	CHECK(zyperos_fed_pick("ZyperOS", true, two, 2) == 2, "a Pixel 2 on the port: not configuration 2");
	CHECK(zyperos_fed_pick("ZyperOS", true, back, 2) == 2, "configuration 2 listed first: not picked");
	CHECK(zyperos_fed_pick("ZyperOS", true, one, 1) == -ENODEV, "a ZyperOS gadget with one configuration (1.1.1-rc.9) set");
	CHECK(zyperos_fed_pick("ZyperOS", true, other, 2) == -ENODEV, "a ZyperOS gadget with no configuration 2 set");
	CHECK(zyperos_fed_pick("ZyperOS", true, two, 0) == -ENODEV, "no configurations read, and one set");
	CHECK(zyperos_fed_pick("ZyperOS", false, two, 2) == -ENODEV, "one behind a hub (its own supply feeds it) set");
	CHECK(zyperos_fed_pick("Apple Inc.", true, two, 2) == -ENODEV, "a Mac set");
	CHECK(zyperos_fed_pick("zyperos", true, two, 2) == -ENODEV, "another maker's name set");
	CHECK(zyperos_fed_pick(NULL, true, two, 2) == -ENODEV, "a device with no manufacturer string set");
	if (!fails)
		printf("  ok   zyperos_fed_pick (%s): configuration 2 for a ZyperOS handheld directly on the port that has it; "
		       "every other device (one configuration, behind a hub, another maker, none named) left to the USB core\n",
		       WHO);
	return fails != 0;
}
PICK
} > $T/host.c
if [ -z "$HP" ]; then
	bad "no Brick patch with the fed configuration's pick to run"
elif cc -std=c11 -Wall -Wextra -Werror -O1 -DWHO="\"$(basename "$HP" .patch | cut -c1-40)\"" -o $T/host $T/host.c \
	2>$T/host-cc.log; then
	$T/host || fails=$((fails + 1))
else
	bad "zyperos_fed_pick out of $(basename "$HP") did not build ($T/host-cc.log)"
fi
done

# 3. The RK817's input limit for a cable
[ -r "$CAP" ] && ok "the kernel has $(basename "$CAP")" || bad "no $CAP"
grep -q '^+	.set_property = rk817_chg_set_prop,' "$CAP" 2>/dev/null &&
	grep -q '^+	.property_is_writeable = rk817_chg_prop_writeable,' "$CAP" &&
	ok "the charger's input_current_limit can be written" ||
	bad "rk817_chg_desc has no set_property and property_is_writeable"
[ "$(grep -c '^+	charger->input_cap_ma = 0;' "$CAP" 2>/dev/null)" = 2 ] &&
	ok "a cable's cap is let go at its plug-in and its plug-out" ||
	bad "input_cap_ma is not let go at both plug-in and plug-out"
awk '/^\+static int rk817_chg_set_prop\(/ { on = 1 } on && /return -ENODEV;/ { n = 1 } on && /^\+}/ { exit } END { exit !n }' "$CAP" 2>/dev/null &&
	ok "a write with no cable in is refused (-ENODEV), so a cap never outlives its cable" ||
	bad "rk817_chg_set_prop takes a cap with no cable in"
# The supply is a board's (SUPPLY= in its defaults), the RK817's charger
# where it names none, as the Pixel 2's do not
grep -q '^#define SUPPLY_DEFAULT "rk817-charger"$' $R/usbrole.c &&
	grep -q 'snprintf(input_limit, sizeof input_limit, "/sys/class/power_supply/%s/input_current_limit", supply);' $R/usbrole.c &&
	! grep -q '^SUPPLY=' $B/board/px2/rootfs-overlay/etc/default/usbrole &&
	ok "usbrole writes the cap to rk817-charger's input_current_limit (its default supply; the Pixel 2's defaults name no other)" ||
	bad "usbrole does not write /sys/class/power_supply/rk817-charger/input_current_limit"
# Buildroot applies a folder's patches in LC_ALL=C order of their names: the
# cap rewrites rk817_set_input_limit as the DCP and charge limit patches left it
ORDER="2-rk3326-038-rk817-charger-dcp-input-limit.patch 9-px2-rk817-charge-limit.patch 9-px2-rk817-wear3-charger-start.patch $(basename "$CAP")"
[ "$(printf '%s\n' $ORDER | LC_ALL=C sort | tr '\n' ' ')" = "$ORDER " ] &&
	[ "$(grep -l 'rk817_charger\.c' $K/*.patch | xargs -n1 basename | LC_ALL=C sort | tail -n1)" = "$(basename "$CAP")" ] &&
	ok "the cap's patch applies last of the rk817 charger's, after the ones it builds on" ||
	bad "the cap's patch does not sort after: $ORDER, or a later patch changes rk817_charger.c"

# rk817_ilim_pick as the patch has it, with the table and the steps' names
# out of the patches before it
{
	echo '#include <stdbool.h>'
	echo '#include <stdio.h>'
	echo '#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))'
	sed -n 's/^+\(static const int rk817_ilim_ma\[\] = .*\)/\1/p' $K/2-rk3326-038-rk817-charger-dcp-input-limit.patch
	sed -n 's/^+\(#define RK817_ILIM_80MA[[:space:]]\)/\1/p' $K/9-px2-rk817-charge-limit.patch
	sed -n 's/^+\(#define RK817_ILIM_1500MA[[:space:]]\)/\1/p;s/^+\(#define RK817_ILIM_2000MA[[:space:]]\)/\1/p' \
		$K/2-rk3326-038-rk817-charger-dcp-input-limit.patch
	sed -n '/^+static int rk817_ilim_pick(/,/^+}/s/^+//p' "$CAP" 2>/dev/null
	cat <<'EOF'
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
int main(void)
{
	/* The port's own: 1.5 A from a computer's port (or another
	 * handheld's), 2 A from a charger, 80 mA held at the charge limit */
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 0, false)] == 1500, "a computer's port, no cap: not 1.5 A");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 0, false)] == 2000, "a charger, no cap: not 2 A");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 0, true)] == 80, "held at the limit: not 80 mA");
	/* Fed by a handheld: usbrole's 450000 uA */
	CHECK(rk817_ilim_pick(false, 450, false) == 0, "a handheld's port capped at 450 mA: not the table's 450 (sel 0)");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 450, true)] == 80, "the charge limit's hold lost to a cap");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 1000, false)] == 850, "a cap of 1000 mA: not 850");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 80, false)] == 80, "a cap of 80 mA: not 80");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 3000, false)] == 1500, "a cap over a computer's port's own raised it");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 1750, false)] == 1750, "a charger capped at 1750 mA: not 1750");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 3000, false)] == 2000, "a cap over a charger's own raised it");
	/* Every cap the kernel takes (80 mA up): the largest step not over
	 * it and not over the port's own */
	for (int dcp = 0; dcp < 2; dcp++)
		for (int cap = 80; cap <= 4000; cap++) {
			int own = dcp ? 2000 : 1500, want = 0, got = rk817_ilim_ma[rk817_ilim_pick(dcp, cap, false)];

			for (unsigned i = 0; i < ARRAY_SIZE(rk817_ilim_ma); i++)
				if (rk817_ilim_ma[i] <= cap && rk817_ilim_ma[i] <= own && rk817_ilim_ma[i] > want)
					want = rk817_ilim_ma[i];
			if (got != want) {
				CHECK(0, "%s capped at %d mA: %d mA, not %d", dcp ? "a charger" : "a computer's port", cap, got, want);
				break;
			}
		}
	if (!fails)
		printf("  ok   rk817_ilim_pick: 1.5 A from a computer's port, 2 A from a charger, 450 mA fed by a handheld, "
		       "the largest step under any cap, never over the port's own, and the hold above all\n");
	return fails != 0;
}
EOF
} > $T/pick.c
if cc -std=c11 -Wall -Wextra -Werror -O1 -o $T/pick $T/pick.c 2>$T/cc.log; then
	$T/pick || fails=$((fails + 1))
else
	bad "rk817_ilim_pick out of $(basename "$CAP") did not build ($T/cc.log)"
fi

# 4. Consent: bound is not answered
# usbrole binds and nothing more: no network of its own
if grep -n 'usb0\|udhcpd\|/sbin/ip\|class/net\|SIOCSIF' $R/usbrole.c | grep -v '^[0-9]*: \*' | grep -q .; then
	bad "usbrole.c touches the network (usb0, udhcpd, ip, /sys/class/net): it must only bind"
else
	ok "usbrole only binds the gadget: no usb0, no address, no DHCP of its own"
fi
awk '/fed_follow\(strcmp\(want, "device"\) \? 0 : in\.vbus, ext\);/ { f = 1 } END { exit !f }' $R/usbrole.c &&
	ok "usbrole binds only on a device port (a host's power reading is its own 5 V)" ||
	bad "usbrole's fed_follow is not limited to a device port"
# S40usbgadget: usb0's address and udhcpd only with its own Developer Mode bind
awk '/^[[:space:]]*if \[ "\$dev" = 1 \]; then/ { d = 1; next } d && /^[[:space:]]*fi/ { d = 0 }
     /ip link set usb0 up|ip addr add "\$CABLE_ADDR\/\$CABLE_PREFIX"|udhcpd "\$CABLE_CONF"/ && !/^[[:space:]]*#/ { n++; if (!d) out++ }
     END { exit !(n == 3 && out == 0) }' "$G" &&
	ok "S40usbgadget configures usb0 (up, its own address, udhcpd) only with its Developer Mode bind" ||
	bad "S40usbgadget brings usb0 up, addresses it or starts udhcpd outside its Developer Mode bind"
# ...and its address, MACs and udhcpd file are the unit's own (src/cableid.h),
# from the boot helper the image carries, the MACs on the gadget before
# anything can bind it (this script in Developer Mode, usbrole at a
# computer's power)
H=$(sh_code "$G" | grep -n 'eval "$(/usr/lib/zyperos/cableid "$USERDATA" "/mnt/SDCARD/.userdata/$USERDATA" "$CABLE_CONF")"' | cut -d: -f1)
M=$(sh_code "$G" | grep -n 'echo "$CABLE_DEV_MAC" > functions/ncm.usb0/dev_addr' | cut -d: -f1)
W=$(sh_code "$G" | grep -n 'echo "$CABLE_HOST_MAC" > functions/ncm.usb0/host_addr' | cut -d: -f1)
UB=$(sh_code "$G" | grep -n '> UDC' | head -n 1 | cut -d: -f1)
[ -n "$H" ] && [ -n "$M" ] && [ -n "$W" ] && [ -n "$UB" ] && [ "$H" -lt "$M" ] && [ "$M" -lt "$UB" ] && [ "$W" -lt "$UB" ] &&
	! sh_code "$G" | grep -q '02:70:78:32' &&
	grep -q '^usr/lib/zyperos/cableid$' $B/board/px2/boot-order.txt &&
	grep -q '$(TARGET_DIR)/usr/lib/zyperos/cableid' $B/package/zyperos/zyperos.mk &&
	! [ -e $B/board/px2/rootfs-overlay/etc/udhcpd.conf ] &&
	ok "S40usbgadget gives usb0 the unit's own MACs from the boot helper the image carries, before any bind, and no fixed ones" ||
	bad "S40usbgadget does not set dev_addr and host_addr from /usr/lib/zyperos/cableid before the gadget can bind, or the image does not carry it"
# pixel2.c: each bring-up of usb0 on the launcher's own request, and down when it lets go
P=src/device/pixel2.c
pfn() { awk -v f="$1" 'index($0, f) == 1 { on = 1 } on { print } on && /^}/ { exit }' $P; }
# plat_usb_link's one bring-up stands inside the block of the launcher's own
# request (1) for a link found on, and nowhere else in it
link_answered() {
	awk '/^\tif \(op == 1 && on && gadget_idle\(\)\) \{$/ { b = 1; next } b && /^\t\}/ { b = 0 }
	     /net_ask\(NET_UP\)/ { n++; if (!b) out++ } END { exit !(n == 1 && out == 0) }'
}
[ "$(grep -c 'net_ask(NET_UP)' $P)" = 4 ] &&
	pfn 'static void after_bind(void)' | grep -q 'if (gadget_ours()) net_ask(NET_UP);' &&
	pfn 'bool plat_usb_link(int op)' | link_answered &&
	pfn 'bool plat_cable_sense(link_sense *o)' | grep -q 'if (o->configured && gadget_ours() &&' &&
	pfn 'bool plat_cable_sense(link_sense *o)' | grep -q 'if (!o->address && gadget_ours() &&' &&
	pfn 'void plat_cable_join(bool on)' | grep -q 'back = !on && net_dropped;' &&
	pfn 'void plat_cable_join(bool on)' | grep -q '} else if (back && (gadget_ours() || access(DEV_BIND_MARK, F_OK) == 0)) {' &&
	ok "pixel2.c brings usb0 up only on an answer: the launcher's request (after_bind, plat_usb_link(1), File Transfer's look) or, after the Link Cable's join, that or Developer Mode's boot bind" ||
	bad "pixel2.c has a usb0 bring-up (net_ask(NET_UP)) with no answer behind it"
pfn 'static void cable_addr_drop(void)' | grep -q 'bool live = usb0_up();' &&
	pfn 'static void cable_addr_drop(void)' | grep -q 'net_dropped = live;' &&
	ok "the Link Cable's join marks for putting back only a live link's address (usb0 up), never one left on a usb0 that was down" ||
	bad "cable_addr_drop marks an address for putting back whether usb0 was up or not"
pfn 'bool plat_usb_link(int op)' | grep -q 'net_ask(NET_DOWN);' &&
	pfn 'bool plat_usb_link(int op)' | grep -q 'unlink(DEV_BIND_MARK);' &&
	pfn 'static void cable_netdev_down(void)' | grep -q '"/sbin/ip", "link", "set", "usb0", "down"' &&
	pfn 'static void cable_netdev_down(void)' | grep -q '"/sbin/ip", "addr", "del", cidr, "dev", "usb0"' &&
	pfn 'static void cable_netdev_down(void)' | grep -q 'snprintf(cidr, sizeof cidr, "%s/" CABLEID_PREFIX, CABLE_ADDR);' &&
	grep -q '^#define CABLE_ADDR (plat_cable_id()->addr)$' $P &&
	pfn 'static void cable_netdev_down(void)' | grep -q 'if ((pid = cable_dhcpd_pid()) > 0 && kill(pid, SIGTERM) == 0)' &&
	ok "the link let go takes usb0 down, its own address (plat_cable_id) off and the cable's udhcpd stopped, and Developer Mode's mark with it" ||
	bad "pixel2.c's plat_usb_link(0) does not undo the cable's network (usb0 down, address off, udhcpd stopped, the mark gone)"
MARK=$(sed -n 's/^#define DEV_BIND_MARK "\(.*\)"$/\1/p' $P)
CONF=
grep -q '^#define CABLE_DHCPD_CONF CABLEID_UDHCPD_CONF$' $P &&
	CONF=$(sed -n 's/^#define CABLEID_UDHCPD_CONF *"\(.*\)"$/\1/p' src/cableid.h)
[ -n "$MARK" ] &&
	awk -v m=": > $MARK" '/^[[:space:]]*if \[ "\$dev" = 1 \]; then/ { d = 1; next } d && /^[[:space:]]*fi/ { d = 0 }
	     index($0, m) && !/^[[:space:]]*#/ { n++; if (!d) out++ } END { exit !(n == 1 && out == 0) }' "$G" &&
	sh_code "$G" | grep -q "rm -f $MARK" &&
	ok "S40usbgadget marks its Developer Mode bind ($MARK) only there, and its stop takes the mark off" ||
	bad "S40usbgadget does not write pixel2.c's DEV_BIND_MARK '$MARK' only with its Developer Mode bind"
[ -n "$CONF" ] && sh_code "$G" | grep -q "^CABLE_CONF=$CONF\$" && sh_code "$G" | grep -q '^		udhcpd "$CABLE_CONF"$' &&
	ok "the cable's udhcpd, as the launcher stops it, is S40usbgadget's ($CONF, cableid.h's, which the boot helper writes)" ||
	bad "pixel2.c's CABLE_DHCPD_CONF '$CONF' (cableid.h's) is not the file S40usbgadget has the boot helper write and starts udhcpd on"
# gadget.c's consent, run on fake controller files: a gadget bound by
# another process (usbrole at a computer's power) is bound but not ours;
# the player's answer (the launcher's 1) makes it ours with no second bind;
# letting go (0) unbinds it and it is not ours; a bind of the launcher's
# own runs after_bind once, while it is still wanted
T2=build-native/usbfed-check/consent
rm -rf $T2 && mkdir -p $T2/udc-class/fake.usb $T2/net/usb0
cat > $T2/consent.c <<'EOF'
#include "../../../src/gadget.h"
#include "../../../src/hwput.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static int fails, binds_done;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
static unsigned ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
}
static void after_bind(void) { binds_done++; }
static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) { fputs(text, f); fclose(f); }
}
static void udc(char *out, size_t n, const char *dir)
{
	char path[300];
	FILE *f;

	snprintf(path, sizeof path, "%s/UDC", dir);
	out[0] = '\0';
	if ((f = fopen(path, "r"))) { if (!fgets(out, (int)n, f)) out[0] = '\0'; fclose(f); }
	out[strcspn(out, "\n")] = '\0';
}
static void settle(void)
{
	for (int i = 0; i < 200 && !gadget_idle(); i++) { gadget_pump(); usleep(5000); }
	gadget_pump();
}
int main(int argc, char **argv)
{
	char dir[200], uclass[260], gudc[260], net[260], path[300], now[64];

	(void)argc;
	snprintf(dir, sizeof dir, "%s", argv[1]);
	snprintf(uclass, sizeof uclass, "%s/udc-class", dir); /* not "udc": UDC beside it on a Mac disk */
	snprintf(gudc, sizeof gudc, "%s/UDC", dir);
	snprintf(net, sizeof net, "%s/net", dir);
	snprintf(path, sizeof path, "%s/udc-class/fake.usb/state", dir);
	put(path, "configured\n");
	put(gudc, "\n");
	gadget_init(&(gadget_cfg){ NULL, uclass, gudc, net, "usb0", "10.42.0.2", true, after_bind, ms, NULL });

	/* 1. a computer's power: usbrole binds the gadget, nobody answered */
	put(gudc, "fake.usb\n");
	CHECK(gadget_link(-1), "a gadget bound by usbrole does not read as bound");
	CHECK(!gadget_ours(), "a gadget bound by usbrole counts as the player's answer");
	settle();
	CHECK(binds_done == 0, "a gadget bound by usbrole ran the launcher's after_bind (its network)");

	/* 2. the player picks File Transfer: the launcher's own request */
	CHECK(gadget_link(1), "File Transfer's request over a bound gadget: not on");
	CHECK(gadget_ours(), "File Transfer's request is not the launcher's own link");
	CHECK(gadget_idle(), "File Transfer over a bound gadget started a job (a second bind)");
	settle();
	udc(now, sizeof now, dir);
	CHECK(!strcmp(now, "fake.usb"), "File Transfer over a bound gadget changed its UDC: '%s'", now);

	/* 3. the screen closes, Charge Only, or the cable out: let go */
	gadget_link(0);
	CHECK(!gadget_ours(), "the link let go is still the launcher's");
	settle();
	udc(now, sizeof now, dir);
	CHECK(now[0] == '\0', "the link let go left the gadget bound: '%s'", now);

	/* 4. the next computer, usbrole's bind again, Charge Only meanwhile */
	put(gudc, "fake.usb\n");
	CHECK(gadget_link(-1) && !gadget_ours(), "the next computer's bind by usbrole counts as an answer");

	/* 5. the launcher's own bind (Developer (SSH) after a let-go): after_bind once */
	put(gudc, "\n");
	CHECK(gadget_link(1) && gadget_ours(), "the launcher's own bind is not its link");
	settle();
	udc(now, sizeof now, dir);
	CHECK(!strcmp(now, "fake.usb") && binds_done == 1, "the launcher's own bind: UDC '%s', after_bind %d times (want once)",
	      now, binds_done);

	/* 6. no gadget at all: asked for, nothing to bind, not ours */
	snprintf(path, sizeof path, "%s/UDC", dir);
	unlink(path);
	gadget_link(0);
	settle();
	CHECK(!gadget_link(1) && !gadget_ours(), "no gadget, and the request counts as a link");
	if (!fails)
		printf("  ok   src/gadget.c: a gadget bound by usbrole is bound, not the player's answer (no after_bind); "
		       "File Transfer over it is the launcher's own link with no second bind; let go, it is unbound and not "
		       "the launcher's; the launcher's own bind runs after_bind once\n");
	return fails != 0;
}
EOF
if cc -std=gnu11 -Wall -Wextra -Werror -O1 -o $T2/consent $T2/consent.c src/gadget.c src/hwput.c src/klog.c \
	src/cablefresh.c src/linkowner.c src/linksteps.c 2>$T2/cc.log; then
	$T2/consent "$PWD/$T2" 2>$T2/run.log || { fails=$((fails + 1)); echo "  (its log: $T2/run.log)"; }
else
	bad "src/gadget.c's consent did not build ($T2/cc.log): no gadget_ours?"
fi

# 5. Computer Connected: not for a handheld
grep -q 'computer=%d role=%s auto=%d paused=%d fed=%s there=%s contact=%u%s\\n",' $R/usbrole.c &&
	awk '/^static void fed_look\(void\)/ { f = 1 } f && /fed_word = ur_fed_word\(told, fed\.data_was, conf\);/ { w = 1 }
	     f && /^}/ { exit } END { exit !w }' $R/usbrole.c &&
	ok "usbrole's state line says fed= (ur_fed_word of the data port's power and the gadget's configuration)" ||
	bad "usbrole's state line has no fed=, or fed_look does not keep it from ur_fed_word"
awk '/^static unsigned follow_pin\(void\)/ { f = 1 } f && /fed_follow\(strcmp\(want, "device"\) \? 0 : in\.vbus, ext\);/ { a = NR }
     f && a && NR > a && /write_state\(&in, want\);/ { w = 1 } f && /^}/ { exit } END { exit !w }' $R/usbrole.c &&
	awk '/p\[2\]\.revents & \(POLLPRI \| POLLERR\)/ { p = 1 } p && /again = follow_pin\(\);/ { g = 1 }
	     p && /^\t\t}$/ { exit } END { exit !g }' $R/usbrole.c &&
	ok "fed= is written after each look at the port and at each change of the UDC's state (the host's configuration)" ||
	bad "usbrole does not write its state line after fed_follow, or not at the UDC's state change"
WORDS=$(awk '/^const char \*ur_fed_word\(/ { f = 1 }
	     f { while (match($0, /"[^"]*"/)) { print substr($0, RSTART + 1, RLENGTH - 2); $0 = substr($0, RSTART + RLENGTH) } }
	     f && /^}/ { exit }' $R/rule.c | LC_ALL=C sort | tr '\n' ' ')
LWORDS=$(sed -n 's/.*static const char \*const words\[\] = { \(.*\) };.*/\1/p' src/usbpower.c | tr -d '",' | tr ' ' '\n' |
	grep . | LC_ALL=C sort | tr '\n' ' ')
[ -n "$WORDS" ] && [ "$WORDS" = "$LWORDS" ] &&
	ok "usbrole's fed= words are the launcher's ($WORDS)" ||
	bad "usbrole's fed= words '$WORDS' are not the launcher's '$LWORDS'"
grep -q 'g_want = !g_said && fed_lets_say();' src/usblink.c &&
	awk '/^static bool fed_lets_say\(void\)/ { f = 1 } f && /p\.fed == USBPOWER_FED_HANDHELD/ { h = 1 } h && /g_said = true;/ { a = 1 }
	     f && /^}/ { exit } END { exit !a }' src/usblink.c &&
	grep -q 'bool plat_usb_power(usb_power \*out) { return usbpower_read(USBROLE_RUN, out); }' src/device/usbhost.c &&
	grep -q '^#include "usbhost.c"$' src/device/pixel2.c &&
	ok "the launcher tells of a computer only once usbrole says, and never of a handheld (the Pixel 2 reads usbrole's state)" ||
	bad "src/usblink.c does not wait for fed= before Computer Connected, or does not take \"handheld\" as no computer"

# 6. USB Drive: the drive is the gadget's one configuration
D=plastron/buildroot/package/usbdrive
dfn() { awk -v f="$1" 'index($0, f) == 1 { on = 1 } on { print } on && /^}/ { exit }' $D/src/usbdrive.c; }
dfn 'static bool export_on(void)' | awk '/if \(cfg_aside\(GADGET, &aside\)\) \{/ { a = NR } a && !r && /return false;/ { r = NR }
	/luns_on\(GADGET, / { m = NR } /gadget_bind\(true\)/ { b = NR }
	END { exit !(a && r && m && b && a < r && r < m && m < b) }' &&
	grep -q '"%s/configs/c.1/mass_storage.0"' $D/src/luns.c &&
	dfn 'static void export_off(void)' | grep -q 'if (cfg_back(GADGET, &aside))' &&
	grep -q '$(@D)/cfgaside.c' $D/usbdrive.mk &&
	ok "USB Drive offers the drive alone: the other configurations (the Pixel 2's c.2) set aside before it goes in c.1, made again after" ||
	bad "usbdrive's export leaves other configurations beside the drive (a Mac set c.2: no drive, and 450 mA as for a handheld), or does not make them again, or usbdrive.mk does not build cfgaside.c"

if [ "$fails" -gt 0 ]; then
	echo "usbfed-check: $fails failed"
	exit 1
fi
echo "usbfed-check: all passed"
