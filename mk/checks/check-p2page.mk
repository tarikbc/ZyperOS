CHECKS += check-p2page
#| the Player 2 page in every state (`src/p2page.c`, DESIGN.md 11.43): Off, Same Buttons and Phone
#| at its top (Computer on the cable, two with no phone), the one in force ticked, Same Buttons not
#| live while the phone is on and the phone not live with nothing to start it over; each choice's
#| line, picture, sentence and small line; under the phone the code with Network and Password, or
#| the network's name and the Game PIN at title size; a line per player only while the phone is on;
#| the legend (A Choose, Start or Stop, Y Switch Wi-Fi both ways, B Close); the stop's and the
#| hotspot's moments and a failure; and in every language no state, nor the friend's page,
#| says Multiplayer

check-p2page: build-native/p2page-check
	@./build-native/p2page-check

build-native/p2page-check: tools/p2page-check.c src/p2page.c src/p2page.h src/p2.h src/keyhints.c \
                           src/keyhints.h src/menu.c src/menu.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -o $@ \
	      tools/p2page-check.c src/p2page.c src/keyhints.c src/menu.c $(I18N_SRC)
