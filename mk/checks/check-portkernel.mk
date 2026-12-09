CHECKS += check-portkernel
#| the kernel of each device whose ZyperOS runs ports (`HAS_PORTS=1` in its `sd/<device>/device.sh`)
#| mounts PortMaster's runtimes, squashfs files on the card that a port mounts through a loop
#| device: `BLK_DEV_LOOP`, `SQUASHFS` and `SQUASHFS_ZLIB` (gzip, mksquashfs's default and the
#| Westonpack runtime's) set in so many words, the last word on each, in the config its kernel is
#| built from, found from its plastron flavor (on the A133, `<board>_defconfig` as the Brick's kernel
#| patches and then the board's own leave it; else the custom config its Buildroot config names
#| with the kernel fragments over it: the Pixel 2's `linux.config`, the R36S's with its fragment);
#| a device with ports and no config found fails; and the Brick's patches as 1.1.1-rc.11 built its
#| kernel (without loop since the trim, and squashfs with LZ4 alone) fail on those two

check-portkernel:
	@sh tools/portkernel-check.sh
