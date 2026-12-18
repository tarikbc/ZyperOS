CHECKS += check-outmode
#| the mode a display is driven at (src/outmode.h), as the launcher and Diatom both ask for it: a
#| panel's one mode, a TV's preferred one up to 1920x1080 at 60 Hz, the biggest inside that for a
#| 4K or a 120 Hz set, never an interlaced one; and the RG35XX SP's HDMI port
#| (src/device/rg35xxsp_hdmi.c): the kernel's DRM hotplug told from every other uevent, and the
#| port's connector and the panel's found and read in a stub /sys/class/drm
check-outmode: build-native/outmode-check
	@./build-native/outmode-check

build-native/outmode-check: tools/outmode-check.c src/outmode.h src/device/rg35xxsp_hdmi.c \
                            src/device/rg35xxsp_hdmi.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g \
	      -DRG35XXSP_DRM_SYSFS='"build-native/outmode-sys"' -Isrc \
	      -o $@ tools/outmode-check.c src/device/rg35xxsp_hdmi.c
