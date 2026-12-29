CHECKS += check-portown
#| a port's own library that cannot load here (`src/portown.h`), over made-up ports and a made-up
#| system in /tmp: one that asks for a library neither the port nor the system has gives way to the
#| system's of the same name (an OpenAL from Ubuntu that asks for libsndio), a 32-bit port's to the
#| 32-bit one, and one that asks for another of the port's that cannot load; one that can load stays,
#| and so do one the system does not have, Android's and a computer's, and an SDL2 for X11 in a port
#| that starts PortMaster's Weston. What it asks for counts as there wherever in the port it is: far
#| down, in a hidden folder, in other capitals, in a file of another name that calls itself that; and
#| a port with a folder or a library that cannot be read keeps its own. The list launch.sh reads, and
#| none left from another port

check-portown: build-native/portown-check
	@./build-native/portown-check

build-native/portown-check: tools/portown-check.c src/portown.c src/portown.h src/portinfo.c src/portinfo.h src/card2io.c src/card2io.h src/pathat.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/portown-check.c src/portown.c src/portinfo.c $(CARD2IO_SRC) -lpthread
