CHECKS += check-match-desk
#@ slots: 1
#| a match between two launchers in desk mode's dummy window, each with its own Diatom, stub core,
#| card and ZyperNet broker, over loopback (`tools/zypernet/match-desk.py`): a Pixel 2 with an R36S
#| and with a Brick that has no copy of the game, each side from the shelf and over a running game.
#| The guest picks the host by its name, the last press on either side. They meet on the host's own
#| network, with neither, one or both of them on a Wi-Fi network, where nobody can be met; the host's
#| is gone with the match, and with B before it, and the guest's list follows. One that does not
#| start is said, and the next try is as the first. A second host stands in that list with its own line.
#| The panel goes from the page that says Starting to the match's first frame with nothing between,
#| as desk mode writes down each screen it presents (`ZYPEROS_DESK_SHOWN`). MENU on one shows its
#| menu there and "The other player paused" on the other one, no game runs under either, the volume
#| keys and their bar work on both, and both menus at once wait for both players. The match ends by
#| Quit in the menu, by Quit on the side that waits, by POWER, which turns that handheld off, and by
#| a handheld that says nothing any more; the other one says why each time, that the other player
#| left or that the link is lost. After each the games
#| played before have their saves and states byte for byte, a game copied for the match is gone, and
#| each handheld plays on alone

# Diatom, its stub and the broker built first. Skipped without SDL2 or OpenSSL.
check-match-desk: native
	@if [ -n "$(ZN_TLS)" ] && pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory $(ZN_OUT)/zypernet >/dev/null && \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 -B tools/zypernet/match-desk.py; \
	else echo "check-match-desk: skipped, no SDL2 or no OpenSSL"; fi
