#@ skips: mac
CHECKS += check-gamestall
#| a game whose emulator stopped, recorded where it stopped (src/gamestall.h): Diatom's loop not come
#| round for 10 s, no thread but the sound's using the CPU and the card not read, said once, and once
#| more when it went on after all; never for a slow load, a long build of shaders or a still picture;
#| the record of each thread, its state, wchan and kernel stack, then sysrq w, against a /proc of its
#| own and, on Linux, a real process that is stuck with its sound thread busy

check-gamestall: build-native/gamestall-check
	@./build-native/gamestall-check

build-native/gamestall-check: tools/gamestall-check.c src/gamestall.c src/gamestall.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g \
	      -o $@ tools/gamestall-check.c src/gamestall.c -lpthread
