#!/bin/sh
# Assemble out/sdcard.img from the kernel, device tree, boot script, root
# filesystem and the bootloader (Rockchip's pieces with our U-Boot; make
# bootloader).
set -eu
BOARD_DIR=$(dirname "$0")

cp "$BOARD_DIR/bootloader/u-boot-px2.bin" "$BINARIES_DIR/"
# The kernel LZ4-compressed too, 7.1 MB for 13.8, which slot a gets as a/Image
# (genimage.cfg) and the system pack as boot/lz4/Image (zyperos.flavor's
# SYSTEM_BOOT_LZ4). U-Boot reads the card at about 22 MB/s, and its
# patches/0007 unpack the kernel in 0.13 s: U-Boot's part of the start is
# 0.17 s shorter. The Brick's own command (board/brick/post-image.sh),
# whose frames U-Boot's booti unpacks. host-lz4 is built for the root's LZ4
# squashfs (px2_defconfig)
"$HOST_DIR/bin/lz4" -9 -f -q --no-frame-crc "$BINARIES_DIR/Image" "$BINARIES_DIR/Image.lz4"
# USB Wi-Fi on AIC8800D80 adapters (package/aic8800): the root has the
# driver for the chip's aliases, its firmware with each file's sum and the
# eject configs for the USB drive they show first, or the image is not made
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/aic8800-check.py" --target "$TARGET_DIR"
# boot.scr, bootstate.txt, genimage, and root B as partition 4
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/post-image-slots.sh" "$BOARD_DIR"
