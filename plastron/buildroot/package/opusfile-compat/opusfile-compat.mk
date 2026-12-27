################################################################################
#
# opusfile-compat: libopusfile.so.0 with Opus inside, for the ports that take
# it from the system
#
################################################################################

OPUSFILE_COMPAT_VERSION = 0.12
OPUSFILE_COMPAT_SOURCE = opusfile-$(OPUSFILE_COMPAT_VERSION).tar.gz
OPUSFILE_COMPAT_SITE = https://downloads.xiph.org/releases/opus
OPUSFILE_COMPAT_DL_SUBDIR = opusfile
# Opus, as Buildroot's package/opus has it
OPUSFILE_COMPAT_OPUS_SOURCE = opus-1.6.1.tar.gz
OPUSFILE_COMPAT_EXTRA_DOWNLOADS = $(OPUSFILE_COMPAT_OPUS_SOURCE)
OPUSFILE_COMPAT_LICENSE = BSD-3-Clause
OPUSFILE_COMPAT_LICENSE_FILES = COPYING opus/COPYING
OPUSFILE_COMPAT_CPE_ID_VENDOR = xiph
OPUSFILE_COMPAT_CPE_ID_PRODUCT = opusfile
OPUSFILE_COMPAT_DEPENDENCIES = host-pkgconf libogg

# 0001-Propagate-allocation-failure-from-ogg_sync_buffer.patch
OPUSFILE_COMPAT_IGNORE_CVES += CVE-2022-47021

define OPUSFILE_COMPAT_EXTRACT_OPUS
	mkdir -p $(@D)/opus
	$(call suitable-extractor,$(OPUSFILE_COMPAT_OPUS_SOURCE)) \
		$(OPUSFILE_COMPAT_DL_DIR)/$(OPUSFILE_COMPAT_OPUS_SOURCE) | \
		$(TAR) --strip-components=1 -C $(@D)/opus $(TAR_OPTIONS) -
endef
OPUSFILE_COMPAT_POST_EXTRACT_HOOKS += OPUSFILE_COMPAT_EXTRACT_OPUS

# Opus as a static library in a folder of its own, before opusfile's configure
# looks for it
define OPUSFILE_COMPAT_BUILD_OPUS
	cd $(@D)/opus && rm -f config.cache && \
	$(TARGET_CONFIGURE_OPTS) \
	$(TARGET_CONFIGURE_ARGS) \
	./configure \
		--build=$(GNU_HOST_NAME) \
		--host=$(GNU_TARGET_NAME) \
		--target=$(GNU_TARGET_NAME) \
		--prefix=/usr \
		--libdir=/usr/lib \
		--enable-static \
		--disable-shared \
		--with-pic \
		--disable-doc \
		--disable-extra-programs
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/opus
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/opus DESTDIR=$(@D)/opus-install install
endef
OPUSFILE_COMPAT_PRE_CONFIGURE_HOOKS += OPUSFILE_COMPAT_BUILD_OPUS

# Named here, so pkg-config is not asked for an Opus staging does not have.
# --exclude-libs keeps Opus's names inside: Dungeon Rush, for one, has a
# libopus.so.0 of its own
OPUSFILE_COMPAT_CONF_ENV = \
	DEPS_CFLAGS="-I$(@D)/opus-install/usr/include/opus" \
	DEPS_LIBS="$(@D)/opus-install/usr/lib/libopus.a -logg -lm" \
	LDFLAGS="$(TARGET_LDFLAGS) -Wl,--exclude-libs,libopus.a"

OPUSFILE_COMPAT_CONF_OPTS = \
	--disable-doc \
	--disable-examples \
	--disable-http

# Installed into a folder of its own, then the library alone into the image,
# under the name the loader asks for (Config.in)
define OPUSFILE_COMPAT_INSTALL_TARGET_CMDS
	rm -rf $(@D)/compat-install
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(@D)/compat-install install
	$(INSTALL) -D -m 0755 $(@D)/compat-install/usr/lib/libopusfile.so.0 \
		$(TARGET_DIR)/usr/lib/libopusfile.so.0
endef

$(eval $(autotools-package))
