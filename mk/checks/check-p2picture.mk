CHECKS += check-p2picture
#| the play page's picture with no browser (`res/web/play/picture.js`, plain functions: a frame's
#| unpacked bytes in, pixels out), on the frames `p2codec-check` writes: an NES's 100 frames each
#| to the pixel, with no frame with moves and none wide among them; the 200 frames with moves (two
#| layers that scroll, then thousands of colors, then the first again), every eighth to the pixel
#| and each kind of frame met; a delta with no frame before it, or onto one of another kind, does
#| not fit and a KEY does; a frame that is not one (cut short, a table of no moves, a block with a
#| move the frame has not got, flags that do not go together) is refused and leaves no frame to add
#| to (needs node; says so and skips without it)

check-p2picture: build-native/p2codec-check
	@if ! command -v node > /dev/null 2>&1; then \
		echo "check-p2picture: skipped (needs node)"; \
	else \
		mkdir -p build-native/p2picture && ./build-native/p2codec-check build-native/p2picture > /dev/null \
			&& node tools/p2picture-check.js build-native/p2picture; \
	fi
