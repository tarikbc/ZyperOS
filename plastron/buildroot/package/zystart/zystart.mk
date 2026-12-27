################################################################################
#
# zystart: the start's first program, which has the last home on the panel
# before anything else runs
#
################################################################################

ZYSTART_VERSION = 1.0
ZYSTART_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/zystart/src
ZYSTART_SITE_METHOD = local
ZYSTART_LICENSE = GPL-3.0
ZYSTART_LICENSE_FILES = LICENSE
ZYSTART_DEVICE = $(call qstrip,$(BR2_PACKAGE_ZYSTART_DEVICE))
# The room behind the image is one form for it and for the launcher
# (ZyperOS's src/startword.h), read where it is, as the splash reads the
# launcher's brightness; -iquote, so no ZyperOS header stands in for a
# system one. plastron's build.sh watches it too
# The theme's rule is the splash's own (its src/zytheme.h)
ZYSTART_PLASTRON_INPUTS = /zyperos/src/startword.h $(BR2_EXTERNAL_PX2_PATH)/package/splash/src/zytheme.h
define ZYSTART_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -static -Wall -Wextra -iquote /zyperos/src \
		-iquote $(BR2_EXTERNAL_PX2_PATH)/package/splash/src \
		-DDEVICE_H='"$(ZYSTART_DEVICE).h"' -o $(@D)/zystart $(@D)/zystart.c -lpthread
endef

# Into /sbin/init's place as the image is packed, when every overlay is in and
# the files it reads are the finished ones (board/zyperos/start-first.sh)
define ZYSTART_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/zystart $(TARGET_DIR)/usr/lib/zyperos/zystart
endef

$(eval $(generic-package))
