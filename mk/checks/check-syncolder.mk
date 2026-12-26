CHECKS += check-syncolder
#| The older copies a handheld makes itself (`src/syncconfl.c`) stay the 30 days Two Saves says: the
#| save not picked, two of them at one moment, a resume the start refused and the save a put back
#| took the place of, each beside versions there before, with Syncthing's own thinning out run over
#| them at one minute to 29 days, and gone past the 30; each found under its own game and put back,
#| and one an earlier version made as well
check-syncolder: build-native/syncolder-check
	@./build-native/syncolder-check

SYNCOLDER_CHECK_SRC := src/syncconfl.c src/atomic.c src/resumesave.c

build-native/syncolder-check: tools/syncolder-check.c $(SYNCOLDER_CHECK_SRC) src/syncconfl.h src/syncfolders.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) -o $@ tools/syncolder-check.c $(SYNCOLDER_CHECK_SRC)
