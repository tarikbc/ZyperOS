CHECKS += check-kbtype
#| a keyboard plugged into the handheld, typing in the on-screen keyboard (`src/kbtype.h`,
#| `keymap_text_button`), under the address sanitizer: printable ASCII alone kept, in order, a
#| character of two or three bytes dropped whole, the queue's room never passed, takes of any size
#| oldest first, the moved text's place wiped; while it types, its letters, digits and symbols no
#| button, Enter, Backspace, Escape and Left and Right the keyboard's done, delete, cancel and cursor

check-kbtype: build-native/kbtype-check
	@./build-native/kbtype-check

build-native/kbtype-check: tools/kbtype-check.c src/kbtype.h src/device/keymap.h src/device/keytext.h src/inbutton.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      $$(pkg-config --cflags sdl2) -o $@ tools/kbtype-check.c
