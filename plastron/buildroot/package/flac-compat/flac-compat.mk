################################################################################
#
# flac-compat: libFLAC.so.8, for the ports built against a Debian or Ubuntu
# that has it
#
################################################################################

# The last release whose soname is libFLAC.so.8. A link of that name to a
# newer libFLAC would not do: 1.4 changed structures that programs share with
# the library, which is why the number went up
FLAC_COMPAT_VERSION = 1.3.4
FLAC_COMPAT_SOURCE = flac-$(FLAC_COMPAT_VERSION).tar.xz
FLAC_COMPAT_SITE = https://downloads.xiph.org/releases/flac
FLAC_COMPAT_DL_SUBDIR = flac
# The library's own; the flac and metaflac programs are GPL-2.0+, and are not
# in the image
FLAC_COMPAT_LICENSE = BSD-3-Clause
FLAC_COMPAT_LICENSE_FILES = COPYING.Xiph
FLAC_COMPAT_CPE_ID_VENDOR = xiph
FLAC_COMPAT_CPE_ID_PRODUCT = flac
FLAC_COMPAT_DEPENDENCIES = host-pkgconf libogg

# 0001-Add-and-use-_nofree-variants-of-safe_realloc-functio.patch
FLAC_COMPAT_IGNORE_CVES += CVE-2020-22219

# Ogg FLAC as Debian has it. The protection against stack smashing is the
# toolchain's to give
FLAC_COMPAT_CONF_OPTS = \
	--enable-ogg \
	--with-ogg=$(STAGING_DIR)/usr \
	--disable-cpplibs \
	--disable-doxygen-docs \
	--disable-examples \
	--disable-stack-smash-protection \
	--disable-xmms-plugin

# Installed into a folder of its own, then the library alone into the image,
# under the name the loader asks for (Config.in)
define FLAC_COMPAT_INSTALL_TARGET_CMDS
	rm -rf $(@D)/compat-install
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(@D)/compat-install install
	$(INSTALL) -D -m 0755 $(@D)/compat-install/usr/lib/libFLAC.so.8 \
		$(TARGET_DIR)/usr/lib/libFLAC.so.8
endef

$(eval $(autotools-package))
