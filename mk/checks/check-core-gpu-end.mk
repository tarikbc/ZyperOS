CHECKS += check-core-gpu-end
#| the order in which a game that drew with the GPU is put down (diatom/src/core.c, diatom/src/hw.c):
#| its core unloads the game, hears that the context goes, and ends (`retro_deinit`), all with its
#| context up, and the context goes last: the N64's two cores delete their GL objects only as they end

# Diatom's own two files with a made-up core and a port that only notes what
# it is asked. Plain C, no device.
check-core-gpu-end: build-native/core-gpu-end-check
	@./build-native/core-gpu-end-check

build-native/core-gpu-end-check: tools/core-gpu-end-check.c diatom/src/core.c diatom/src/hw.c diatom/src/vkhw_none.c \
                                   diatom/src/diatom.h diatom/src/corefail.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -Idiatom/src -Idiatom/include \
	      -o $@ tools/core-gpu-end-check.c diatom/src/hw.c diatom/src/vkhw_none.c \
	      diatom/src/corefail.c -ldl
