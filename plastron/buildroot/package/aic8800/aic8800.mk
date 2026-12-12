################################################################################
#
# aic8800: AIC's USB Wi-Fi driver for the AIC8800D80 and its firmware
# (see Config.in)
#
################################################################################

AIC8800_VERSION = 139780f220e8d9b3fe59d453996f208fc77ab9da
AIC8800_SITE = $(call github,shenmintao,aic8800d80,$(AIC8800_VERSION))
AIC8800_LICENSE = GPL-2.0-only (driver), PROPRIETARY (firmware)
AIC8800_LICENSE_FILES = LICENSE

# The two modules, nothing else of the tree. CONFIG_USE_FW_REQUEST: the
# firmware through the kernel's loader (request_firmware(), by
# "aic8800D80/<name>") instead of the driver opening a path itself.
# CONFIG_AIC_ZLP_QUIRK empty: its Bluetooth helper module is for one other
# adapter (368b:8d81) and hooks btusb, which this kernel does not build
AIC8800_MODULE_SUBDIRS = drivers/aic8800
AIC8800_MODULE_MAKE_OPTS = CONFIG_USE_FW_REQUEST=y CONFIG_AIC_ZLP_QUIRK=

# The AIC8800D80's USB firmware, as the tree has it at that commit, each
# file by its SHA-256: a tarball whose firmware is not these bytes stops the
# build. What aic_load_fw uploads to a U02 chip in normal mode (aic_load_fw/
# aic_compat_8800d80.c: the ADID, the patch and its ext0 part, the patch
# table, the fullmac firmware, its _h build for the chip's H variant) and the
# two text files both modules read (the user config, the power limits). Not
# the RF test firmware nor the Bluetooth ones: nothing here runs those modes
AIC8800_FIRMWARE = \
	fw_adid_8800d80_u02.bin:a526cbd02fcdc495f049f3ad6b5933cb08cd984b16790c716a060d582fee1a56 \
	fw_patch_8800d80_u02.bin:f0e2f5bbc17bc327ca7f1574ff55370dfd863d931514347bb4abc18a74f6218f \
	fw_patch_8800d80_u02_ext0.bin:ca738f5ea5aca6021c4f48b60ff35e835dfdaf072a8490e3ba8ba0a42440e3e5 \
	fw_patch_table_8800d80_u02.bin:9decb77435b7e9713e33e32da483d683b7329ed93b672b2d1b134031d7da5f67 \
	fmacfw_8800d80_u02.bin:23f2bed2ac0e8f7bda8f36df7defd30d9b928c97867f6f0f01f28d89dd78d670 \
	fmacfw_8800d80_h_u02.bin:c5c8c774dfae93aed71f8da7489e35159192135e4929591ea8a945b76deba6bd \
	aic_userconfig_8800d80.txt:56c039d10af63c888b18890f508968a143f034de279fd2c4ec7ee65133e3dbdb \
	aic_powerlimit_8800d80.txt:a21645878dd5a065c48eaf4aee36349d214fd43e530a47af23973e5e81b9904a

define AIC8800_CHECK_FIRMWARE
	$(foreach f,$(AIC8800_FIRMWARE),
		echo "$(lastword $(subst :, ,$(f)))  $(@D)/fw/aic8800D80/$(firstword $(subst :, ,$(f)))" | \
			sha256sum -c --status || { \
			echo "aic8800: fw/aic8800D80/$(firstword $(subst :, ,$(f))) is not the" \
				"file expected (its SHA-256, AIC8800_FIRMWARE)" >&2; exit 1; })
endef
AIC8800_POST_EXTRACT_HOOKS += AIC8800_CHECK_FIRMWARE

# The USB drive these adapters show first, by the ids the driver's own udev
# rules eject (aic.rules at that commit): a usb_modeswitch config for each,
# in the dispatcher's own folder, which usbrole looks in (package/usbrole)
AIC8800_STORAGE_IDS = 5721 5722 5723 5724 5725 5726 5727 572a 572c 572f 5730 5732

define AIC8800_INSTALL_FIRMWARE
	$(foreach f,$(AIC8800_FIRMWARE),
		$(INSTALL) -D -m 0644 $(@D)/fw/aic8800D80/$(firstword $(subst :, ,$(f))) \
			$(TARGET_DIR)/lib/firmware/aic8800D80/$(firstword $(subst :, ,$(f))))
	$(foreach id,$(AIC8800_STORAGE_IDS),
		mkdir -p $(TARGET_DIR)/etc/usb_modeswitch.d
		printf '%s\n' \
			"# An AIC8800 Wi-Fi adapter's USB drive (plastron's package/aic8800)" \
			"StandardEject=1" > $(TARGET_DIR)/etc/usb_modeswitch.d/a69c:$(id))
endef
AIC8800_POST_INSTALL_TARGET_HOOKS += AIC8800_INSTALL_FIRMWARE

$(eval $(kernel-module))
$(eval $(generic-package))
