# The RG35XX SP's part of boot.scr, before board/zyperos/bootstate.cmd (which
# slot boots) and board/rg35xxsp/boot-slot.cmd (the slot's kernel, initramfs
# and device tree): what board/zyperos/post-image-slots.sh puts in front of
# them.
#
# Nothing is set up here as it is on the Brick, whose prelude writes the PLL
# registers its boot0 leaves to the script: the H700's own boot loader starts
# them (u-boot's sun50i_h616 clock init).

# No wait before the boot command: the defconfig's BOOTDELAY is 0 already
# (board/rg35xxsp/u-boot/u-boot-rg35xxsp.fragment), and the script says it too,
# for an env saved on the card that carries another value. That one is read
# before this line runs, so it only takes effect from the next start.
setenv bootdelay 0

# Where bootstate.cmd reads and writes: the card's boot partition, the FAT one,
# partition 1 of the SD card (mmc 0, genimage.cfg's at 4 MiB). U-Boot's distro
# boot sets these three too, when it finds boot.scr; setting them here is what
# lets the same script run from a `source` at the prompt, and keeps it off what
# another target left set.
setenv devtype mmc
setenv devnum 0
setenv distro_bootpart 1
# When neither slot starts (board/zyperos/start-refused.cmd): off, by the
# AXP717's power-off, bit 0 of its register 0x27, as SPL and TF-A do it.
# U-Boot's poweroff sets the AXP152's bit, in another register, and this chip
# stays on. The register's other bits are settings, so they are read first
# and written as they were.
setenv zy_off 'i2c dev 0 && i2c read 34 27 1 ${zy_state} && setexpr.b zy_pm *${zy_state} "|" 1 && i2c mw 34 27 ${zy_pm}'

# The kernel's load address, 2 MiB aligned; U-Boot's default, 0x40080000, is
# not, and booti then first moves the whole Image up to the next 2 MiB, which
# measured 245 ms on the Pixel 2 with the same code (board/px2/boot-prelude.cmd).
# The SP's 29 MB Image ends well below kernel_comp_addr_r, 0x44000000, where
# Image.lz4 is unpacked from.
setenv kernel_addr_r 0x40200000

# No charger starts the SP: u-boot's AXP717 patch (board/rg35xxsp/u-boot/
# patches/0002) powers it off again when USB power alone brought it up, so a
# start here is a button's and is counted by bootstate.cmd's trial. The Brick
# says the same; its U-Boot sets the variable, this one has no reason to have
# another value.
setenv zy_charge 0

# The four pins that newer boards tell their memory by, PH6, PH7, PH8 and
# PH10, read as inputs that are pulled up, for the log (README, "The two
# memories"). Asked for here and read below: the card's file in between is
# longer than a pull-up needs. Only these four pins' bits change, and each
# register goes back as it was.
setexpr.l zy_cfg0 *0x0300b0fc
setexpr.l zy_cfg1 *0x0300b100
setexpr.l zy_pull *0x0300b118
setexpr.l zy_pins ${zy_cfg0} "&" 0x00ffffff
mw.l 0x0300b0fc ${zy_pins}
setexpr.l zy_pins ${zy_cfg1} "&" 0xfffff0f0
mw.l 0x0300b100 ${zy_pins}
setexpr.l zy_pins ${zy_pull} "&" 0xffcc0fff
setexpr.l zy_pins ${zy_pins} "|" 0x00115000
mw.l 0x0300b118 ${zy_pins}

# The panel: SP units come with one of two panels, and the card cannot tell
# which one a unit has (board/rg35xxsp/dts/README has both trees). Both are
# built and on the card (post-image.sh, genimage.cfg), and the plus panel is
# the default, today's card. rg35xxsp-boot.txt on the boot partition picks one,
# so a tester with the other panel edits that line on any computer and starts
# the unit again, with nothing to rebuild.
setenv zy_panel_default plus
setenv zy_handheld
# The tester's own settings, zy_panel= and zy_handheld= KEY=VALUE lines, read
# over the ones above. Loaded where the kernel goes next: nothing else is
# there yet.
# -r: with the line ends of Windows too, whose mark would else stay at the end
# of each word; the line's end written behind the file first is for a last line
# without one (board/r36s/boot-prelude.cmd says why)
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /rg35xxsp-boot.txt; then
	setexpr zy_end ${kernel_addr_r} + ${filesize}
	mw.b ${zy_end} 0a
	setexpr zy_end ${filesize} + 1
	env import -t -r ${kernel_addr_r} ${zy_end} zy_panel zy_handheld
fi
# An empty line, and a name the card does not know, are the plus panel
if test -z "${zy_panel}"; then
	setenv zy_panel ${zy_panel_default}
fi
if test "${zy_panel}" = "v2"; then
	setenv zy_dtb rg35xxsp-v2panel.dtb
else
	setenv zy_dtb rg35xxsp.dtb
fi

# The pins, for the kernel's line. zystrap=580 is PH6 low, read on one SP that
# runs with LPDDR3's settings. 5c0 is all four high, what LPDDR4 should give:
# expected, not read on a unit yet
setexpr.l zy_pins *0x0300b10c
setexpr.l zy_pins ${zy_pins} "&" 0x5c0
setenv zy_strap "zystrap=${zy_pins}"
mw.l 0x0300b118 ${zy_pull}
mw.l 0x0300b0fc ${zy_cfg0}
mw.l 0x0300b100 ${zy_cfg1}
