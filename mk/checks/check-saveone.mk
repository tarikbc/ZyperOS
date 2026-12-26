CHECKS += check-saveone
#| One save is one thing (`src/saveone.c`), on scratch folders: a PSP save is its whole folder and
#| an arcade game's the group of files its core writes, by their names (a memory card every game
#| shares is none, nor a path out of the folder); two handhelds' versions told apart, by whose
#| change each conflict copy says won; one version
#| taken whole, the program ended before each rename and the next start doing what is left,
#| the other version in the older copies; a third handheld, two copies of a file or a save changed
#| since: nothing moved; and whether a save is a whole one (`PARAM.SFO` newer than its data, a
#| listed file not there, an empty file)
check-saveone: build-native/saveone-check
	@./build-native/saveone-check

SAVEONE_CHECK_SRC := src/saveone.c src/syncconfl.c src/syncolder.c src/syncfile.c src/atomic.c src/resumesave.c

build-native/saveone-check: tools/saveone-check.c $(SAVEONE_CHECK_SRC) tools/saveone-step.h src/saveone.h src/syncolder.h src/safemove.h src/psfo.h src/syncconfl.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) -Drename=step_rename -Dunlink=step_unlink -include tools/saveone-step.h \
	      -o $@ tools/saveone-check.c $(SAVEONE_CHECK_SRC)
