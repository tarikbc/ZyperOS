################################################################################
#
# libgomp: libgomp.so.1, GCC's OpenMP runtime, for the ports built with it
#
################################################################################

# The toolchain's own GCC release, and the same tarball in the same download
# folder, so the runtime is always the compiler's age
LIBGOMP_VERSION = $(GCC_VERSION)
LIBGOMP_SOURCE = $(GCC_SOURCE)
LIBGOMP_SITE = $(GCC_SITE)
LIBGOMP_DL_SUBDIR = gcc
LIBGOMP_LICENSE = GPL-3.0-with-GCC-exception
LIBGOMP_LICENSE_FILES = COPYING.RUNTIME
LIBGOMP_CPE_ID_VENDOR = gnu
LIBGOMP_CPE_ID_PRODUCT = gcc

# What libgomp's build never reads: the compiler and the other runtimes. It
# reads gcc/BASE-VER, include/, config/ and the build's own scripts
LIBGOMP_EXCLUDES = \
	gcc/ada/* gcc/cobol/* gcc/config/* gcc/cp/* gcc/d/* gcc/fortran/* \
	gcc/m2/* gcc/po/* gcc/rust/* gcc/testsuite/* \
	libgo/* libphobos/* libsanitizer/* libstdc++-v3/* gotools/*

# As GCC's own build configures it for the target, in a folder beside it, as
# GCC takes no build inside its sources. FC is not named: with no Fortran
# compiler it leaves out the omp_lib module, which only a compiler reads
LIBGOMP_BUILDDIR = $(@D)/build-libgomp

define LIBGOMP_CONFIGURE_CMDS
	mkdir -p $(LIBGOMP_BUILDDIR)
	cd $(LIBGOMP_BUILDDIR) && rm -f config.cache && \
	$(TARGET_CONFIGURE_OPTS) \
	$(TARGET_CONFIGURE_ARGS) \
	../libgomp/configure \
		--build=$(GNU_HOST_NAME) \
		--host=$(GNU_TARGET_NAME) \
		--target=$(GNU_TARGET_NAME) \
		--prefix=/usr \
		--disable-multilib \
		--disable-static \
		--enable-shared
endef

define LIBGOMP_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(LIBGOMP_BUILDDIR) libgomp.la
endef

# The library alone, under the name the loader asks for (Config.in)
define LIBGOMP_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(LIBGOMP_BUILDDIR)/.libs/libgomp.so.1.0.0 \
		$(TARGET_DIR)/usr/lib/libgomp.so.1.0.0
	ln -sf libgomp.so.1.0.0 $(TARGET_DIR)/usr/lib/libgomp.so.1
endef

$(eval $(generic-package))
