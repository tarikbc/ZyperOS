CHECKS += check-hometoast
#| the top bar under a toast of the launcher's own (src/hometoast.c), frame by frame on a clock of its
#| own: the clock and the battery go as a long toast comes, a short one leaves them, and they are whole
#| in the last frame drawn after one toast, two and three in a row, one in another's place, one taken
#| away early at any moment, the level bar over it, and a song's or the library's cut off. And its
#| words: a text's first sentence the news, the rest the detail, a name whole; one that stands for as
#| long as its cause does; one said before work that draws nothing (skips without SDL2)

HOMETOAST_PKG := sdl2 SDL2_ttf

check-hometoast:
	@if pkg-config --exists $(HOMETOAST_PKG) 2>/dev/null; then \
		$(MAKE) --no-print-directory build-native/hometoast-check && ./build-native/hometoast-check; \
	else \
		echo "check-hometoast: skipped, no SDL2"; \
	fi

build-native/hometoast-check: tools/hometoast-check.c src/hometoast.c src/hometoast.h src/songpop.c src/songpop.h \
                              src/toast.c src/toast.h src/topbar.h src/app.h src/ui.h src/uisound.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g $$(pkg-config --cflags $(HOMETOAST_PKG)) \
	      -o $@ tools/hometoast-check.c src/hometoast.c src/songpop.c src/toast.c $(I18N_SRC) $$(pkg-config --libs sdl2) -lm
