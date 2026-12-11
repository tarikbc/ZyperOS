################################################################################
#
# rk915: Rockchip's RK915 SDIO Wi-Fi driver and its firmware (see Config.in)
#
################################################################################

RK915_VERSION = bf237144d8fde7dffaef1777350b23d5d40d0920
RK915_SITE = $(call github,ImanolBarba,rk915,$(RK915_VERSION))
RK915_LICENSE = GPL-2.0-only (driver), PROPRIETARY (rk915_fw.bin, rk915_patch.bin)
RK915_LICENSE_FILES = LICENSE

RK915_MODULE_MAKE_OPTS = CONFIG_RK915=m

# The chip's firmware, as the repository has it at that commit, each file
# by its SHA-256: a tarball whose firmware is not these bytes stops the build
RK915_FIRMWARE = \
	rk915_fw.bin:f2d3a67176eaf06bce02a50ffc292c89c5f02fe33ba66daf18dec3389377e9e4 \
	rk915_patch.bin:d63f8d62e0ae0d7b21fd7b031a6e8360bcf90b722516c7e1278ed72c2e62c275

define RK915_CHECK_FIRMWARE
	$(foreach f,$(RK915_FIRMWARE),
		echo "$(lastword $(subst :, ,$(f)))  $(@D)/firmware/$(firstword $(subst :, ,$(f)))" | \
			sha256sum -c --status || { \
			echo "rk915: firmware/$(firstword $(subst :, ,$(f))) is not the file" \
				"expected (its SHA-256, RK915_FIRMWARE)" >&2; exit 1; })
endef
RK915_POST_EXTRACT_HOOKS += RK915_CHECK_FIRMWARE

# Where the driver asks the kernel's firmware loader for them
define RK915_INSTALL_FIRMWARE
	$(foreach f,$(RK915_FIRMWARE),
		$(INSTALL) -D -m 0644 $(@D)/firmware/$(firstword $(subst :, ,$(f))) \
			$(TARGET_DIR)/lib/firmware/$(firstword $(subst :, ,$(f))))
endef
RK915_POST_INSTALL_TARGET_HOOKS += RK915_INSTALL_FIRMWARE

$(eval $(kernel-module))
$(eval $(generic-package))
