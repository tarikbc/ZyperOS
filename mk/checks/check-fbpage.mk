CHECKS += check-fbpage
#| what plastron's splash on a framebuffer (`splash-fb.c`, the Brick's and the Smart Pro's) writes to
#| its page reaches the panel (`splash/src/fbpage.h`): on a stand-in whose panel shows the page
#| itself (the Brick's fb0) and one whose panel shows a copy made at each pan (the Smart Pro's fb0,
#| turned by the G2D), the panel is each frame as it is put; the turned one panned once a write and
#| never for nothing, the other never; a cleared page written again and shown; no pan counted while
#| another page is on the screen; and `splash-fb.c` reads the turn from fb0's rotate and writes its
#| page only through `fbpage_put` after the first frame

# Plain C, against the header splash-fb.c draws through and splash-fb.c's
# own source (its first frame's pan, the rest through fbpage_put)
check-fbpage: build-native/fbpage-check
	@./build-native/fbpage-check

build-native/fbpage-check: tools/fbpage-check.c plastron/buildroot/package/splash/src/fbpage.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -o $@ tools/fbpage-check.c
