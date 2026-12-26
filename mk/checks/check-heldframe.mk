CHECKS += check-heldframe
#| the launcher's frames while a game still holds the display: `plat_present` cut out of
#| `src/device/pixel2.c` (which `src/device/r36s.c` includes) and `src/device/rg35xxsp.c` as it is, on
#| SDL's software renderer with SDL's allocations counted, and `src/displayback.c` asking a stand-in
#| display: 600 held frames leave SDL's buffers as they were, the driver is told to run each, each takes a
#| frame's time in the ask for the display and no longer, the frame in which the display is let go is shown, and the frames after it
#| wait for nothing. Skipped without SDL2

HELD_DIR := build-native/heldframe

check-heldframe:
	@if ! pkg-config --exists sdl2 2>/dev/null; then echo "check-heldframe: skipped, no SDL2"; exit 0; fi; \
	mkdir -p $(HELD_DIR); r=0; for d in pixel2 rg35xxsp; do \
		awk '/^#define HELD_FRAME_MS / { print } /^void plat_present\(void\)$$/ { on = 1 } on { print } on && /^}/ { exit }' src/device/$$d.c > $(HELD_DIR)/$$d.inc; \
		[ -s $(HELD_DIR)/$$d.inc ] || { echo "  FAIL check-heldframe: no plat_present in src/device/$$d.c"; exit 1; }; \
		$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-function -O1 -g $$(pkg-config --cflags sdl2) -Isrc -I$(HELD_DIR) \
			-DHELD_PART="\"$$d.inc\"" -DHELD_FILE="\"src/device/$$d.c\"" -o $(HELD_DIR)/$$d-check \
			tools/heldframe-check.c src/displayback.c $$(pkg-config --libs sdl2) || exit 1; \
		SDL_VIDEODRIVER=dummy ./$(HELD_DIR)/$$d-check || r=1; \
	done; exit $$r
