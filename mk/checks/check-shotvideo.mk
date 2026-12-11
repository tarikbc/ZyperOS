CHECKS += check-shotvideo
#| a screenshot over MP4's video (MENU+L1, and any frame read back through `plat_grab_next`): the
#| present code of `src/device/pixel2.c` (the GKD Pixel 2's and the R36S's) and `src/device/brick.c`
#| (the Smart Pro's and the Brick's), cut out of the files as they are, with the shared grab of
#| `src/platform.c`, on SDL's software renderer: a frame of MP4's player, its picture under the
#| frame and the controls' band and a soft edge over it, is shot the frame's size and opaque, the
#| picture in its place (its own part of the texture), the band, the soft edge blended over the
#| picture as the panel blends it, and the ground around; on the Pixel 2's turned panel, the R36S's
#| and QEMU's, the R36S Plus's square one under its 1024 x 1024 canvas, and the Smart Pro's scaled
#| canvas, where 1.1.1-rc.11 saved a blank player (a hole
#| where the video is), and with CRT Curved on and on the Brick's own panel, where the picture is in
#| the frame; the shot taken once, on the frame asked for, and the frame's draw color given back; a
#| frame with no shot asked makes and reads back nothing more. Skips where SDL's software renderer
#| has no premultiplied blend (SDL 2.30's on Linux)

# The parts of the files the check builds, cut from them at each run: from the
# line that starts with $(2) to the end of the function whose first line
# starts with $(3) (its closing brace at the start of a line). Rebuilt at
# every run, as the files may have changed.
SV_DIR := build-native/shotvideo
SV_CUT = awk -v s='$(2)' -v e='$(3)' '!on && index($$0, s) == 1 { on = 1 } on { print } \
         on && index($$0, e) == 1 { fn = 1 } fn && /^}/ { exit }' $(1)
SV_CFLAGS = -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -D_GNU_SOURCE -O1 -g \
            $$(pkg-config --cflags sdl2) -Isrc -I$(SV_DIR)

check-shotvideo: $(SV_DIR)/pixel2-check $(SV_DIR)/brick-check
	@SDL_VIDEODRIVER=dummy ./$(SV_DIR)/pixel2-check && SDL_VIDEODRIVER=dummy ./$(SV_DIR)/brick-check

$(SV_DIR)/parts: src/platform.c src/device/pixel2.c src/device/brick.c FORCE
	@mkdir -p $(SV_DIR)
	@$(call SV_CUT,src/platform.c,/* ---- a frame read back (plat_grab_next),void plat_grab_frame) \
		> $(SV_DIR)/platform_grab.c
	@$(call SV_CUT,src/device/pixel2.c,/* A video under this frame: plat_video_under.,void plat_present(void)) \
		> $(SV_DIR)/pixel2_part.c
	@awk '/^static SDL_Texture \*screen_tex;$$/, /} under;$$/' src/device/brick.c > $(SV_DIR)/brick_state.c
	@$(call SV_CUT,src/device/brick.c,static bool fx_done;,void plat_video_under) > $(SV_DIR)/brick_part.c
	@for f in platform_grab pixel2_part brick_state brick_part; do \
		[ -s $(SV_DIR)/$$f.c ] || { echo "  FAIL check-shotvideo: nothing cut for $$f.c (its first or last line moved)"; exit 1; }; \
	done
	@touch $@

$(SV_DIR)/pixel2-check: tools/shotvideo-check.c $(SV_DIR)/parts $(wildcard src/*.h src/device/*.h)
	$(CC) $(SV_CFLAGS) -DSV_PIXEL2 -o $@ tools/shotvideo-check.c $$(pkg-config --libs sdl2)

$(SV_DIR)/brick-check: tools/shotvideo-check.c $(SV_DIR)/parts $(wildcard src/*.h src/device/*.h)
	$(CC) $(SV_CFLAGS) -DSV_BRICK -o $@ tools/shotvideo-check.c $$(pkg-config --libs sdl2)
