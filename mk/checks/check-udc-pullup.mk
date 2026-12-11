CHECKS += check-udc-pullup
#| the Brick's and the Smart Pro's USB device controller leaves a pull-up that is already on alone
#| (kernel patch 0052, as dwc3 does since 69e131d1ac4e), so a second connect on `soft_connect` while
#| a computer has the gadget configured no longer sets its speed to unknown and kills the link: read
#| from the patches as `scripts/build-brick-kernel.sh` applies them, the guard in
#| `sunxi_udc_set_pullup()` just before it enables or disables, the state in `struct sunxi_udc`, set
#| after `sunxi_udc_enable()`'s connect (with a gadget driver only) and cleared after
#| `sunxi_udc_disable()`'s; no later patch, those of every A133 board's included, touches the driver
#| or takes a line of it out; the Smart Pro's kernel takes the Brick's patches; and the kernel of
#| every handheld in config/handhelds whose image's flavor (its own, or the one config/handhelds says
#| carries it) says `SOC=a133`, its defconfig as its patches
#| leave it (`tools/kernelcfg.sh`), builds the driver

check-udc-pullup:
	@sh tools/udc-pullup-check.sh
