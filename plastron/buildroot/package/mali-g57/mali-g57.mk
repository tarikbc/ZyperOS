################################################################################
#
# mali-g57: ARM's EGL, GLES and GBM for the TrimUI Smart Pro S's Mali-G57
#
################################################################################

MALI_G57_VERSION = r32p0-01eac1
MALI_G57_SITE = /smartpros-gpu
MALI_G57_SITE_METHOD = local
MALI_G57_LICENSE = PROPRIETARY
# Closed, and no license came with it: legal-info lists it, and packs
# nothing. The image carries none of it either (ZyperOS's spec, section 7:
# the player's own copy): the build links against it, and the system has
# links where it goes, into the boot partition's closed/, which ZyperOS
# Installer fills from the copy board/smartpros/closed-files.txt names
MALI_G57_REDISTRIBUTE = NO
MALI_G57_INSTALL_STAGING = YES
MALI_G57_DEPENDENCIES = libdrm
MALI_G57_PROVIDES = libegl libgles libgbm

MALI_G57_LIB = libmali.so.0.32.0
# The names programs link against, each a link to the one library, which
# answers for EGL, GLES and GBM itself (it exports them all), so nothing is
# loaded twice; libmali.so.1 too, the name its Vulkan ICD is known by
MALI_G57_NAMES = libmali.so.0 libmali.so.1 libmali.so libEGL.so.1 libEGL.so \
	libGLESv2.so.2 libGLESv2.so libGLESv1_CM.so.1 libGLESv1_CM.so libgbm.so.1 libgbm.so

define MALI_G57_INSTALL_NAMES
	$(foreach n,$(MALI_G57_NAMES),
		ln -sf $(MALI_G57_LIB) $(1)/usr/lib/$(n))
endef

# The headers, and pkg-config files for what SDL2, Diatom and the rest look
# for
define MALI_G57_INSTALL_STAGING_CMDS
	$(INSTALL) -D -m 0755 $(@D)/lib64/$(MALI_G57_LIB) $(STAGING_DIR)/usr/lib/$(MALI_G57_LIB)
	$(call MALI_G57_INSTALL_NAMES,$(STAGING_DIR))
	mkdir -p $(STAGING_DIR)/usr/include
	cp -r $(@D)/include/EGL $(@D)/include/KHR $(@D)/include/GLES \
		$(@D)/include/GLES2 $(@D)/include/GLES3 $(STAGING_DIR)/usr/include/
	$(INSTALL) -D -m 0644 $(@D)/include/gbm.h $(STAGING_DIR)/usr/include/gbm.h
	$(foreach pc,egl glesv2 gbm,
		$(INSTALL) -D -m 0644 $(MALI_G57_PKGDIR)/$(pc).pc $(STAGING_DIR)/usr/lib/pkgconfig/$(pc).pc)
endef

# On the card, not in the image: the library a link to its name in
# /boot/closed (the boot partition, which init.d/smartpros mounts before
# anything draws), as board/smartpros/closed-files.txt names it; its names,
# links to it; and the image's list of it (size, name on the card, sum and
# URL), which init.d/smartpros checks the card against at every start and
# System Update fetches what a card lacks by
MALI_G57_CLOSED = CLOSED_FILES=$(BR2_EXTERNAL_PX2_PATH)/board/smartpros/closed-files.txt \
	sh $(BR2_EXTERNAL_PX2_PATH)/board/brick/closed-files.sh
define MALI_G57_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/usr/lib $(TARGET_DIR)/usr/share/zyperos/closed
	$(MALI_G57_CLOSED) link mali-g57 lib64/$(MALI_G57_LIB) $(TARGET_DIR)/usr/lib/$(MALI_G57_LIB)
	$(call MALI_G57_INSTALL_NAMES,$(TARGET_DIR))
	$(MALI_G57_CLOSED) list mali-g57 $(@D) > $(TARGET_DIR)/usr/share/zyperos/closed/mali-g57.list
endef

# Only r32p0-01eac1 is the one checked against the kernel's kbase (TrimUI's
# own pair): the file is checked against board/smartpros/closed-files.txt
# before anything is installed
define MALI_G57_CHECK_FILES
	$(MALI_G57_CLOSED) check mali-g57 $(@D) || { \
		echo "mali-g57: this is not ARM's r32p0-01eac1 library the board's" \
			"list names (package/mali-g57/Config.in)" >&2; \
		exit 1; }
endef
MALI_G57_PRE_CONFIGURE_HOOKS += MALI_G57_CHECK_FILES

$(eval $(generic-package))
