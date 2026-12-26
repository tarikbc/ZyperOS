CHECKS += check-ownfile
#| a file of ZyperOS's own on the card against the system's copy (src/ownfile.h), which the log
#| says when Diatom does not stay up or dies as it loads a game: the same, one byte other at the first, a middle and the last
#| place, a block of zeros, cut short, empty, longer, gone, a folder in its place, and nothing said
#| for a card of another version, one with no VERSION, or an image with no copy; a damaged one
#| written again, read back and kept beside it, once, and never over another build of it

check-ownfile: build-native/ownfile-check
	@./build-native/ownfile-check

build-native/ownfile-check: tools/ownfile-check.c src/ownfile.c src/ownfile.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/ownfile-check.c src/ownfile.c
