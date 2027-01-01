# The handheld this system is for (Config.in's BR2_PLASTRON_DEVICE) and its
# build as ZyperOS states it, ZYDEV_*: its Diatom port, the helpers its
# payload carries (ZyperOS's config/device/<id>.mk, from
# src/device/<id>_build.c). Read once, here, before the packages that use it.
PLASTRON_DEVICE = $(call qstrip,$(BR2_PLASTRON_DEVICE))
-include /zyperos/config/device/$(PLASTRON_DEVICE).mk

include $(sort $(wildcard $(BR2_EXTERNAL_PX2_PATH)/package/*/*.mk))

# The RTL8188GU / RTL8710BU's firmware (rtl8xxxu, 0bda:b711): linux-firmware
# has rtlwifi/rtl8710bufw_SMIC.bin and rtl8710bufw_UMC.bin (the chip's two
# foundry versions, the driver loads the one it reads from the chip), but
# Buildroot's RTL_81XX option names neither. Added to its file list here, under
# that option, with the same licence (LICENCE.rtlwifi_firmware.txt, already in
# the list). The list is read when the package builds, so after its own .mk.
ifeq ($(BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX),y)
LINUX_FIRMWARE_FILES += rtlwifi/rtl8710bufw_SMIC.bin rtlwifi/rtl8710bufw_UMC.bin
endif

# OpenAL with the C++ library linked in (its own option), for the same reason
# as Mesa's driver (package/mesa3d-px2): a port that brings an old
# libstdc++.so.6 could not load it (it asks for GLIBCXX_3.4.29). Its
# functions are C, so nothing of C++ passes between it and a port.
OPENAL_CONF_OPTS += -DALSOFT_STATIC_STDCXX=ON

# The other USB Wi-Fi firmware files that no Buildroot option installs alone,
# for the drivers board/px2/linux-px2.config builds (each named there,
# beside its driver), in an image whose kernel is that config and that
# installs linux-firmware: the Pixel 2's, the R36S's and the G350's. Each
# is linux-firmware 20251011's, redistributable under the licence WHENCE
# gives it, listed here for legal-info as Buildroot's own options do.
ifeq ($(BR2_PACKAGE_LINUX_FIRMWARE),y)
ifneq ($(findstring board/px2/linux.config,$(BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE)),)
# rtw89's USB chips: the one file each loads (the newest format of the
# chip that linux-firmware has; rtw89 asks for it first, fw.c)
LINUX_FIRMWARE_FILES += rtw89/rtw8851b_fw.bin rtw89/rtw8852a_fw.bin \
	rtw89/rtw8852b_fw-1.bin rtw89/rtw8852c_fw-2.bin
# rtl8192du
LINUX_FIRMWARE_FILES += rtlwifi/rtl8192dufw.bin
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.rtlwifi_firmware.txt
# mt7663u: the offload pair it loads by default (mt7615/mcu.c)
LINUX_FIRMWARE_FILES += mediatek/mt7663pr2h.bin mediatek/mt7663_n9_v3.bin
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.mediatek
# ar5523
LINUX_FIRMWARE_FILES += ar5523.bin
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.atheros_firmware
# mwifiex_usb's 88W8766 and 88W8997
LINUX_FIRMWARE_FILES += mrvl/usb8766_uapsta.bin mrvl/usbusb8997_combo_v4.bin
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.NXP
# brcmfmac's USB chips: the five files its usb.c names (4373.bin under
# Cypress's licence, the other four under Broadcom's)
LINUX_FIRMWARE_FILES += brcm/brcmfmac43143.bin brcm/brcmfmac43236b.bin \
	brcm/brcmfmac43242a.bin brcm/brcmfmac43569.bin brcm/brcmfmac4373.bin
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.broadcom_bcm43xx LICENCE.cypress
# And the licences WHENCE gives files of the defconfigs' options that those
# options do not list: ath9k_htc's open firmware's, carl9170-1.fw's GPL
# (its source is linux-firmware's carl9170fw/) and rsi's
LINUX_FIRMWARE_ALL_LICENSE_FILES += LICENCE.open-ath9k-htc-firmware GPL-2 LICENSE.rsi
endif
endif

# x264 and Opus are for ZyperOS's own programs (package/zyperos), which link
# them in: x264 for zyrec and for Share Screen's senders, zystream and zycast,
# Opus for the two senders alone. Static libraries, with no file of
# theirs in the image, and only the 8-bit half of x264. FFmpeg stays without
# both: x264 would bring its GPL parts (--disable-libx264), and Opus's library
# would go into libavcodec, which has its own Opus decoder. Their options are read when they
# build, so after their own .mk, and the last word on an option counts.
ifeq ($(BR2_PACKAGE_X264),y)
X264_CONF_OPTS := $(filter-out --enable-shared,$(X264_CONF_OPTS)) --bit-depth=8
X264_INSTALL_TARGET_CMDS = @:
endif
ifeq ($(BR2_PACKAGE_OPUS),y)
OPUS_CONF_OPTS += --enable-static --disable-shared --with-pic
OPUS_INSTALL_TARGET_CMDS = @:
FFMPEG_CONF_OPTS += --disable-libopus
endif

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
LINUX_PLASTRON_INPUTS += $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts
endif

# The R36S's device trees (board/r36s/dts: ROCKNIX's and ZyperOS's over it),
# on the Pixel 2's rk3326.dtsi, as the Pixel 2's are added, and built with
# their symbols (-@), so the boot script can lay a panel's overlay on them
# (board/r36s/boot-prelude.cmd). And the overlay the kernel lays itself for a
# card whose boot files are older than it (9-r36s-board-overlays.patch), from
# the source of the card's own
define R36S_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi $(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts/* \
		$(@D)/arch/arm64/boot/dts/rockchip/
	cp $(BR2_EXTERNAL_PX2_PATH)/board/r36s/overlays/board-v30.dts $(@D)/drivers/soc/rockchip/board-v30.dtso
	grep -q rk3326-gameconsole-r36s-y3506-zyperos $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-gameconsole-r36s.dtb rk3326-gameconsole-r36s-zyperos.dtb' \
		'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-gameconsole-r36s-clone-zyperos.dtb' \
		'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-gameconsole-r36s-y3506-zyperos.dtb' \
		'DTC_FLAGS_rk3326-gameconsole-r36s := -@' 'DTC_FLAGS_rk3326-gameconsole-r36s-zyperos := -@' \
		'DTC_FLAGS_rk3326-gameconsole-r36s-clone-zyperos := -@' \
		'DTC_FLAGS_rk3326-gameconsole-r36s-y3506-zyperos := -@' \
		>> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
# Its fragment held to the config the kernel is built with, before it is built
define R36S_LINUX_CHECK_FRAGMENT
	sh $(BR2_EXTERNAL_PX2_PATH)/../scripts/kernel-fragment-check.sh $(@D)/.config \
		$(BR2_EXTERNAL_PX2_PATH)/board/r36s/linux-r36s.fragment
endef
ifneq ($(findstring r36s,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += R36S_LINUX_CHECK_FRAGMENT R36S_LINUX_ADD_DTS
LINUX_PLASTRON_INPUTS += $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi $(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts \
	$(BR2_EXTERNAL_PX2_PATH)/board/r36s/overlays/board-v30.dts \
	$(BR2_EXTERNAL_PX2_PATH)/board/r36s/linux-r36s.fragment $(BR2_EXTERNAL_PX2_PATH)/../scripts/kernel-fragment-check.sh
endif

# The RG35XX SP's device trees (board/rg35xxsp/dts: ZyperOS's over ROCKNIX's
# H700 chain, which the patches bring in), copied into mainline's allwinner
# folder and given rules beside the trees there; and the firmware
# linux-rg35xxsp.config embeds (CONFIG_EXTRA_FIRMWARE_DIR). Of that firmware,
# the two panel descriptors are fetched from ROCKNIX by
# scripts/fetch-rg35xxsp-panels.sh, which pins the commit and both sha256 sums
# and keeps them in Buildroot's download folder, where a release's empty output
# finds them with no network
# (they are not in this repository: ROCKNIX publishes no licence for them, and
# board/rg35xxsp/README.md says so); the RTL8821CS's Wi-Fi firmware and
# wireless-regdb are taken from the Buildroot packages the
# defconfig already selects (BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88,
# BR2_PACKAGE_WIRELESS_REGDB), so the kernel builds from the same files, at the
# same versions and hashes, that Buildroot installs in /lib/firmware with their
# licence texts. The kernel's configure step waits for those packages (an
# order-only prerequisite, as the kernel package's own dependencies are, so the
# step is not re-run every build), and the pre-build hook copies the files from
# their build trees. Buildroot builds both trees the defconfig names, the
# unit's and the v2-panel one, and copies both to images/; the card's
# rg35xxsp-boot.txt picks one at boot (board/rg35xxsp/dts/README says which
# unit each is for).
define RG35XXSP_LINUX_ADD_FILES
	cp $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/dts/*.dts $(@D)/arch/arm64/boot/dts/allwinner/
	rm -rf $(@D)/external-firmware
	PANEL_CACHE=$(DL_DIR)/rg35xxsp-panels \
		sh $(BR2_EXTERNAL_PX2_PATH)/../scripts/fetch-rg35xxsp-panels.sh \
		$(@D)/external-firmware
	mkdir -p $(@D)/external-firmware/rtw88
	cp $(LINUX_FIRMWARE_DIR)/rtw88/rtw8821c_fw.bin $(@D)/external-firmware/rtw88/
	cp $(WIRELESS_REGDB_DIR)/regulatory.db $(WIRELESS_REGDB_DIR)/regulatory.db.p7s \
		$(@D)/external-firmware/
	grep -q sun50i-h700-anbernic-rg35xxsp-zyperos $(@D)/arch/arm64/boot/dts/allwinner/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_SUNXI) += sun50i-h700-anbernic-rg35xxsp-zyperos.dtb sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dtb sun50i-h700-anbernic-rg35xxplus-zyperos.dtb' \
		>> $(@D)/arch/arm64/boot/dts/allwinner/Makefile
endef
ifneq ($(findstring rg35xxsp,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
$(LINUX_DIR)/.stamp_configured: | linux-firmware wireless-regdb
LINUX_PRE_BUILD_HOOKS += RG35XXSP_LINUX_ADD_FILES
LINUX_PLASTRON_INPUTS += $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/dts \
	$(BR2_EXTERNAL_PX2_PATH)/../scripts/fetch-rg35xxsp-panels.sh
endif
# The BatleXP G350's device trees (board/g350/dts: ROCKNIX's and ZyperOS's
# over it), on the Pixel 2's rk3326.dtsi and the R36S's copy of ROCKNIX's
# rk3326-gameconsole-r3xs.dtsi (the same file in ROCKNIX for both), built
# with symbols (-@) so boot.scr can apply panel-0.dtbo / panel-1.dtbo /
# mipi-panel.dtbo overlays.
define G350_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi \
		$(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts/rk3326-gameconsole-r3xs.dtsi \
		$(BR2_EXTERNAL_PX2_PATH)/board/g350/dts/* \
		$(@D)/arch/arm64/boot/dts/rockchip/
	grep -q rk3326-batlexp-g350-zyperos $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-batlexp-g350.dtb rk3326-batlexp-g350-zyperos.dtb' \
		'DTC_FLAGS_rk3326-batlexp-g350 := -@' 'DTC_FLAGS_rk3326-batlexp-g350-zyperos := -@' \
		>> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
ifneq ($(findstring batlexp-g350,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += G350_LINUX_ADD_DTS
LINUX_PLASTRON_INPUTS += $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi \
	$(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts/rk3326-gameconsole-r3xs.dtsi $(BR2_EXTERNAL_PX2_PATH)/board/g350/dts
endif
# What a kernel is built from that Buildroot's own settings do not name, for
# scripts/build.sh, which builds it again when one changed: the files its
# hooks above copy in (LINUX_PLASTRON_INPUTS, beside each hook), the list of
# symbols the RK3326 config keeps for modules, and the hooks' own lines
ifneq ($(findstring board/px2/linux.config,$(BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE)),)
LINUX_PLASTRON_INPUTS += $(BR2_EXTERNAL_PX2_PATH)/board/px2/linux-ksyms.txt
endif
LINUX_PLASTRON_HOOKS = $(foreach h,$(LINUX_PRE_BUILD_HOOKS),$(value $(h)))

# What the kernel states about apps (each board's linux/apps-level)
include $(BR2_EXTERNAL_PX2_PATH)/board/zyperos/apps-level.mk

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
# list is written out (board/brick/squashfs-sort.txt). The GKD Pixel 2, the
# R36S and the BatleXP G350, told apart by their usbrole, have theirs made as
# the image is packed, from the image itself: board/px2/boot-order.txt with
# the libraries each program loads (board/zyperos/boot-sort.sh), so a
# library's new version or a new library is in it without anyone writing it
# in. The base system alone (make base) has none of ZyperOS's files, and
# takes what it has.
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
# The start's first program and the files it reads first (package/zystart),
# after the order above; then whether the image leaves its records their room
ifeq ($(BR2_PACKAGE_ZYSTART),y)
define ZYSTART_IMAGE_MAKE
	sh $(BR2_EXTERNAL_PX2_PATH)/board/zyperos/start-first.sh $(TARGET_DIR) $(PX2_BOOT_SORT) \
		$(BR2_EXTERNAL_PX2_PATH)/board/$(patsubst pixel2,px2,$(ZYSTART_DEVICE))/start-hot.txt $(TARGET_DIR)/usr/share/splash
endef
define ZYSTART_IMAGE_SIZE
	sh $(BR2_EXTERNAL_PX2_PATH)/board/zyperos/start-size.sh $@ /zyperos/src/startword.h
endef
ROOTFS_SQUASHFS_PRE_GEN_HOOKS += ZYSTART_IMAGE_MAKE
ROOTFS_SQUASHFS_POST_GEN_HOOKS += ZYSTART_IMAGE_SIZE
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

# SDL2_mixer as it was before FluidSynth came for the ports that load it
# themselves (board/zyperos/ports.config): with FluidSynth in the image
# Buildroot builds SDL2_mixer with it, and then each port that plays a sound
# with SDL2_mixer, 139 of them, may load it and its GLib as well, where some
# carry an older GLib. MIDI in SDL2_mixer stays Timidity's.
ifeq ($(BR2_PACKAGE_FLUIDSYNTH),y)
SDL2_MIXER_CONF_OPTS += --disable-music-midi-fluidsynth
endif

# Desktop OpenGL in SDL2, on the display through EGL, for PortMaster's ports:
# Stardew Valley's MonoGame asks SDL for an OpenGL 2.1 context, which the port
# serves with its own gl4es (OpenGL over the GLES2 Panfrost already has),
# named in SDL_VIDEO_GL_DRIVER, and a port with no gl4es gets Mesa's own
# desktop GL from libglvnd's libOpenGL.so.0 (package/mesa3d-px2). Buildroot
# ties SDL2's OpenGL to X11, so it is asked for here. Its configure wants
# GL/gl.h, which libglvnd installs (Mesa's own, -Dopengl=true, without it).
ifeq ($(BR2_PACKAGE_MESA3D_PX2),y)
SDL2_CONF_OPTS += --enable-video-opengl
endif

# Vulkan in SDL2, for ports whose engine has a Vulkan renderer. SDL loads the
# loader only when a program asks for a Vulkan window, so the launcher and the
# OpenGL ports stay as they are. Buildroot turns it off.
ifeq ($(BR2_PACKAGE_MESA3D_PX2)$(BR2_PACKAGE_VULKAN_LOADER),yy)
SDL2_CONF_OPTS += --enable-video-vulkan
endif

# The Vulkan headers' registry (vk.xml and the scripts that write headers from
# it) installs into the system with them: 13.6 MiB, 1.3 of the packed root,
# that nothing on a handheld reads. The loader and Diatom look in
# /usr/share/vulkan/icd.d and the layers' folders, which stay. Out at the end
# of every build, so an output folder that has it already loses it too.
ifeq ($(BR2_PACKAGE_VULKAN_HEADERS),y)
define PLASTRON_NO_VULKAN_REGISTRY
	rm -rf $(TARGET_DIR)/usr/share/vulkan/registry
endef
TARGET_FINALIZE_HOOKS += PLASTRON_NO_VULKAN_REGISTRY
endif

# ICU is here for the .NET ports, which open libicuuc, libicui18n and
# libicudata (board/zyperos/ports.config). Its two programs that pack data for
# a build, and the libraries of its tools and of its own tests, are nothing's
# on a handheld.
ifeq ($(BR2_PACKAGE_ICU),y)
define PLASTRON_NO_ICU_TOOLS
	rm -f $(TARGET_DIR)/usr/bin/icuexportdata $(TARGET_DIR)/usr/bin/pkgdata
	rm -f $(TARGET_DIR)/usr/lib/libicutu.so* $(TARGET_DIR)/usr/lib/libicutest.so*
endef
TARGET_FINALIZE_HOOKS += PLASTRON_NO_ICU_TOOLS
endif

# The 32-bit ARM (armhf) libraries of an aarch64 system (configs/
# lib32_defconfig): package/lib32 puts them in that system's /usr/lib32,
# beside its own 64-bit ones in /lib and /usr/lib, and the 32-bit loader
# has to find them there by itself, as PortMaster's 32-bit ports and the
# box86 they run x86 games with expect of a system that has armhf
# libraries in /usr/lib32. glibc's loader looks in its
# slibdir and its libdir when nothing else names a folder, so its slibdir
# is /usr/lib32: its own libraries go there, and its loader looks there
# first, then in /usr/lib, where it passes over the system's 64-bit
# libraries as the wrong class. The loader itself stays
# /lib/ld-linux-armhf.so.3, the interpreter every armhf program names.
ifeq ($(BR2_PLASTRON_LIB32_WORLD),y)
GLIBC_CONF_ENV += libc_cv_slibdir=/usr/lib32 libc_cv_rtlddir=/lib
# And Mesa's GBM backend (dri_gbm.so), which libgbm loads from a folder
# fixed when it is built ($libdir/gbm): the system's /usr/lib/gbm is its
# 64-bit one
MESA3D_PX2_CONF_OPTS += -Dgbm-backends-path=/usr/lib32/gbm
endif
