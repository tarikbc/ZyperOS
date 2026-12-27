CHECKS += check-about-thanks
#| About's Thanks page: every name of its tables (`src/about_thanks.c`: who wrote code, who
#| translated, who tested) is on the page, whole and in order, in every language and from the
#| narrowest panel to the widest, with the tips' row and the note at its end; no tester twice under
#| one handheld
check-about-thanks: build-native/about-thanks-check
	@./build-native/about-thanks-check

build-native/about-thanks-check: tools/about-thanks-check.c src/about_thanks.c src/about_thanks.h src/menu.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -o $@ tools/about-thanks-check.c src/about_thanks.c $(I18N_SRC)
