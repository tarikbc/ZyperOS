#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RG35XX SP's part of ZyperOS's card script: sourced by launch.sh
# (sd/zyperos/launch.sh) before anything else, never run. mk/payload.sh puts
# it beside launch.sh as ZyperOS/device.sh.
#
# The Pixel 2's system with what this board is: a built-in radio (RTL8821CS on
# SDIO, rtw88) and no Bluetooth, a USB-C port that is both charger and data,
# a panel that is not turned, and a d-pad with no sticks. Its payload carries
# zyhome, the updater and the SP's portkeys (src/device/rg35xxsp_build.c).

export USERDATA_PATH=$SDCARD/.userdata/rg35xxsp

HAS_PORTS=1
HAS_PORTMASTER=1
HAS_PORTKEYS=1
rg35xxsp_ports_ready() (
    case $1 in
        anbernic,rg35xx-sp|anbernic,rg35xx-plus) ;;
        *) exit 1 ;;
    esac
    [ -x "$2/bin/bash" ] && [ -x "$2/usr/bin/python3" ] &&
    [ -x "$3/portkeys" ] && [ -x "$3/openbor/OpenBOR" ] &&
    [ -s "$2/usr/share/zyperos/rg35xxsp-ports.sha256" ] || exit 1
    cd "$3" || exit 1
    actual=$(sha256sum openbor/LICENSE openbor/LICENSE.libvpx openbor/OpenBOR portkeys \
        portmaster/control.txt portmaster/cover-dark.png portmaster/cover-light.png \
        portmaster/device.txt portmaster/harbourmaster-info.py portmaster/icon.png \
        portmaster/libgl_ZyperOS.txt portmaster/mod_ZyperOS.txt portmaster/pm-fix.py \
        portmaster/pm-install.py 2>/dev/null) || exit 1
    recorded=$(cat "$2/usr/share/zyperos/rg35xxsp-ports.sha256") || exit 1
    [ "$actual" = "$recorded" ]
)
if ! rg35xxsp_ports_ready "$(tr '\000' '\n' < /proc/device-tree/compatible | head -n 1)" "" "$ZYPEROS_DIR"; then
    HAS_PORTS=0
    HAS_PORTMASTER=0
    HAS_PORTKEYS=0
    export ZYPEROS_PORTS_UNAVAILABLE=1
else
    unset ZYPEROS_PORTS_UNAVAILABLE
fi
HAS_PORT_STILL=0   # a port's loading screen has nothing to hold here
HAS_PORT_TURN=0    # its panel is not turned
HAS_APPS=0         # no apps yet: nobody has started one on it
HAS_ZYHOME=1       # MENU+START held: zyhome knows its keys (tools/zyhome.c)
HAS_USBDRIVE=1     # plastron's usbdrive with board/rg35xxsp/usbdrive.h (usbrole owns the link)
# Only on an image whose usbdrive was built with them (its has line's
# usbdrive-hold, the zyperos package): 1.1.2's has the Pixel 2's, which here
# write the port beside usbrole and see no cable, so the card would be mounted
# with the computer still on it. These files can be newer than the image.
grep -Eq '^has( .*)? usbdrive-hold( |$)' /etc/zyperos/system 2> /dev/null || HAS_USBDRIVE=0
HAS_OFF_PENDING=1  # its power-off has the Pixel 2's last step (plastron's lastoff)
# The equalizer over a port's sound sits on the same H616 dmix every program
# mixes into (plastron's /etc/asound.conf), and a USB-C DAC on "usb".
EQ_SLAVE=mixed
EQ_SLAVE_USB=usb

# The boot partition, read-only, for what ZyperOS Installer left there for a
# card's first start (launch.sh: your PICO-8)
device_boot_mount() {
	mkdir -p /tmp/zyperos-boot &&
		mount -t vfat -o ro,noatime,nosuid,nodev /dev/mmcblk0p1 /tmp/zyperos-boot 2> /dev/null &&
		BOOT_DIR=/tmp/zyperos-boot
}
device_boot_unmount() { umount /tmp/zyperos-boot 2> /dev/null; }

# This boot's facts in its log: the model, the kernel's line (its slot, its
# panel's root), the memory, the kernel's lines on the panel, the power chip
# and the card, the input devices and the power supplies. In the background,
# so nothing waits on it.
device_log() {
	{
		echo "rg35xxsp: model $(tr -d '\0' < /proc/device-tree/model 2> /dev/null)"
		echo "rg35xxsp: cmdline $(cat /proc/cmdline 2> /dev/null)"
		grep -E '^(MemTotal|MemAvailable):' /proc/meminfo 2> /dev/null | sed 's/^/rg35xxsp: /'
		dmesg 2> /dev/null | grep -iE 'panel|drm|axp|mmc[0-9]|dcdc|rtw|gpio-keys|frame buffer device' |
			sed 's/^/kernel: /'
		grep -E '^(N|H|B):' /proc/bus/input/devices 2> /dev/null | sed 's/^/rg35xxsp: input /'
		# The AXP717's 0x22 and 0x26, read only: bit 1 of 0x22 is whether POWER
		# held cuts the power there, bits 3:2 of 0x26 are when (01, 6 s, as it
		# resets), which says if a hold can write the card first (hwdog)
		for f in /sys/bus/i2c/devices/*-0034; do
			f=${f##*/}
			echo "rg35xxsp: power chip 0x22 $(i2cget -f -y "${f%-0034}" 0x34 0x22) 0x26 $(i2cget -f -y "${f%-0034}" 0x34 0x26)"
		done
		for f in /sys/class/power_supply/*/uevent; do
			sed "s|^|rg35xxsp: $(basename "$(dirname "$f")") |" "$f"
		done 2> /dev/null
	} >> "$LOG" 2>&1 &
}

WIFI_DOWN="the radio did not come up"

# The radio is built in, so it is there at every start; what is not is whether
# it should be up (boot.env, read again, as ZyperOS rewrites it when the
# setting changes). Brought up once the splash ends, as on the Brick: loading
# the driver and firmware beside ZyperOS's startup made the shelf later, and
# a splash that never ends holds it 20 s at most.
radios_after_splash() {
	i=0
	while [ $i -lt 200 ] && pidof splash > /dev/null; do
		sleep 0.1
		i=$((i + 1))
	done
	[ "$WIFI" = 1 ] && wifi_on &
}
device_radios() { [ "$WIFI" = 1 ] && radios_after_splash; }

# A file named lid-off.txt at the top of the card: the lid is only read and
# logged, and closing it does nothing (src/lidrun.h). Looked at as ZyperOS
# starts.
if [ -e "$SDCARD/lid-off.txt" ]; then export ZYPEROS_LID=watch; fi

# The mini-HDMI port (src/device/rg35xxsp_hdmi.h). SDL in the launcher and
# Diatom each take the first connected display with a mode, so there is only one usable output:
# the TV with the panel forced off, or the panel. The panel has no hotplug
# pin: once forced off, "detect" leaves it disconnected, and "on" is what
# gives it back. Its light goes with it.
BL_POWER=/sys/class/backlight/backlight/bl_power
# The panel's connector and light set to `want` and `light`, and read back
display_set() {	# want light panel
	local was= power=
	read -r was < "$3/status" || return 1
	case $1:$was in
	on:connected|off:disconnected) ;;
	*)
		echo "$1" > "$3/status" 2>> "$LOG" || return 1
		;;
	esac
	read -r was < "$3/status" || return 1
	case $1:$was in
	on:connected|off:disconnected) ;;
	*) echo "display: the panel did not take the requested state ($1)" >> "$LOG"; return 1 ;;
	esac
	# The light may be out of step even if the connector is already right.
	if ! read -r power 2>> "$LOG" < "$BL_POWER"; then
		echo "display: could not read the panel's light" >> "$LOG"
		return 1
	fi
	[ "$power" != "$2" ] || return 0
	if ! echo "$2" > "$BL_POWER" 2>> "$LOG"; then
		echo "display: could not set the panel's light ($2)" >> "$LOG"
		return 1
	fi
	if ! read -r power 2>> "$LOG" < "$BL_POWER" || [ "$power" != "$2" ]; then
		echo "display: the panel's light did not take the requested state ($2)" >> "$LOG"
		return 1
	fi
}
device_display() {
	local c hdmi= card panel= st= was= mode= want=on light=0
	for c in /sys/class/drm/card[0-9]*-HDMI-A-[0-9]*; do
		[ -e "$c/status" ] && { hdmi=$c; break; }
	done
	[ -n "$hdmi" ] || { echo "display: no HDMI connector in this kernel" >> "$LOG"; return 0; }
	card=${hdmi##*/}
	card=${card%%-*}
	for c in /sys/class/drm/"$card"-*; do
		case ${c##*/} in *-HDMI-A-*|*-Writeback-*) continue ;; esac
		[ -e "$c/status" ] && { panel=$c; break; }
	done
	[ -n "$panel" ] || return 0
	if ! echo detect > "$hdmi/status" 2>> "$LOG" || ! read -r st < "$hdmi/status"; then
		st=unknown
	fi
	# A connected TV may have no modes. Leave the only usable display on.
	if [ "$st" = connected ]; then
		if IFS= read -r mode 2>/dev/null < "$hdmi/modes"; then
			case $mode in *[![:space:]]*) ;; *) mode= ;; esac
		else
			mode=
		fi
		if [ -n "$mode" ]; then
			want=off
			light=4
		else
			echo "display: HDMI connected with no modes, keeping the panel" >> "$LOG"
		fi
	fi
	if ! display_set "$want" "$light" "$panel"; then
		# A panel that will not go off keeps the picture, and the port is
		# forced off so that nothing draws on the TV: ending the boot over
		# a cable would be worse. The next "detect" above lets go of it.
		[ "$want" = off ] && display_set on 0 "$panel" &&
			echo off > "$hdmi/status" 2>> "$LOG" || return 1
		echo "display: the TV could not be used, the picture stays on the panel" >> "$LOG"
		want=on
	fi
	read -r was < "$panel/status"
	echo "display: HDMI $st, the panel ${panel##*/} $was" >> "$LOG"
	DISPLAY_ROUTE=$want
}
