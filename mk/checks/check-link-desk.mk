#@ skips: linux
CHECKS += check-link-desk
#| two Game Boys in Two Handhelds, and what is on each card after it: two launchers in desk mode's
#| dummy window, each with its own Diatom, Gambatte, card and ZyperNet program, over loopback
#| (`tools/zypernet/link-desk.py`), from a running game, from the shelf and from Connections, on
#| their own network and by USB cable. Each plays a game of its own with its own save
#| (`tools/gblink-rom.py`), filled with bytes from an earlier day, or has a copy of the other one's:
#| each game writes each byte that the link gives it to its cartridge, and `tools/gblink-save.c` in
#| front of the core tells what the game has there after each frame. What a match does to the games
#| is on the page before the press that does it ("Save in the game first" where a game starts
#| again), and a game that runs on Gambatte goes on as it is. MENU on one holds the other one, no
#| game runs under either, and the level keys work on both pages and on "Link Lost". A game that
#| clocks while the other one is at its title shows "Waiting", with the level keys, MENU and X
#| heard and the other game running on, and both go on with every byte as that one listens. It ends by
#| Quit in the menu, by X on the one that is held, by POWER, by Diatom gone on one, and by the whole
#| handheld gone; the other one is held, told that the other player left or that the link
#| is lost, and its Keep Playing and Quit are tried, and a copy ends with no question. The link
#| breaks on both ways and comes back: for a moment, in a transfer whose answer is lost, which shows
#| nothing; for longer, with "Link lost" and the time that is left on both, and under an open menu;
#| both games go on with no press. With nobody back in two minutes each player is asked, and Link
#| Again on both links them. After
#| each the save on the card is the game's own to the last byte, with each byte that the other game
#| sent once and in its order, and nothing else of it touched; the one on the crashed handheld's
#| card is whole and one that its game had; a guest that played a copy has each file it had and no
#| other. Then each game is opened from the home: on its own core, from that save and never from an
#| older state, and what it saves then is on the card. The connection cut in each part of the
#| meeting is told to the guest, the host waits on, and nothing is in either save. Skips without
#| the core, SDL2 or OpenSSL

check-link-desk: native
	@if [ -z "$(GBLINK_CORE_FILE)" ]; then \
		echo "check-link-desk: skipped, no Gambatte built for this computer (tools/gblink-core.sh)"; \
	elif [ -z "$(ZN_TLS)" ] || ! pkg-config --exists sdl2 2>/dev/null; then \
		echo "check-link-desk: skipped, no SDL2 or no OpenSSL"; \
	else \
		$(MAKE) --no-print-directory $(ZN_OUT)/zypernet >/dev/null && \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all >/dev/null && \
		$(CC) -O2 -shared -fPIC -Idiatom/src -o build-native/gblink-save.so tools/gblink-save.c -ldl && \
		GBLINK_CORE=$(GBLINK_CORE_FILE) python3 -B tools/zypernet/link-desk.py; \
	fi
