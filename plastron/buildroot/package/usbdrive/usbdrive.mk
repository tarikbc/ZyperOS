################################################################################
#
# usbdrive: the card as a USB drive, for ZyperOS's Computer Connected
#
################################################################################

USBDRIVE_VERSION = 1.0
USBDRIVE_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/usbdrive/src
USBDRIVE_SITE_METHOD = local
USBDRIVE_LICENSE = GPL-3.0+
USBDRIVE_LICENSE_FILES = LICENSE
# libdrm: the connected page is held on the panel by usbdrive itself, so its
# rows can say what moves (src/panel.h)
# The handheld's facts (src/device.h) and its panel: the Pixel 2's DRM
# (panel.c, libdrm), or the framebuffer of a handheld on the TrimUI Brick's
# board (panel_fb.c): the Brick's, and the Smart Pro's, which is its board
ifeq ($(ZYDEV_BACKEND),brick)
USBDRIVE_DEPENDENCIES =
USBDRIVE_DEVICE_FLAGS = -DUSBDRIVE_BRICK
USBDRIVE_PANEL = panel_fb.c
USBDRIVE_PANEL_LIBS =
else
USBDRIVE_DEPENDENCIES = libdrm host-pkgconf
USBDRIVE_DEVICE_FLAGS =
USBDRIVE_PANEL = panel.c
USBDRIVE_PANEL_LIBS = $$($(PKG_CONFIG_HOST_BINARY) --cflags --libs libdrm)
endif
# A handheld whose board has its own facts (board/<id>/usbdrive.h, which
# src/device.h reads in place of the Pixel 2's): the R36S's. Outside this
# folder, so plastron's build.sh is told to watch it too, and builds usbdrive
# again when it changes
USBDRIVE_FACTS = $(wildcard $(BR2_EXTERNAL_PX2_PATH)/board/$(ZYDEV_ID)/usbdrive.h)
USBDRIVE_DEVICE_FLAGS += $(if $(USBDRIVE_FACTS),-DUSBDRIVE_FACTS='"$(USBDRIVE_FACTS)"')
# cardslot's files and words (package/cardslot/src/cardslot.h), for the
# second card as a second drive (src/second.h): the header alone, on every
# handheld; one with no second slot has no cardslot running and no state
# file, and its drive stays the system card's
USBDRIVE_CARDSLOT = $(BR2_EXTERNAL_PX2_PATH)/package/cardslot/src
USBDRIVE_PLASTRON_INPUTS = $(USBDRIVE_FACTS) $(USBDRIVE_CARDSLOT)/cardslot.h

define USBDRIVE_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall -Wextra $(USBDRIVE_DEVICE_FLAGS) \
		-I$(USBDRIVE_CARDSLOT) \
		-o $(@D)/usbdrive $(@D)/usbdrive.c $(@D)/drive.c $(@D)/drivestat.c \
		$(@D)/atlas.c $(@D)/cfgaside.c $(@D)/hostport.c $(@D)/gbind.c $(@D)/luns.c $(@D)/second.c \
		$(@D)/$(USBDRIVE_PANEL) $(USBDRIVE_PANEL_LIBS)
endef

define USBDRIVE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/usbdrive $(TARGET_DIR)/usr/sbin/usbdrive
endef

$(eval $(generic-package))
