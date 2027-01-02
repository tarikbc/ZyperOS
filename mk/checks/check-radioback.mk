CHECKS += check-radioback
#| the Wi-Fi a handheld was on is back after two handhelds' own network (`src/hotspot.c`,
#| `src/hotend.c`, `src/ownnet.c`, `src/wifi.c`), for the one that makes it and the one that joins,
#| Wi-Fi on and off before: after Stop, a start that failed, and a launcher killed while it looks, on
#| the other one's network and with its own up, once the next launcher starts; nothing of it in
#| wpa_supplicant.conf at any step, also when Sync brings a network meanwhile, so a power-off gives
#| the old Wi-Fi back as well. And the host's Wi-Fi adapter that loses contact in a match, for a
#| moment, for seconds, again as its network starts, and for good: the same network is there again on
#| the wlan0 that came, with its name, its password, its address also from a driver that makes up a new
#| one, and each server once; no supplicant comes up beside it; one whose hostapd stopped by itself
#| does not come again. Skipped with no mount namespace of Linux's

RADIOBACK = src/hotspot.c src/hotend.c src/ownnet.c src/hotspotuse.c src/wifi.c src/wifinow.c src/captive.c \
            src/captivedns.c src/spawn.c src/spawnread.c

check-radioback:
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory build-native/radioback && python3 -B tools/radioback-check.py build-native/radioback; \
	else \
		echo "skipped: SDL2's headers are not installed here"; \
	fi

build-native/radioback: tools/radioback.c $(RADIOBACK) $(RADIOBACK:.c=.h) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g $$(pkg-config --cflags sdl2) -o $@ tools/radioback.c $(RADIOBACK)
