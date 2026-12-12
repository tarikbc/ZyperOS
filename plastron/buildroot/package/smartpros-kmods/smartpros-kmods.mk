################################################################################
#
# smartpros-kmods: the TrimUI Smart Pro S's kernel modules, from make
# smartpros-kernel
#
################################################################################

SMARTPROS_KMODS_VERSION = local
SMARTPROS_KMODS_SITE = /work/$(PLASTRON_DEVICE)-kernel/images
SMARTPROS_KMODS_SITE_METHOD = local
SMARTPROS_KMODS_LICENSE = GPL-2.0
# Built from the kernel's source, which plastron names (THIRD-PARTY.md):
# legal-info points there rather than packing the built modules
SMARTPROS_KMODS_REDISTRIBUTE = NO

# Wi-Fi's, in the order init.d/wpa_supplicant loads them; Bluetooth's come
# with Bluetooth, once it is tried on a Smart Pro S
SMARTPROS_KMODS_FILES = cfg80211.ko aic8800_bsp.ko aic8800_fdrv.ko

define SMARTPROS_KMODS_INSTALL_TARGET_CMDS
	$(foreach m,$(SMARTPROS_KMODS_FILES),
		$(INSTALL) -D -m 0644 $(@D)/$(m) $(TARGET_DIR)/usr/lib/smartpros/$(m))
endef

$(eval $(generic-package))
