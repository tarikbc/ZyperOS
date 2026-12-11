CHECKS += check-pklayer
#| portkeys's overlay on the A133's display engine's own layer (`tools/pklayer.h`, `tools/pklayer_sunxi.c`,
#| `src/sunxi_layer.h`), against a stand-in `/dev/disp`, `/dev/ion` and fb0's turn in sysfs, for the Brick,
#| the Brick Pro and the Smart Pro, each panel and turn as its profile says it: opening turns the layer off and nothing else; three uncached CMA buffers
#| at the first frame; a frame is one SET_CONFIG2 on channel 2, layer 0, zorder 8, premultiplied, its size,
#| crop and window pixel for pixel, never fb0's channel 1 and never /dev/fb0; its pixels the cursor
#| window's byte for byte, on the Smart Pro's panel where the kernel's own turn for degree0 3 puts fb0's;
#| never written into the buffer on the panel or the one before it; hide and close turn it off, a new
#| portkeys and the launcher too after one killed with it up; an unknown turn or shape no overlay; no
#| frame and never the system heap when the CMA heap is full; the window cut at the panel's edges
check-pklayer: build-native/pklayer-check
	@./build-native/pklayer-check

# The A133 handhelds' panels from their profiles (and what those link)
PKLAYER_PROFILES := src/device/brick_profile.c src/device/brickpro_profile.c src/device/smartpro_profile.c \
                    src/device/td_model.c src/device/brick_model.c src/device/brickpro_model.c \
                    src/device/smartpro_model.c src/device/pixel2_coreopts.c src/device/brick_coreopts.c
build-native/pklayer-check: tools/pklayer-check.c tools/pklayer.c tools/pklayer.h tools/pklayer_sunxi.c \
                            src/sunxi_layer.h tools/pkover.c tools/pkover.h src/osdbar.c src/osdbar.h \
                            $(PKLAYER_PROFILES) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -Isrc -Itools \
	      -o $@ tools/pklayer-check.c tools/pklayer.c tools/pkover.c src/osdbar.c $(PKLAYER_PROFILES) -lm
