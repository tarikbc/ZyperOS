CHECKS += check-padart
#| the Player 2 page's controller in pixel art is what `design/tools/genpad.py` makes: every sprite
#| of `design/pixel/pad` and the page's `res/web/play/art.js`, none stale and none that no shape
#| makes; every edge of a leaned d-pad is lit or shaded, in the eight directions and both steps, and
#| with its outline no cell of a part touches what is behind it

check-padart:
	@python3 design/tools/genpad.py --check
