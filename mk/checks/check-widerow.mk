CHECKS += check-widerow
#| how many items the rows about the canvas's middle show (DESIGN.md 11.1, src/canvas.h's
#| canvas_row_half) on every canvas: the home's row and gallery, the covers and the Video view's
#| band, as always on 4:3 and 1:1, to the edges on a wider one, and none twice on a short
#| shelf; and L1 and R1 on them, seven games on every canvas and never back to the same one

.PHONY: check-widerow
check-widerow:
	@$(MAKE) --no-print-directory $(NATIVE_J) -f mk/native.mk VERSION=$(VERSION) build-native/widerow-check
# Each line as it comes, but the strings it drew; the status is the program's
	@{ st=$$({ { SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build-native/widerow-check 2>&1; echo $$? >&3; } | \
		tee build-native/widerow-check.log | grep --line-buffered -v '^fit: ' >&4; } 3>&1); } 4>&1; \
	exit $${st:-1}
