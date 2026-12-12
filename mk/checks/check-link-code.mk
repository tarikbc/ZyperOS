CHECKS += check-link-code
#| the Link Cable's Join asking for the host's code on the number pad (DESIGN.md 11.5, 11.72): the
#| real launcher in desk mode's dummy window with Diatom's desktop build and its stub core as
#| Gambatte, and desk mode's stand-in for the Wi-Fi's joiner (`ZYPEROS_DESK_LINK_WIFI`), as the
#| Pixel 2, the Smart Pro and the R36S Plus (`tools/link-code-check.py`): Join finds the host, A on
#| it opens the pad titled with its name, on 1; every move round its edges; MENU leaves it with
#| nothing joined; digits typed with A, B deleting, START on three digits and X, Y, L1 and R1 doing
#| nothing, a fifth digit taking no room, and START joining with the password of the four typed;
#| the whole keyboard never drawn

# The number pad end to end (tools/link-code-check.py): Diatom and its stub
# built first. Skipped without SDL2.
check-link-code: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/link-code-check.py; \
	else echo "check-link-code: skipped, no SDL2"; fi
