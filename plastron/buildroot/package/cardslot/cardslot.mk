################################################################################
#
# cardslot: the second card slot's one owner (src/cardslot.h)
#
################################################################################

CARDSLOT_VERSION = 1.0
CARDSLOT_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/cardslot/src
CARDSLOT_SITE_METHOD = local
CARDSLOT_LICENSE = GPL-3.0+
CARDSLOT_LICENSE_FILES = LICENSE

define CARDSLOT_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -Wall -Wextra \
		-o $(@D)/cardslot $(@D)/cardslot.c $(@D)/card.c
endef

# The card's mount point is made in the image: on a squashfs root nothing
# can be made at boot
define CARDSLOT_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/cardslot $(TARGET_DIR)/usr/sbin/cardslot
	$(INSTALL) -d -m 0755 $(TARGET_DIR)/mnt/SDCARD2
endef

$(eval $(generic-package))
