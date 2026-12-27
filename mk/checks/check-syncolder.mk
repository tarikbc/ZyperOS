CHECKS += check-syncolder
#| The older copies a handheld makes itself (`src/syncolder.c`, `src/syncconfl.c`) stay the 30 days
#| Two Saves says: the save not picked, two of them at one moment, a resume the start refused, the
#| save a put back took the place of and a save of many files, each beside versions there before,
#| with Syncthing's own thinning out run over them at one minute to 29 days, and gone past the 30;
#| none takes a name that is there, a long name has a rule, no save is replaced that could not be
#| kept, and one an earlier version made is found and put back as well
check-syncolder: build-native/syncolder-check
	@./build-native/syncolder-check

# tools/syncolder-check.c takes in src/syncconfl.c itself
SYNCOLDER_CHECK_SRC := src/syncolder.c src/atomic.c src/resumesave.c

build-native/syncolder-check: tools/syncolder-check.c $(SYNCOLDER_CHECK_SRC) src/syncconfl.c src/syncolder.h src/syncconfl.h src/safemove.h src/syncfolders.h tools/syncthin.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) -o $@ tools/syncolder-check.c $(SYNCOLDER_CHECK_SRC)
