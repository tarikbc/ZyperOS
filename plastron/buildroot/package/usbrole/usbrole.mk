################################################################################
#
# usbrole: the USB port's role follows the ID pin, and the gadget's link is
# its alone where the board names the gadget
#
################################################################################

USBROLE_VERSION = 1.0
USBROLE_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/usbrole/src
USBROLE_SITE_METHOD = local
USBROLE_LICENSE = GPL-3.0+
USBROLE_LICENSE_FILES = LICENSE

# A separate listener for the USB images with BlueZ. It never writes the
# port role. BlueZ and BlueALSA own their objects on the system bus.
ifeq ($(BR2_PACKAGE_USBROLE_BLUETOOTH),y)
USBROLE_DEPENDENCIES += host-pkgconf libglib2
define USBROLE_BUILD_BT
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall -Wextra -Werror \
		-o $(@D)/usb-bt $(@D)/usb-bt.c \
		`$(PKG_CONFIG_HOST_BINARY) --cflags --libs gio-2.0`
endef
define USBROLE_INSTALL_BT
	$(INSTALL) -D -m 0755 $(@D)/usb-bt $(TARGET_DIR)/usr/lib/zyperos/usb-bt
	$(INSTALL) -D -m 0755 $(@D)/bluetooth $(TARGET_DIR)/etc/init.d/bluetooth
	$(INSTALL) -D -m 0644 $(@D)/usb.conf $(TARGET_DIR)/etc/bluetooth/usb.conf
endef
endif

define USBROLE_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall -Wextra \
		-o $(@D)/usbrole $(@D)/usbrole.c $(@D)/rule.c $(@D)/link.c $(@D)/linkio.c
	$(USBROLE_BUILD_BT)
endef

define USBROLE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/usbrole $(TARGET_DIR)/usr/sbin/usbrole
	$(USBROLE_INSTALL_BT)
endef

$(eval $(generic-package))
