CHECKS += check-pathmove
#| "This path is now that path" (src/pathmove.h) and MP4's files that listen (src/mp4moved.h): an album
#| straight in Music/ goes under its artist, and the playlists, the favorites, the plays and the queue
#| kept for the next start name its songs where they are after it, a computer's own lines and the
#| other songs as they were; the power cut at each step in turn, and the next start leaves the folder
#| and every store on one side; a listener that cannot write, a playlist not read whole and a card
#| that refuses leave everything as before; a move the card has already said once and twice, kept
#| while a listener cannot write and given up after five starts; nothing written over; a song that
#| goes to another card keeps its line; a note of other hands (a path off the cards, "..", a link on
#| the way, a go of no pairs) moves nothing; a go kept for one listener is said to that one alone and
#| in the goes' order, also when the file was renamed again, three times in a row, and in a swap by
#| three renames; a said move cut at each step; a swap in one go swaps lines and plays, once, with
#| the power cut at each step; a delete is said once the file is gone and waits its turn behind a
#| kept move; a system move is no start, and a go is given up only for a store that is lost; a move
#| taken back is heard before the album's next rename; and how long a start with 4096 pairs takes

check-pathmove: build-native/pathmove-check
	@./build-native/pathmove-check

build-native/pathmove-check: tools/pathmove-check.c src/pathmove.c src/pathmove.h src/mp4moved.c src/mp4moved.h \
                             src/playlist.c src/playlist.h src/mp4plays.c src/mp4plays.h src/mp4hand.c \
                             src/mp4hand.h src/mp4queue.c src/mp4resume.h src/atomic.c src/pathat.c src/pathat.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -DPATHMOVE_CHECK -O1 -g -Isrc \
	      -o $@ tools/pathmove-check.c src/pathmove.c src/mp4moved.c src/playlist.c src/mp4plays.c \
	      src/mp4hand.c src/mp4queue.c src/atomic.c src/pathat.c -lm
