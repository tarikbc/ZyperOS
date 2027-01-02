CHECKS += check-ds-desk
#@ skips: mac
#@ slots: 1
#| two DS in Two Handhelds, and what is on each card after it: two launchers in desk mode's dummy
#| window, each with its own Diatom, card and ZyperNet program, over loopback
#| (`tools/zypernet/ds-desk.py`), from a running game, from the shelf and from Connections, on the
#| host's own network. A test core stands in for the DS: its save says how often its game went on
#| from it, and its states hold that save. Each player with the game plays it from their own save,
#| whatever its file is called, and what is won in the match is on the card while it is played. It
#| ends by Quit in the menu, by POWER and by the other handheld gone in the middle of it. After each
#| the save is whole with the match in it, another game's is as it was, and the game opened from the
#| home goes on from the match's save and never from its older state. A guest that played a copy has
#| each file it had and no other. Linux only, as the DS's radio is a packet socket; skips without
#| SDL2 or OpenSSL

# Diatom, its test cores and the broker built first
check-ds-desk: native
	@if [ "$$(uname -s)" != Linux ]; then \
		echo "check-ds-desk: skipped, the DS's radio needs Linux packet sockets"; \
	elif [ -z "$(ZN_TLS)" ] || ! pkg-config --exists sdl2 2>/dev/null; then \
		echo "check-ds-desk: skipped, no SDL2 or no OpenSSL"; \
	else \
		$(MAKE) --no-print-directory $(ZN_OUT)/zypernet >/dev/null && \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub radio-stub >/dev/null && \
		python3 -B tools/zypernet/ds-desk.py; \
	fi
