CHECKS += check-raplaying
#| what is being played, told to RetroAchievements (src/raplaying.h), with stand-ins for the
#| request and the device database: the session and then the pings with the game's title, only once
#| the emulator says the game runs and the game's set is here, in either order, and nothing for a
#| load it refused; none while the game is held or over, a network that comes up found, a refusal
#| not asked again, and a start that waits for none of it. Show Game on Profile is Off for an
#| account that was here before the row, On for a new sign-in, and stays as it was when the card
#| refuses the change. No request is made (needs SDL2; skips without it)
check-raplaying:
	@if pkg-config --exists sdl2 2>/dev/null; then \
		mkdir -p build-native; \
		$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
		  -DPLAYING_FIRST_MS=100 -DPLAYING_EVERY_MS=200 \
		  $$(pkg-config --cflags sdl2) -Isrc \
		  -o build-native/raplaying-check tools/raplaying-check.c src/raplaying.c \
		  $$(pkg-config --libs sdl2) && \
		./build-native/raplaying-check; \
	else echo "skipped: no SDL2 for the now playing check"; fi
