CHECKS += check-match-holds
#@ slots: 1
#@ skips: mac
#| a match between two handhelds whose link breaks is held and goes on by itself, in each kind of match
#| (`src/zypernet/carry.c`). Two real ZyperNets and a game that stands on every button of both players
#| (`tools/zypernet/hold-check.py`): the wire is gone at a frame that nobody chose for 50 ms, 1 s, 6 s and a
#| minute, stands still, goes in the middle of a message, moves and only touches. No button is lost or comes
#| twice, both games stop and start once, and after another minute of play the two consoles have the same sum.
#| Two linked Game Boys too, on each of their two ways: each byte once, in its order.
#| Nobody else takes the other player's place, on either end, while that one is away: one with no word, with
#| another protocol, a new guest, a wrong proof. Who quits is heard at once with the link there, and can
#| leave at any moment without it; with nobody back in two minutes the match is over on both. In two network
#| namespaces of Linux also a radio out of range, one's Wi-Fi adapter out with its interface and its address,
#| which come new, and a radio that loses 1, 5 and 20 of a hundred packets.
#| And two launchers in desk mode's dummy window, each with its own Diatom, card and ZyperNet, on USB Cable and
#| on Wireless (`tools/zypernet/holds-desk.py`), where the guest's Wi-Fi also drops the host's network, and the
#| host's Wi-Fi adapter goes and comes: a break of a moment shows nothing, a longer one "Link lost" and
#| the time that is left on both, which goes with no press as the link is back; MENU there, a break under the
#| other player's menu, X, and the end after two minutes, with the saves as they were

# Diatom, its stub and the broker built first, as check-match-desk's
check-match-holds: native $(if $(ZN_TLS),$(ZN_OUT)/zn-hold-play)
	@if [ -n "$(ZN_TLS)" ]; then \
		$(MAKE) --no-print-directory $(ZN_OUT)/zypernet >/dev/null && \
		python3 -B $(ZN_LAB)/hold-check.py $(ZN_OUT)/zypernet $(ZN_OUT)/zn-hold-play && \
		python3 -B $(ZN_LAB)/hold-check.py $(ZN_OUT)/zypernet $(ZN_OUT)/zn-hold-play air; \
	else echo "check-match-holds: skipped, no OpenSSL"; fi
	@if [ -n "$(ZN_TLS)" ] && pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 -B $(ZN_LAB)/holds-desk.py; \
	else echo "check-match-holds: skipped the two launchers, no SDL2 or no OpenSSL"; fi

# A player with no console: ZyperNet's own session and a sum of every button
$(ZN_OUT)/zn-hold-play: $(ZN_LAB)/hold-play.c $(ZN_CORE) $(ZN_HEADERS) FORCE
	@mkdir -p $(ZN_OUT)
	$(CC) $(ZN_FLAGS) -D_GNU_SOURCE -o $@ $(ZN_LAB)/hold-play.c $(ZN_CORE)
