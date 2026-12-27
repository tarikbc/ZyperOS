#@ skips: linux
CHECKS += check-site-p2-smooth
#| the dogs of zyperos.com's Player 2 demo move smoothly (`tools/site-p2-smooth-check.js`): the
#| demo's game played with no browser, a sixtieth of a second at a time, 64 games, one by a visitor
#| who only fetches and the rest by one who wanders, flies and barks between his toys; Player 1
#| never turns twice while he is off the ground (he turned at every step under a toy once), no dog
#| turns three times in half a second, no dog's place goes one way, back and the first way again,
#| no pose comes back within a tenth of a second, and every game ends with eight toys; and on a
#| page that draws 30, 12 or 5 frames a second the game keeps the clock's time and a press that
#| comes and goes between two frames counts; START held a quarter of a second pauses once, a side
#| held as the game ends leaves the end there, a window left with a side held stays paused, the section out
#| of view and back in one report or for a moment plays on, the end goes on by itself when it
#| is back in view, a page that turns dark or light takes the valley with it, and one
#| long frame moves nobody by more than three steps (needs node; says so and skips without it)

check-site-p2-smooth:
	@if ! command -v node > /dev/null 2>&1; then \
		echo "check-site-p2-smooth: skipped (needs node)"; \
	else \
		node tools/site-p2-smooth-check.js; \
	fi
