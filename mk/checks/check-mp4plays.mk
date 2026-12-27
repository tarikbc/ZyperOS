CHECKS += check-mp4plays
#| MP4's record of what was played (src/mp4plays.h), for Recently Played and Most Played: a song
#| started is counted and dated, the record saved is the record loaded, the last started newest
#| first and the most started first, a file cut short keeps its whole lines, a foreign one is none,
#| a song on many lines is in the record once (twenty thousand songs too), and a record that was not
#| read whole is never written over the file

check-mp4plays: build-native/mp4plays-check
	@./build-native/mp4plays-check

build-native/mp4plays-check: tools/mp4plays-check.c src/mp4plays.c src/mp4plays.h src/atomic.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/mp4plays-check.c src/mp4plays.c src/atomic.c
