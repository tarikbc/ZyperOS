################################################################################
#
# aic8800-firmware: the AIC8800D80's firmware, linux-firmware's
#
################################################################################

AIC8800_FIRMWARE_VERSION = c46910a4cbd8332ac45205424c5383dfbcb99ac5
AIC8800_FIRMWARE_SITE = /smartpros-aic
AIC8800_FIRMWARE_SITE_METHOD = local
AIC8800_FIRMWARE_LICENSE = LicenseRef-LICENSE.aic
AIC8800_FIRMWARE_LICENSE_FILES = LICENSE.aic

AIC8800_FIRMWARE_FILES = fmacfw_8800d80_u02.bin fw_adid_8800d80_u02.bin fw_patch_8800d80_u02.bin \
	fw_patch_table_8800d80_u02.bin aic_userconfig_8800d80.txt

define AIC8800_FIRMWARE_INSTALL_TARGET_CMDS
	$(foreach f,$(AIC8800_FIRMWARE_FILES),
		$(INSTALL) -D -m 0644 $(@D)/$(f) $(TARGET_DIR)/lib/firmware/aic8800d80/$(f))
endef

$(eval $(generic-package))
