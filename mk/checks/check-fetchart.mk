CHECKS += check-fetchart
#| the pixel art of Fetch, the game of zyperos.com's Player 2 demo, is what
#| `design/tools/genfetch.py` makes (`site/player-two-art.js`): Zyper's frames from
#| `src/zyperbody.c`, Shurastey's from `design/tools/shurasteydef.py`, the toys of
#| `design/pixel/toys`, the meadow, none stale (needs a C compiler)

check-fetchart:
	@python3 design/tools/genfetch.py --check
