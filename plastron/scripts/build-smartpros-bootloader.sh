#!/bin/sh
# The TrimUI Smart Pro S's boot loader: TF-A's BL31 for the A523, then
# U-Boot with it, as one file (u-boot-sunxi-with-spl.bin) that goes 128 KiB
# into the card, SPL first and U-Boot's FIT (BL31, U-Boot, its device tree)
# right after it. Pinned sources plus board/smartpros/tf-a/patches and
# board/smartpros/u-boot/patches. Runs in plastron-brick-boot
# (docker/brick-boot), the Brick's boot loader compiler; output:
# /work/smartpros-boot/u-boot-sunxi-with-spl.bin.
#
# No SCP firmware: ZyperOS never suspends to RAM, so BL31 runs without the
# A523's management core (TF-A's native PSCI).
#
#   sh build-smartpros-bootloader.sh
set -eu

# U-Boot at v2027.01-rc4, the first release with the A523's DRAM setup and
# SPL to carry them a while; TF-A from Jernej Skrabec's a523-v4 branch
# (github.com/jernejsk/arm-trusted-firmware), the A523's port, not in TF-A
# itself yet
UBOOT_COMMIT=ddb50d58ee013903c11cb9a8f066cfe0b845b842
UBOOT_SHA256=edaee8b1fba1f7e5c7b580f3227eb65a7b3880b4a86bd566d0670d53e05d94a0
TFA_COMMIT=e019f64d91ff7c2dfbbfe7f76a14f240761b9edc
TFA_SHA256=a49c2492e9e5f83bd8ed821fe4761e4647e7b8599e0f4fdc01f7bc19ec03c89b

# What each says about itself, fixed, so the same sources always build the
# same bytes. The version suffix can be set for comparing with an older build.
TFA_BUILD_STRING=e019f64
TFA_TIMESTAMP='"12:00:00, Dec 12 2026"'
UBOOT_EPOCH=1797076800
UBOOT_LOCALVERSION=${UBOOT_LOCALVERSION--plastron}

BOARD=/src/buildroot/board/smartpros
W=/work/smartpros-boot
mkdir -p /work/dl "$W"

fetch() {
	[ -f "/work/dl/$1" ] || wget -q -O "/work/dl/$1" "$2"
	echo "$3  /work/dl/$1" | sha256sum -c - >/dev/null
}
fetch "u-boot-$UBOOT_COMMIT.tar.gz" \
	"https://github.com/u-boot/u-boot/archive/$UBOOT_COMMIT.tar.gz" "$UBOOT_SHA256"
fetch "tf-a-$TFA_COMMIT.tar.gz" \
	"https://github.com/jernejsk/arm-trusted-firmware/archive/$TFA_COMMIT.tar.gz" "$TFA_SHA256"

rm -rf "$W/tf-a" "$W/u-boot"
mkdir -p "$W/tf-a" "$W/u-boot"
tar -C "$W/tf-a" --strip-components=1 -xzf "/work/dl/tf-a-$TFA_COMMIT.tar.gz"
tar -C "$W/u-boot" --strip-components=1 -xzf "/work/dl/u-boot-$UBOOT_COMMIT.tar.gz"

cd "$W/tf-a"
for p in "$BOARD"/tf-a/patches/*.patch; do patch -p1 -F0 -s --batch < "$p"; done
make -s -j"$(nproc)" PLAT=sun55i_a523 DEBUG=0 \
	BUILD_STRING="$TFA_BUILD_STRING" BUILD_MESSAGE_TIMESTAMP="$TFA_TIMESTAMP" bl31

cd "$W/u-boot"
for p in "$BOARD"/u-boot/patches/*.patch; do patch -p1 -F0 -s --batch < "$p"; done
make -s trimui-smartpros_defconfig
SOURCE_DATE_EPOCH=$UBOOT_EPOCH make -s -j"$(nproc)" LOCALVERSION="$UBOOT_LOCALVERSION" \
	BL31="$W/tf-a/build/sun55i_a523/release/bl31.bin" SCP=/dev/null
cp u-boot-sunxi-with-spl.bin "$W/"
strings u-boot-sunxi-with-spl.bin | grep -m1 "^U-Boot SPL 20"
