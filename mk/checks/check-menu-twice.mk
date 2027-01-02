CHECKS += check-menu-twice
#@ slots: 1
#| MENU pressed twice is Quick Settings however quickly the second press follows, and a third closes
#| both, in the real launcher in desk mode's dummy window with the computer's own key (desk's `key`,
#| which a flush throws away as a real one; `press` never is): MENU let go and pressed again 3 to
#| 70 ms later on the home and in MP4, and the same from their menus, the sheet and gone.
#| Multiplayer's tile at home is the page that joins another handheld's game, and B the home. Over a
#| paused game, with a stand-in Diatom and the menu left on Reset: an A pressed in the game never
#| resets it (nor is it Quick Settings', nor a SELECT the menu's), not after MENU closed a page or a
#| question, not between MENU's let-go and the menu's first picture, and MENU twice is still Quick
#| Settings. And the kernel's queue as the menu over a game reads it (`src/device/padq.h`, `tools/padq-check.c`, a pipe
#| for the device): what came up to the let-go Diatom says (PAUSED `up=`) goes, what came after it is
#| the menu's, in order, a plain flush leaves nothing, and a device with the wall clock's times is
#| emptied. And SDL's queue on a computer (`src/device/sdlq.h`, `tools/sdlq-check.c`): a poll takes
#| what waited as it began and no more, so one command of a walk's is one poll though its answer
#| brings the next, and SDL's own mark hides nothing from a poll or a flush (this and the walk skip
#| without SDL2)
check-menu-twice: native
	@mkdir -p build-native
	$(CC) -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-function -O1 -g -fsanitize=address,undefined \
	      -Itools/ownkeys -Isrc -o build-native/padq-check tools/padq-check.c
	@./build-native/padq-check
	@if pkg-config --exists sdl2 2>/dev/null; then \
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc $$(pkg-config --cflags sdl2) \
	      -o build-native/sdlq-check tools/sdlq-check.c $$(pkg-config --libs sdl2) && \
	./build-native/sdlq-check; else echo "check-menu-twice: skipped SDL's queue: no SDL2 here"; fi
	@python3 tools/menu-twice-check.py
