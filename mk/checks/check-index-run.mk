CHECKS += check-index-run
#@ slots: 1
#| whose run the music index's run is (src/mp4d/index.h): each word says the number the run was asked
#| for with, a run under way that is asked for again goes on as the new asker's, and the last word said
#| again to a new connection is the old run's (tools/indexrun-check.c, the run's own code with a stand-in
#| for the tags' reader); then the real launcher against a stand-in daemon that first says another
#| run's end: the launcher takes the end of its own run and shows the tags, and a card read again while
#| a run goes gets one more run at its end (tools/indexrun-check.py)

check-index-run: build-native/indexrun-check native
	@./build-native/indexrun-check
	@python3 tools/indexrun-check.py

build-native/indexrun-check: tools/indexrun-check.c src/mp4d/index.c src/mp4d/index.h src/mp4d/tags.h \
                             src/mp4index.c src/mp4index.h src/atomic.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/indexrun-check.c src/mp4d/index.c src/mp4index.c src/atomic.c -lpthread
