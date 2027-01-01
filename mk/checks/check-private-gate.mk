CHECKS += check-private-gate
#@ quiet
#| a frame with a secret goes up only once a capture says it is hidden, which looks again once the
#| last one has left the panel (src/private.c, src/capsay.c), against captures that answer, are slow,
#| say nothing, hang and end by themselves, and against its door (src/zycap/serve.c) with a menu over
#| a port that comes while it is busy, also behind a share's reader; with none there asking costs nothing, and a still screen draws
#| the frames it takes; a menu over a game closed with a frame not seen to land, hidden until the
#| game's own first frame is on the panel and no longer (tools/private-gate-check.c, no window)
.PHONY: check-private-gate
check-private-gate: build-native/private-gate-check
	@./build-native/private-gate-check

build-native/private-gate-check: tools/private-gate-check.c tools/private-capture.h src/private.c src/private.h src/capsay.c \
                                 src/capsay.h src/capshare.h src/zycap/serve.c src/zycap/serve.h
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -Isrc \
	      -o $@ tools/private-gate-check.c src/private.c src/capsay.c src/zycap/serve.c -lpthread
