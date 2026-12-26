CHECKS += check-jumppop
#| a jump's letter over a shelf (src/jumppop.c), drawn by SDL's software renderer at the times
#| tools/jumppop-check.c gives it and no other: in quick, whole for letter-hold, gone in fade-out; held, a
#| letter every repeat, whole at every ms as its letter changes; one that comes as another goes as strong as
#| that one was and never weaker on its way; hidden, nothing drawn (skips without SDL2)

# The letter's own clock, the menus stubbed (tools/jumppop-check.c)
JUMPPOP_PKG := sdl2 SDL2_ttf

check-jumppop:
	@if pkg-config --exists $(JUMPPOP_PKG) 2>/dev/null; then \
		$(MAKE) --no-print-directory build-native/jumppop-check && ./build-native/jumppop-check; \
	else \
		echo "check-jumppop: skipped, no SDL2"; \
	fi

build-native/jumppop-check: tools/jumppop-check.c src/jumppop.c src/jumppop.h src/keyrepeat.h src/platform.h \
                            src/theme.h src/ui.h src/design.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g $$(pkg-config --cflags $(JUMPPOP_PKG)) \
	      -o $@ tools/jumppop-check.c src/jumppop.c $$(pkg-config --libs $(JUMPPOP_PKG))
