CHECKS += check-latework
#| work that can wait (`src/latework.h`): none before the home's first frame nor in the ten seconds
#| after it, none from a game's start until ten seconds after its end (the in-game menu open for a
#| minute and a game with no pass of this loop too), a game before the first frame starts nothing, the
#| start's end is said once and for good, and the clock's wrap changes nothing; and a device's own late
#| work (`device_late` in `sd/zyperos/launch.sh`): once a boot, on the launcher's word on a FIFO or when
#| a launcher ends with no home drawn, never twice (a launcher that dies after its word, one that fails
#| again and again, the script run again after USB Drive), and nobody waits when nobody reads

check-latework: build-native/latework-check
	@./build-native/latework-check
	@sh tools/latehook-check.sh

build-native/latework-check: tools/latework-check.c src/latework.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O2 -g \
	      -o $@ tools/latework-check.c
