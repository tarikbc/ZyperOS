################################################################################
#
# xr829-firmware: the XR829's Wi-Fi and Bluetooth firmware (see Config.in)
#
################################################################################

XR829_FIRMWARE_VERSION = sonic-pad-7f37a7f-trimui-1.1.1
XR829_FIRMWARE_SITE = /brick-xr829
XR829_FIRMWARE_SITE_METHOD = local
XR829_FIRMWARE_LICENSE = PROPRIETARY
# Not in the image either (ZyperOS's spec, section 7: the player's own copy):
# links where the kernel and Bluetooth look, into the boot partition's
# closed/, which the ZyperOS Installer fills
XR829_FIRMWARE_REDISTRIBUTE = NO

XR829_FIRMWARE_FILES = boot_xr829.bin fw_xr829.bin sdd_xr829.bin fw_xr829_bt.bin

# Checked before anything is installed, against board/brick/closed-files.txt
# (see Config.in for what they are): fw_xr829.bin TrimUI's own, the rest the
# Sonic Pad SDK's
XR829_FIRMWARE_CLOSED = sh $(BR2_EXTERNAL_PX2_PATH)/board/brick/closed-files.sh
define XR829_FIRMWARE_CHECK_FILES
	$(XR829_FIRMWARE_CLOSED) check xr829-firmware $(@D) || { \
		echo "xr829-firmware: the files in /brick-xr829 aren't the ones" \
			"expected (board/brick/closed-files.txt; make brick-fetch gets" \
			"them)" >&2; exit 1; }
endef
XR829_FIRMWARE_PRE_CONFIGURE_HOOKS += XR829_FIRMWARE_CHECK_FILES

# Each a link to its name in /boot/closed, as closed-files.txt names it, and
# the image's list of them (size, name on the card, sum and URL), which
# init.d/brick checks the card against at every start and System Update
# fetches what a card lacks by
define XR829_FIRMWARE_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/lib/firmware $(TARGET_DIR)/usr/share/zyperos/closed
	$(foreach f,$(XR829_FIRMWARE_FILES),
		$(XR829_FIRMWARE_CLOSED) link xr829-firmware $(f) $(TARGET_DIR)/lib/firmware/$(f))
	$(XR829_FIRMWARE_CLOSED) list xr829-firmware $(@D) > $(TARGET_DIR)/usr/share/zyperos/closed/xr829-firmware.list
endef

$(eval $(generic-package))
