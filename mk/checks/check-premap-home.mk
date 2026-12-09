CHECKS += check-premap-home
#| the cores Diatom maps ahead, the launcher and Diatom together: the real launcher in desk mode's
#| dummy window with Diatom's desktop build and its stub core under seven cores' names. A card with
#| only NES games maps fceumm alone; the Game Boy turned off maps no Game Boy core, but a Game Boy
#| favorite's core it does, its own (Gambatte) when it has one; the Game Boy on Gambatte maps
#| gambatte, not mgba; games of two systems copied on, one opened, starts on a core nobody mapped,
#| and back on the shelf the other's core is mapped in the same Diatom; a new Diatom is told the list
#| again

# The home's cores mapped ahead, end to end (tools/premap-home-check.py):
# Diatom and its stub built first. Skipped without SDL2.
check-premap-home: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/premap-home-check.py; \
	else echo "check-premap-home: skipped, no SDL2"; fi
