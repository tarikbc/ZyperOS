#!/bin/sh
# The TrimUI Smart Pro S's part of ZyperOS's card script: sourced by
# launch.sh (sd/zyperos/launch.sh) before anything else, never run.
# mk/payload.sh puts it beside launch.sh as ZyperOS/device.sh.
#
# Its own system (plastron's board/smartpros): Allwinner's 5.15 kernel for
# the A523, its display on DRM, as the GKD Pixel 2's, so the launcher, Diatom
# and your PICO-8 draw through KMS with ARM's Mali driver, which ZyperOS
# Installer puts on the card. Its Wi-Fi is its own chip, the AIC8800, whose
# driver comes in when Wi-Fi is on, after ZyperOS's first frame. What it does
# not have yet, until each is tried on a Smart Pro S: Bluetooth, ports,
# portkeys, Flash Drive.

export USERDATA_PATH=$SDCARD/.userdata/smartpros
export SDL_VIDEODRIVER=kmsdrm SDL_RENDER_DRIVER=opengles2
# .asoundrc named as a top-level ALSA config file, as on the Brick
# (sd/brick/device.sh says why): the .asoundrc in HOME, which launch.sh sets
# to USERDATA_PATH
export ALSA_CONFIG_PATH=/usr/share/alsa/alsa.conf:$USERDATA_PATH/.asoundrc

# A charger plugged in during a power-off: plastron's lastoff, the
# power-off's last step (/etc/default/lastoff names the AXP2202's USB input,
# as on the Brick), restarts it for the charging screen
HAS_OFF_PENDING=1
HAS_ZYHOME=1       # HOME, or MENU+START held: zyhome reads them from src/device/smartpros_input.h
# Your PICO-8 (ZyperOS/pico8/PICO-8.sh): its panel off the DRM display, as on
# the Pixel 2, and sppad's pad as SDL knows it (BUS_VIRTUAL, "Smart Pro S
# Gamepad", its CRC-16 9969), the d-pad's four from SDL's button 11
# (src/device/smartpros_input.h)
export ZYPEROS_SDL_PAD="06006999536d6172742050726f205300,Smart Pro S Gamepad," ZYPEROS_SDL_PAD_CRC=9969 \
	ZYPEROS_SDL_PAD_DPAD=11

# The boot partition, which the system keeps read-only at /boot for its
# closed files: what ZyperOS Installer left there for a card's first start
# (launch.sh: your PICO-8), already there
device_boot_mount() { [ -d /boot ] && BOOT_DIR=/boot; }

WIFI_DOWN="the radio did not come up"

# Wi-Fi once ZyperOS has drawn its first frame, as on the Smart Pro: the
# chip's driver and firmware stay out of ZyperOS's way to its first frame.
# There is no splash yet whose end says so here: ZyperOS's own mark among
# the start's ("first frame" in /tmp/boot-times, src/device/pixel2.c) does.
# Bounded: a ZyperOS that never draws holds it 20 s at most.
radios_after_first_frame() {
	i=0
	while [ $i -lt 200 ] && ! grep -q ' first frame$' /tmp/boot-times 2> /dev/null; do
		sleep 0.1
		i=$((i + 1))
	done
	[ "$WIFI" = 1 ] && wifi_on &
}
device_radios() { [ "$WIFI" = 1 ] && radios_after_first_frame; }
