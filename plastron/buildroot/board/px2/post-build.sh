#!/bin/sh
# Install the developer's SSH public key, if local/authorized_keys exists.
# local/ is gitignored, so the key never lands in the repository. A release
# build (PLASTRON_RELEASE=1, set by scripts/release.sh) takes it out instead:
# the key would let its owner into every card written from the image, and
# without one nobody can log in, as root has no password and dropbear turns
# down an empty one.
set -eu
KEYS=$BR2_EXTERNAL_PX2_PATH/../local/authorized_keys
# A worktree has no local/ of its own: the main checkout's key, which
# plastron's Makefile mounts here for it
[ -f "$KEYS" ] || KEYS=/plastron-keys/authorized_keys

if [ "${PLASTRON_RELEASE:-0}" = 1 ]; then
	rm -rf "$TARGET_DIR/root/.ssh"
	# And dropbear never starts at boot, as nobody could log in to it. The
	# program stays, as the package list says: ZyperOS's USB File Transfer
	# runs it while that screen is open, on the cable's address alone, with
	# the screen's PIN as root's password in a mount namespace of its own
	# (ZyperOS src/sshlink.h). Nothing else runs it.
	# QEMU's image (px2sim's) keeps it: SSH is how ZyperOS's tools/qemu-run.sh
	# drives the VM, with the key QEMU hands it at boot and no key in the
	# image (board/qemu/post-build.sh)
	grep -qx 'BR2_PACKAGE_PX2SIM=y' "$BR2_CONFIG" ||
		rm -f "$TARGET_DIR/etc/init.d/S50dropbear"
elif [ -f "$KEYS" ]; then
	install -d -m 700 "$TARGET_DIR/root/.ssh"
	install -m 600 "$KEYS" "$TARGET_DIR/root/.ssh/authorized_keys"
fi

# ZyperOS's version, as a number, into its init script, so a boot compares the
# card's against it without reading the image's VERSION file. Worked out by
# the init script's own version_of, so the two can't disagree.
INIT=$TARGET_DIR/etc/init.d/zyperos
SEED_VERSION=$TARGET_DIR/usr/share/zyperos/card/ZyperOS/VERSION
if [ -f "$INIT" ] && [ -f "$SEED_VERSION" ]; then
	eval "$(sed -n '/^version_of()/,/^}/p' "$INIT")"
	version_of "$SEED_VERSION" && sed -i "s/^SEED_V=.*/SEED_V=$v/" "$INIT"
	grep "^SEED_V=" "$INIT"
fi

# The side lights' battery (package gauge) is in every image but that of a
# handheld with no such lights (the BatleXP G350's, configs/g350_defconfig).
# There, init would run the program it names again every second, and never
# find it: the inittab line goes, with its comment.
grep -qx 'BR2_PACKAGE_GAUGE=y' "$BR2_CONFIG" ||
	sed -i -e '/^# The battery on the lights on the side$/d' \
		-e '\#^::respawn:/usr/sbin/gauge$#d' "$TARGET_DIR/etc/inittab"

# The headphone jack's switch (package jackswitch) the same way: not in the
# image of a handheld whose device tree has no jack switch (the Anbernic
# RG35XX SP's, configs/rg35xxsp_defconfig), where it would find no
# SW_HEADPHONE_INSERT device, wait 10 s, end, and be started again for ever.
grep -qx 'BR2_PACKAGE_JACKSWITCH=y' "$BR2_CONFIG" ||
	sed -i -e '\#^::respawn:/usr/sbin/jackswitch$#d' "$TARGET_DIR/etc/inittab"

# Finder leaves .DS_Store files in the overlay folders on a Mac
find "$TARGET_DIR" -name .DS_Store -delete

# The games partition's mount point, made here rather than at boot, as on the
# Brick: on a squashfs root nothing can be made at boot, and datapart's mkdir
# would fail, leaving the card unmounted and ZyperOS with nowhere to start from
mkdir -p "$TARGET_DIR/mnt/SDCARD"

# The second card slot's owner (package/cardslot), where the image has one:
# started by init with respawn, after the battery's gauge (or, in an image with
# no gauge, the BatleXP G350's, after usbrole), as the other daemons are.
# The line is added here, from what the image installed,
# because the inittab is the overlay's (board/zyperos), which every
# Pixel 2, R36S and G350 image shares, and a respawn line for a program the
# image lacks would start it again and again
if [ -x "$TARGET_DIR/usr/sbin/cardslot" ]; then
	INITTAB=$TARGET_DIR/etc/inittab
	GAUGE='::respawn:/usr/sbin/gauge'
	grep -qxF "$GAUGE" "$INITTAB" || GAUGE='::respawn:/usr/sbin/usbrole'
	if ! grep -qxF "$GAUGE" "$INITTAB"; then
		echo "post-build: $INITTAB has no \"$GAUGE\" line to start cardslot after" >&2
		exit 1
	fi
	if ! grep -qxF '::respawn:/usr/sbin/cardslot' "$INITTAB"; then
		awk -v g="$GAUGE" '{ print } $0 == g { print "# The second card slot: its card found, checked, mounted (package/cardslot)"; print "::respawn:/usr/sbin/cardslot" }' \
			"$INITTAB" > "$INITTAB.new"
		mv "$INITTAB.new" "$INITTAB"
	fi
	[ -f "$TARGET_DIR/etc/default/cardslot" ] || {
		echo "post-build: cardslot is installed but the board has no etc/default/cardslot" >&2
		exit 1
	}
fi

# The ports' part of the system, as on the Brick (board/zyperos/ports-post-build.sh)
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/ports-post-build.sh" "$TARGET_DIR"

# The system bus and Bluetooth stack start on demand. A separate SysV
# start would race the launcher's saved Bluetooth preference.
rm -f "$TARGET_DIR/etc/init.d/S30dbus-daemon"
if grep -qx 'BR2_PACKAGE_USBROLE_BLUETOOTH=y' "$BR2_CONFIG"; then
	rm -f "$TARGET_DIR/etc/init.d/S40bluetoothd"
	for name in bluetooth bluealsa; do
		dir=$TARGET_DIR/var/lib/$name
		if [ -d "$dir" ] && [ ! -L "$dir" ]; then rmdir "$dir"; fi
		ln -sfn "/run/usb-bt/$name" "$dir"
	done
	for item in rtl8723d_fw rtl8723d_config rtl8821c_fw rtl8821c_config; do
		[ -s "$TARGET_DIR/lib/firmware/rtl_bt/$item.bin" ] || {
			echo "USB Bluetooth firmware missing: $item.bin" >&2
			exit 1
		}
	done
	for item in etc/init.d/bluetooth usr/lib/zyperos/usb-bt usr/libexec/bluetooth/bluetoothd \
		usr/bin/bluetoothctl usr/bin/bluealsa usr/bin/gdbus usr/bin/hcitool usr/bin/python3 \
		usr/bin/dbus-daemon usr/bin/dbus-uuidgen usr/bin/bluealsa-aplay usr/sbin/iw \
		usr/share/zyperos/card/ZyperOS/btplayer; do
		[ -x "$TARGET_DIR/$item" ] || { echo "USB Bluetooth missing: $item" >&2; exit 1; }
	done
	for item in usr/share/zyperos/card/ZyperOS/bt-alsa.sh etc/bluetooth/usb.conf \
		usr/lib/alsa-lib/libasound_module_pcm_bluealsa.so \
		lib/firmware/rtw88/rtw8723d_fw.bin lib/firmware/rtw88/rtw8821c_fw.bin; do
		[ -s "$TARGET_DIR/$item" ] || { echo "USB radio missing: $item" >&2; exit 1; }
	done
	for module in btusb btrtl bluetooth rfcomm rtw88_8723du rtw88_8821cu; do
		[ -n "$(find "$TARGET_DIR/lib/modules" -name "$module.ko*" -print -quit)" ] || {
			echo "USB radio module missing: $module" >&2
			exit 1
		}
	done
fi

# The licenses, on the card where a player can find them: a Licenses folder
# beside ZyperOS's, which the first boot and every ZyperOS update copy onto the
# card with it. plastron's notice and this image's package list, Diatom's
# notice, and ZyperOS's
SEED_CARD=$TARGET_DIR/usr/share/zyperos/card
if [ -d "$SEED_CARD" ]; then
	L=$SEED_CARD/Licenses
	mkdir -p "$L"
	cp "$BR2_EXTERNAL_PX2_PATH/../THIRD-PARTY.md" "$L/plastron.md"
	cp "$BR2_EXTERNAL_PX2_PATH/board/px2/third-party-packages.md" "$L/plastron-packages.md"
	[ -f /zyperos/diatom/THIRD-PARTY.md ] && cp /zyperos/diatom/THIRD-PARTY.md "$L/Diatom.md"
	[ -f "$SEED_CARD/ZyperOS/THIRD-PARTY-LICENSES.md" ] && cp "$SEED_CARD/ZyperOS/THIRD-PARTY-LICENSES.md" "$L/ZyperOS.md"
	ls "$L"
fi

# System Update's index of the image's ZyperOS folder (ZyperOS's
# docs/updates.md): every file by SHA-256 and size, which the first update
# compares against to download only what changed. Written again here, after
# Buildroot has stripped the programs and the cores: the index the package
# wrote when it installed them (ZyperOS's mk/payload.sh) is out of date by
# then, and an update read against it took every core for changed (found on
# the device, 2026-11-05: 31 files and 65 MB for a 25 MB update).
SEED_Z=$SEED_CARD/ZyperOS
if [ -f "$SEED_Z/.files" ]; then
	( cd "$SEED_Z" && find . -type f ! -path ./.files | sed 's|^\./||' | LC_ALL=C sort |
	  while IFS= read -r f; do
		printf '%s %s %s\n' "$(sha256sum "$f" | cut -c1-64)" "$(wc -c < "$f" | tr -d ' ')" "$f"
	  done ) > "$SEED_Z/.files.new"
	mv "$SEED_Z/.files.new" "$SEED_Z/.files"
	echo "post-build: $(wc -l < "$SEED_Z/.files") files in ZyperOS/.files"
fi
