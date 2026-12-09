# The handheld this system is for (Config.in's BR2_PLASTRON_DEVICE) and its
# build as ZyperOS states it, ZYDEV_*: its Diatom port, the helpers its
# payload carries (ZyperOS's config/device/<id>.mk, from
# src/device/<id>_build.c). Read once, here, before the packages that use it.
PLASTRON_DEVICE = $(call qstrip,$(BR2_PLASTRON_DEVICE))
-include /zyperos/config/device/$(PLASTRON_DEVICE).mk

include $(sort $(wildcard $(BR2_EXTERNAL_PX2_PATH)/package/*/*.mk))

# The Pixel 2 device tree comes from ROCKNIX (board/px2/dts), including its
# own rk3326.dtsi, which replaces mainline's the same way ROCKNIX's build does.
# Copied in before every kernel build, not once after the source is patched:
# as a post-patch hook an edit here never reached a rebuilt kernel (the LED
# polarity fix, 2026-10-08), only one built from a fresh source tree.
define PX2_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/* $(@D)/arch/arm64/boot/dts/rockchip/
	grep -q rk3326s-gkd-pixel2 $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		echo 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326s-gkd-pixel2.dtb' >> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
# Only for the Pixel 2's kernel: QEMU's builds none
ifneq ($(findstring pixel2,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += PX2_LINUX_ADD_DTS
endif

# The R36S's device trees (board/r36s/dts: ROCKNIX's and ZyperOS's over it),
# on the Pixel 2's rk3326.dtsi, as the Pixel 2's are added, and built with
# their symbols (-@), so the boot script can lay a panel's overlay on them
# (board/r36s/boot-prelude.cmd)
define R36S_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi $(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts/* \
		$(@D)/arch/arm64/boot/dts/rockchip/
	grep -q rk3326-gameconsole-r36s-zyperos $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-gameconsole-r36s.dtb rk3326-gameconsole-r36s-zyperos.dtb' \
		'DTC_FLAGS_rk3326-gameconsole-r36s := -@' 'DTC_FLAGS_rk3326-gameconsole-r36s-zyperos := -@' \
		>> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
ifneq ($(findstring r36s,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += R36S_LINUX_ADD_DTS
endif

# The RG35XX SP's device trees (board/rg35xxsp/dts: ZyperOS's over ROCKNIX's
# H700 chain, which the patches bring in), copied into mainline's allwinner
# folder and given rules beside the trees there; and the firmware
# linux-rg35xxsp.config embeds (CONFIG_EXTRA_FIRMWARE_DIR). Of that firmware,
# the two panel descriptors are fetched from ROCKNIX by
# scripts/fetch-rg35xxsp-panels.sh, which pins the commit and both sha256 sums
# (they are not in this repository: ROCKNIX publishes no licence for them, and
# board/rg35xxsp/README.md says so); the RTL8821CS's Wi-Fi firmware and
# wireless-regdb are taken from the Buildroot packages the
# defconfig already selects (BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88,
# BR2_PACKAGE_WIRELESS_REGDB), so the kernel builds from the same files, at the
# same versions and hashes, that Buildroot installs in /lib/firmware with their
# licence texts. The kernel's configure step waits for those packages (an
# order-only prerequisite, as the kernel package's own dependencies are, so the
# step is not re-run every build), and the pre-build hook copies the files from
# their build trees. Buildroot builds the one tree the defconfig names, the
# unit's; the v2-panel tree gets its rule too, so a unit with that panel can be
# built by hand and checked (board/rg35xxsp/dts/README says which unit each is
# for), and only the unit's is written to the card.
define RG35XXSP_LINUX_ADD_FILES
	cp $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/dts/*.dts $(@D)/arch/arm64/boot/dts/allwinner/
	rm -rf $(@D)/external-firmware
	PANEL_CACHE=$(BUILD_DIR)/rg35xxsp-panels \
		sh $(BR2_EXTERNAL_PX2_PATH)/scripts/fetch-rg35xxsp-panels.sh \
		$(@D)/external-firmware
	mkdir -p $(@D)/external-firmware/rtw88
	cp $(LINUX_FIRMWARE_DIR)/rtw88/rtw8821c_fw.bin $(@D)/external-firmware/rtw88/
	cp $(WIRELESS_REGDB_DIR)/regulatory.db $(WIRELESS_REGDB_DIR)/regulatory.db.p7s \
		$(@D)/external-firmware/
	grep -q sun50i-h700-anbernic-rg35xxsp-zyperos $(@D)/arch/arm64/boot/dts/allwinner/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_SUNXI) += sun50i-h700-anbernic-rg35xxsp-zyperos.dtb sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dtb' \
		>> $(@D)/arch/arm64/boot/dts/allwinner/Makefile
endef
ifneq ($(findstring rg35xxsp,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
$(LINUX_DIR)/.stamp_configured: | linux-firmware wireless-regdb
LINUX_PRE_BUILD_HOOKS += RG35XXSP_LINUX_ADD_FILES
endif

# The Brick's SDL2 draws through Imagination's EGL on the framebuffer, with
# the video driver board/brick/patches/sdl2 adds (it is off unless asked for)
ifeq ($(BR2_PACKAGE_PVR_GE8300),y)
SDL2_CONF_OPTS += --enable-video-pvrfb
endif

# The squashfs root with the boot's files first, in the order it reads them,
# packed together at the image's front so they come off the card in a few
# large reads. Here, as Buildroot's squashfs options have no sort list (its
# compression options follow the compressor and can't be set), and this file
# is read after fs/*.mk. The Brick is told apart by its rootswitch, and its
# list is written out (board/brick/squashfs-sort.txt). The GKD Pixel 2 and
# the R36S, told apart by their usbrole, have theirs made as the image is
# packed, from the image itself: board/px2/boot-order.txt with the libraries
# each program loads (board/zyperos/boot-sort.sh), so a library's new
# version or a new library is in it without anyone writing it in. The base
# system alone (make base) has none of ZyperOS's files, and takes what it has.
ifeq ($(BR2_PACKAGE_BRICK_ROOTSWITCH),y)
ROOTFS_SQUASHFS_ARGS += -sort $(BR2_EXTERNAL_PX2_PATH)/board/brick/squashfs-sort.txt
else ifeq ($(BR2_PACKAGE_USBROLE),y)
PX2_BOOT_SORT = $(FS_DIR)/squashfs-boot-sort.txt
define PX2_BOOT_SORT_MAKE
	sh $(BR2_EXTERNAL_PX2_PATH)/board/zyperos/boot-sort.sh $(TARGET_DIR) \
		$(BR2_EXTERNAL_PX2_PATH)/board/px2/boot-order.txt $(TARGET_READELF) \
		$(if $(BR2_PACKAGE_ZYPEROS),,skip-missing) > $(PX2_BOOT_SORT)
endef
ROOTFS_SQUASHFS_PRE_GEN_HOOKS += PX2_BOOT_SORT_MAKE
ROOTFS_SQUASHFS_ARGS += -sort $(PX2_BOOT_SORT)
# ZyperOS on the Pixel 2 also reads those files ahead, in that order, from
# the start's first moment (board/px2/boot-read.sh says why). Not on the
# R36S, whose start is not measured with it.
ifeq ($(PLASTRON_DEVICE)$(BR2_PACKAGE_ZYPEROS),pixel2y)
define PX2_BOOT_READ_MAKE
	sh $(BR2_EXTERNAL_PX2_PATH)/board/px2/boot-read.sh $(TARGET_DIR) $(PX2_BOOT_SORT)
endef
ROOTFS_SQUASHFS_PRE_GEN_HOOKS += PX2_BOOT_READ_MAKE
endif
endif

# SQLite links its library against readline and ncurses, which only its
# sqlite3 shell uses: Buildroot's sqlite.mk passes -lreadline -lncurses as
# the whole build's LDFLAGS where both are selected (bash selects them, for
# ports), and its configure puts those into libsqlite3.so's link too. So
# every program with a database, the launcher first, loaded 0.7 MB of
# libraries it never calls at each start (libsqlite3.so's NEEDED,
# 1.1.1-rc.10). SQLite's own configure keeps readline to the shell
# (--with-readline-ldflags), so the flags go there instead. The Pixel 2's
# and the R36S's.
ifeq ($(BR2_PACKAGE_USBROLE)$(BR2_PACKAGE_SQLITE)$(BR2_PACKAGE_NCURSES)$(BR2_PACKAGE_READLINE),yyyy)
SQLITE_CONF_ENV = \
	CFLAGS="$(filter-out -DHAVE_READLINE=1,$(SQLITE_CFLAGS))" \
	LDFLAGS="$(filter-out -lreadline -lncurses,$(SQLITE_LDFLAGS))"
SQLITE_CONF_OPTS += --enable-readline \
	--with-readline-cflags=-I$(STAGING_DIR)/usr/include \
	--with-readline-ldflags="-lreadline -lncurses"
endif

# Desktop OpenGL in SDL2, on the display through EGL, for PortMaster's ports:
# Stardew Valley's MonoGame asks SDL for an OpenGL 2.1 context, which the port
# serves with its own gl4es (OpenGL over the GLES2 Panfrost already has),
# named in SDL_VIDEO_GL_DRIVER. Buildroot ties SDL2's OpenGL to X11, so it is
# asked for here. Its configure wants GL/gl.h, which Mesa installs once it
# builds desktop GL (mesa3d-px2's -Dopengl=true).
ifeq ($(BR2_PACKAGE_MESA3D_PX2),y)
SDL2_CONF_OPTS += --enable-video-opengl
endif
