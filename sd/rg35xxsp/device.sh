#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RG35XX SP's part of ZyperOS's card script: sourced by launch.sh
# (sd/zyperos/launch.sh) before anything else, never run. mk/payload.sh puts
# it beside launch.sh as ZyperOS/device.sh.
#
# The Pixel 2's system with what this board is: a built-in radio (RTL8821CS on
# SDIO, rtw88) and no Bluetooth, a USB-C port that is both charger and data,
# a panel that is not turned, and a d-pad with no sticks. Its payload carries
# zyhome and the updater (src/device/rg35xxsp_build.c), and nothing built for
# the Pixel 2's ports.

export USERDATA_PATH=$SDCARD/.userdata/rg35xxsp

HAS_PORTS=0        # port scripts are bash, and this image has none
HAS_PORTMASTER=0   # its files are in the Pixel 2's payload only
HAS_PORTKEYS=0     # not in its payload (src/device/rg35xxsp_build.c)
HAS_PORT_STILL=0   # a port's loading screen has nothing to hold here
HAS_PORT_TURN=0    # its panel is not turned
HAS_ZYHOME=1       # MENU+START held: zyhome knows its keys (tools/zyhome.c)
HAS_USBDRIVE=0     # Flash Drive: its OTG port as a USB device is untried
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

# The mini-HDMI port (src/device/rg35xxsp_hdmi.h). SDL in the launcher and
# Diatom each take the first connected display, so there is only ever one:
# the TV with the panel forced off, or the panel. The panel has no hotplug
# pin: once forced off, "detect" leaves it disconnected, and "on" is what
# gives it back. Its light goes with it.
BL_POWER=/sys/class/backlight/backlight/bl_power
device_display() {
	local c hdmi= card panel= st= was= want=on light=0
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
	echo detect > "$hdmi/status" 2>> "$LOG" || return 1
	read -r st < "$hdmi/status" || return 1
	read -r was < "$panel/status" || return 1
	[ "$st" = connected ] && { want=off; light=4; }
	case $want:$was in
	on:connected|off:disconnected) ;;
	*)
		echo "$want" > "$panel/status" 2>> "$LOG" || return 1
		echo "$light" > "$BL_POWER" 2>> "$LOG"
		;;
	esac
	read -r was < "$panel/status" || return 1
	echo "display: HDMI $st, the panel ${panel##*/} $was" >> "$LOG"
	case $want:$was in
	on:connected|off:disconnected) DISPLAY_ROUTE=$want ;;
	*) echo "display: the panel did not take the requested state ($want)" >> "$LOG"; return 1 ;;
	esac
}
