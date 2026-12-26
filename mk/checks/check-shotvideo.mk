#@ skips: linux
CHECKS += check-shotvideo
#@ handhelds
#| a screenshot over MP4's video (MENU+L1, and any frame read back through `plat_grab_next`): the
#| present code of `src/device/pixel2.c` (the GKD Pixel 2's, the R36S's and the BatleXP G350's) and
#| `src/device/brick.c`
#| (the Smart Pro's, the Brick's and the Brick Pro's) and `src/device/rg35xxsp.c` (the RG35XX SP's), cut out of the files as they are, with the shared grab of
#| `src/platform.c`, on SDL's software renderer, a case for every handheld in config/handhelds by
#| the file its image's platform layer runs (one with no case, or on neither file, fails): a frame
#| of MP4's
#| player, its picture under the frame and the controls' band and a soft edge over it, is shot the
#| frame's size and opaque, the picture in its place (its own part of the texture), the band, the
#| soft edge blended over the picture as the panel blends it, and the ground around; on the Pixel
#| 2's turned panel, the R36S's, the R36H's, the RGB20S's, the G350's and QEMU's, the R36S Plus's square one under its 1024 x
#| 1024 canvas, the R46H's 1024 x 768 one, the RG35XX SP's 640 x 480 one, and the Smart Pro's scaled canvas, where 1.1.1-rc.11
#| saved a blank player (a hole where the video is), and with CRT Curved on and on the Brick's own
#| panel, where the picture is in the frame; the shot taken once, on the frame asked for, and the
#| frame's draw color given back; a frame with no shot asked makes and reads back nothing more.
#| Skips where SDL's software renderer has no premultiplied blend (SDL 2.30's on Linux)

# The parts of the files the check builds, cut from them at each run: from the
# line that starts with $(2) to the end of the function whose first line
# starts with $(3) (its closing brace at the start of a line). Rebuilt at
# every run, as the files may have changed.
SV_DIR := build-native/shotvideo
SV_CUT = awk -v s='$(2)' -v e='$(3)' '!on && index($$0, s) == 1 { on = 1 } on { print } \
         on && index($$0, e) == 1 { fn = 1 } fn && /^}/ { exit }' $(1)
SV_CFLAGS = -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -D_GNU_SOURCE -O1 -g \
            $$(pkg-config --cflags sdl2) -Isrc -I$(SV_DIR)

# Each handheld in config/handhelds by the present code its platform layer
# runs (ZYDEV_BACKEND): the Pixel 2's file, or one that includes it (the
# R36S's), or the Brick's (which the Smart Pro runs), or the RG35XX SP's own;
# each build is given its handhelds and fails one it has no case for. A
# handheld on another file is held by none and fails here.
check-shotvideo: $(SV_DIR)/pixel2-check $(SV_DIR)/brick-check $(SV_DIR)/rg35xxsp-check
	@px=; br=; sp=; for row in $$(awk '{ sub(/#.*/, "") } NF { print $$1 ":" $$NF }' config/handhelds); do \
		d=$${row%%:*}; b=$$(sed -n 's/^ZYDEV_BACKEND = //p' config/device/$${row#*:}.mk); \
		if [ "$$b" = pixel2 ] || grep -q '^#include "pixel2.c"' src/device/$$b.c 2>/dev/null; then px="$$px $$d"; \
		elif [ "$$b" = brick ] || grep -q '^#include "brick.c"' src/device/$$b.c 2>/dev/null; then br="$$br $$d"; \
		elif [ "$$b" = rg35xxsp ]; then sp="$$sp $$d"; \
		else echo "  FAIL check-shotvideo: $$d's platform layer (src/device/$$b.c) runs neither src/device/pixel2.c's, src/device/brick.c's nor src/device/rg35xxsp.c's present code: give it its cut and its build here"; exit 1; fi; \
	done; \
	SDL_VIDEODRIVER=dummy ./$(SV_DIR)/pixel2-check $$px && SDL_VIDEODRIVER=dummy ./$(SV_DIR)/brick-check $$br && \
		SDL_VIDEODRIVER=dummy ./$(SV_DIR)/rg35xxsp-check $$sp

$(SV_DIR)/parts: src/platform.c src/device/pixel2.c src/device/brick.c src/device/rg35xxsp.c FORCE
	@mkdir -p $(SV_DIR)
	@$(call SV_CUT,src/platform.c,/* ---- a frame read back (plat_grab_next),void plat_grab_frame) \
		> $(SV_DIR)/platform_grab.c
	@$(call SV_CUT,src/device/pixel2.c,/* A video under this frame: plat_video_under.,void plat_present(void)) \
		> $(SV_DIR)/pixel2_part.c
	@$(call SV_CUT,src/device/rg35xxsp.c,/* A video under this frame: plat_video_under.,void plat_present(void)) \
		> $(SV_DIR)/rg35xxsp_part.c
	@awk '/^static SDL_Texture \*screen_tex;$$/, /} under;$$/' src/device/brick.c > $(SV_DIR)/brick_state.c
	@$(call SV_CUT,src/device/brick.c,static bool fx_done;,void plat_video_under) > $(SV_DIR)/brick_part.c
	@for f in platform_grab pixel2_part rg35xxsp_part brick_state brick_part; do \
		[ -s $(SV_DIR)/$$f.c ] || { echo "  FAIL check-shotvideo: nothing cut for $$f.c (its first or last line moved)"; exit 1; }; \
	done
	@touch $@

$(SV_DIR)/pixel2-check: tools/shotvideo-check.c $(SV_DIR)/parts $(wildcard src/*.h src/device/*.h)
	$(CC) $(SV_CFLAGS) -DSV_PIXEL2 -o $@ tools/shotvideo-check.c $$(pkg-config --libs sdl2)

$(SV_DIR)/brick-check: tools/shotvideo-check.c $(SV_DIR)/parts $(wildcard src/*.h src/device/*.h)
	$(CC) $(SV_CFLAGS) -DSV_BRICK -o $@ tools/shotvideo-check.c $$(pkg-config --libs sdl2)

$(SV_DIR)/rg35xxsp-check: tools/shotvideo-check.c $(SV_DIR)/parts $(wildcard src/*.h src/device/*.h)
	$(CC) $(SV_CFLAGS) -DSV_RG35XXSP -o $@ tools/shotvideo-check.c $$(pkg-config --libs sdl2)
