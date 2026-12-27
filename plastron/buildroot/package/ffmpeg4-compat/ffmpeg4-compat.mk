################################################################################
#
# ffmpeg4-compat: FFmpeg 4's libraries, for the ports built against a Debian
# or Ubuntu that has them
#
################################################################################

# The 4.4 branch is the last with these sonames, and FFmpeg still releases
# fixes for it
FFMPEG4_COMPAT_VERSION = 4.4.9
FFMPEG4_COMPAT_SOURCE = ffmpeg-$(FFMPEG4_COMPAT_VERSION).tar.xz
FFMPEG4_COMPAT_SITE = https://ffmpeg.org/releases
FFMPEG4_COMPAT_DL_SUBDIR = ffmpeg
FFMPEG4_COMPAT_LICENSE = LGPL-2.1+, libjpeg license
FFMPEG4_COMPAT_LICENSE_FILES = LICENSE.md COPYING.LGPLv2.1
FFMPEG4_COMPAT_CPE_ID_VENDOR = ffmpeg
FFMPEG4_COMPAT_CPE_ID_PRODUCT = ffmpeg
FFMPEG4_COMPAT_DEPENDENCIES = host-pkgconf zlib

FFMPEG4_COMPAT_LIBS = \
	libavcodec.so.58 \
	libavformat.so.58 \
	libavutil.so.56 \
	libswresample.so.3 \
	libswscale.so.5

# --disable-autodetect: what is built does not change with the packages beside
# it. The symbol versions (LIBAVCODEC_58) are FFmpeg's default, and the ports'
# programs ask for them
FFMPEG4_COMPAT_CONF_OPTS = \
	--prefix=/usr \
	--enable-shared \
	--disable-static \
	--enable-pic \
	--disable-gpl \
	--disable-nonfree \
	--disable-version3 \
	--disable-autodetect \
	--enable-zlib \
	--disable-programs \
	--disable-doc \
	--disable-debug \
	--disable-network \
	--disable-avdevice \
	--disable-avfilter \
	--disable-postproc \
	--disable-encoders \
	--disable-muxers \
	--disable-hwaccels \
	--disable-protocols \
	--enable-protocol=file

ifneq ($(GCC_TARGET_CPU),)
FFMPEG4_COMPAT_CONF_OPTS += --cpu="$(GCC_TARGET_CPU)"
else ifneq ($(GCC_TARGET_ARCH),)
FFMPEG4_COMPAT_CONF_OPTS += --cpu="$(GCC_TARGET_ARCH)"
endif

# FFmpeg's configure is its own, not autoconf's
define FFMPEG4_COMPAT_CONFIGURE_CMDS
	cd $(@D) && \
	$(TARGET_CONFIGURE_OPTS) \
	$(TARGET_CONFIGURE_ARGS) \
	./configure \
		--enable-cross-compile \
		--cross-prefix=$(TARGET_CROSS) \
		--sysroot=$(STAGING_DIR) \
		--host-cc="$(HOSTCC)" \
		--arch=$(BR2_ARCH) \
		--target-os=linux \
		--disable-stripping \
		--pkg-config="$(PKG_CONFIG_HOST_BINARY)" \
		$(FFMPEG4_COMPAT_CONF_OPTS)
endef

define FFMPEG4_COMPAT_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)
endef

# Installed into a folder of its own, then the libraries alone into the image,
# under the names the loader asks for (Config.in)
define FFMPEG4_COMPAT_INSTALL_TARGET_CMDS
	rm -rf $(@D)/compat-install
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(@D)/compat-install install-libs
	$(foreach l,$(FFMPEG4_COMPAT_LIBS), \
		$(INSTALL) -D -m 0755 $(@D)/compat-install/usr/lib/$(l) \
			$(TARGET_DIR)/usr/lib/$(l)$(sep))
endef

$(eval $(generic-package))
