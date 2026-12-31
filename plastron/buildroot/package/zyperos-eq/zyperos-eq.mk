################################################################################
#
# zyperos-eq: ZyperOS's equalizer for ports, a LADSPA plugin, and the relay
# that lets a port's sound go for a save state, an alsa-lib I/O plugin
#
################################################################################

ZYPEROS_EQ_VERSION = 1.0
ZYPEROS_EQ_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/zyperos-eq/src
ZYPEROS_EQ_SITE_METHOD = local
# The plugin is ZyperOS's; ladspa.h is the LADSPA 1.1 API header, as
# alsa-lib carries it
ZYPEROS_EQ_LICENSE = GPL-3.0 (plugin), LGPL-2.1+ (ladspa.h)
ZYPEROS_EQ_LICENSE_FILES = LICENSE
ZYPEROS_EQ_DEPENDENCIES = alsa-lib

# The five bands are ZyperOS's src/eqdsp.h, the same file MP4, the menu
# music and Diatom shape their sound with
#
# That header is outside the package's own folder, so plastron's build.sh,
# which rebuilds a local package when its source changes, is told to watch
# it too. Without it rc.6 to rc.9 carried the plugin built for rc.5, missing
# the 3 dB boost cells (#429), found 2026-11-21 building rc.10
ZYPEROS_EQ_PLASTRON_INPUTS = /zyperos/src/eqdsp.h /zyperos/src/mixbus.h /zyperos/src/mixsession.h /zyperos/src/locallevel.h /zyperos/src/mixlevels.h /zyperos/src/btvol.h

# The relay stays loaded once it is: SDL2 keeps pointers into it (nodelete)
ZYPEROS_EQ_RELAY_FLAGS = -std=gnu11 -O2 -fPIC -DPIC -shared -Wall -Wextra -Wl,-z,nodelete

define ZYPEROS_EQ_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -O2 -fPIC -shared -Wall -Wextra \
		-I/zyperos/src -o $(@D)/zyperos_eq.so $(@D)/zyperos_eq.c -lm
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) $(ZYPEROS_EQ_RELAY_FLAGS) \
		-o $(@D)/libasound_module_pcm_zyrelay.so $(@D)/zyrelay.c -lasound -ldl -lpthread
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -O2 -fPIC -DPIC -shared -Wall -Wextra \
		-iquote /zyperos/src -o $(@D)/libasound_module_pcm_zymix.so $(@D)/zymix.c -lasound -lm -latomic
endef

# Where alsa-lib's ladspa PCM looks, and where its own plugins are
# (sd/zyperos/eq-port.sh names both)
define ZYPEROS_EQ_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/zyperos_eq.so $(TARGET_DIR)/usr/lib/ladspa/zyperos_eq.so
	$(INSTALL) -D -m 0644 $(@D)/libasound_module_pcm_zyrelay.so \
		$(TARGET_DIR)/usr/lib/alsa-lib/libasound_module_pcm_zyrelay.so
	$(INSTALL) -D -m 0644 $(@D)/libasound_module_pcm_zymix.so \
		$(TARGET_DIR)/usr/lib/alsa-lib/libasound_module_pcm_zymix.so
endef

$(eval $(generic-package))
