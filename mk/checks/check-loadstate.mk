CHECKS += check-loadstate
#| A game's loading picture (DESIGN.md 11.73), the launcher and Diatom together: the real launcher
#| in desk mode's dummy window with Diatom's desktop build and its stub core as the NES's, as every
#| handheld in config/handhelds. A load going on until the check ends it asks for its picture as it
#| starts and the launcher draws and writes it; then in order, each step at its event, not at a
#| time: no picture before the hold, the panel the launcher's picture once its file is complete (not
#| the shelf, not black), the load's end, then the game's first frame. Reset from the in-game menu,
#| its load going on until the check has its shot, gets the resume's picture with Zyper, the paused
#| game dimmed under it; a start inside the hold has the launcher stop at its RUNNING, nothing
#| written and nothing shown

# A game's loading picture end to end (tools/loadstate-check.py): Diatom and
# its stub built first. Skipped without SDL2.
check-loadstate: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/loadstate-check.py; \
	else echo "check-loadstate: skipped, no SDL2"; fi
