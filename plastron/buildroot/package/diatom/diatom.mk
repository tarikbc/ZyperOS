################################################################################
#
# diatom: the libretro frontend, from ZyperOS's diatom/ folder
#
################################################################################

DIATOM_VERSION = local
DIATOM_SITE = /zyperos/diatom
DIATOM_SITE_METHOD = local
# The device's own port (ZYDEV_DIATOM_PORT, external.mk)
DIATOM_PORT = $(ZYDEV_DIATOM_PORT)
# Its EGL and GLES are the image's provider's, whichever it is (pvr-ge8300 on
# the Brick, mesa3d-px2 on the Pixel 2, mali-g57 on the Smart Pro S): their
# headers and pkg-config files, for the GPU path; and GBM with libdrm where
# the display is DRM's; and the Vulkan headers src/vkhw.c is compiled with,
# where the system has them
DIATOM_DEPENDENCIES = sdl2 zlib xz libegl libgles host-pkgconf \
	$(if $(BR2_PACKAGE_HAS_LIBGBM),libgbm libdrm) \
	$(if $(BR2_PACKAGE_VULKAN_HEADERS),vulkan-headers)
# xz: liblzma, for a zip's LZMA entries (src/zip.c); the system has it
# already for the launcher's CHD reader (the zyperos package)
DIATOM_LICENSE = MPL-2.0
DIATOM_LICENSE_FILES = LICENSE
# Its source is public (github.com/tarikbc/ZyperOS, diatom/), so legal-info
# names it rather than packing up the copy below, which is a working tree's
DIATOM_REDISTRIBUTE = NO

# What git ignores stays behind: build products, cores, sysroots, notes
DIATOM_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --filter=:-_.gitignore --exclude=/.claude

# Diatom's port for the device (port/brick.c or port/pixel2.c). Its build
# finds the libraries with pkg-config, which in Buildroot's PATH answers for
# this system's: SDL2, EGL and GLES on the Brick; SDL2, EGL, GLES, GBM and
# libdrm on the Pixel 2.
#
# The ports take their keys from the launcher's own tables
# (port/r36s.c: #include "../../src/device/r36s_input.h"), a path from
# diatom/port in the repository. The copy here is diatom/ alone, so the
# repository's diatom/port is on the include path (CC, which every compile
# and link takes): "../../src/device/..." from there is the repository's.
define DIATOM_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) PORT=$(DIATOM_PORT) CC="$(TARGET_CC) -I/zyperos/diatom/port"
endef

# Nothing to install here: diatom runs from the card, beside ZyperOS, and the
# zyperos package puts it in ZyperOS's payload

$(eval $(generic-package))
