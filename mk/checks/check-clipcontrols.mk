CHECKS += check-clipcontrols
#@ handhelds
#| the controls over a clip are a film's: the launcher's picture of a film's controls (src/nowplaying_screen.c)
#| beside Diatom's of a clip's, put together from the parts that the launcher drew for it (src/clipcontrols.c,
#| diatom/src/clipfoot.c), dot for dot in each state, as near as the blend of the SDL in use lets them be, on a
#| 4:3, a square and a 16:9 screen, light and dark, in English, German and Russian; every word has room with
#| VHS Effect on, where one code draws both (diatom/src/tapelook.c); and the X at the foot of a game's rewind is where
#| a clip's is. KEEP=DIR keeps the pictures

check-clipcontrols: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined -Idiatom/src -Idiatom/include \
		      -o build-native/clipfoot-test diatom/test/clipfoot_test.c diatom/src/clipfoot.c diatom/src/tapelook.c diatom/src/tapewords.c -lz -lm && \
		$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -Isrc -Idiatom/src -Idiatom/include $$(pkg-config --cflags sdl2) \
		      -o build-native/clipblend diatom/test/clipblend.c $$(pkg-config --libs sdl2) -lm && \
		./build-native/clipfoot-test && \
		python3 tools/clipcontrols-check.py $(if $(KEEP),--keep $(KEEP)); \
	else echo "check-clipcontrols: skipped, no SDL2"; fi
