CHECKS += check-game-popups
#@ slots: 1
#| Pop-ups in This Game, the row over the in-game menu's Achievements list (DESIGN.md 11.46), in the
#| real launcher: desk mode's dummy window started back into a game against check-lstick-tab's
#| stand-in Diatom, its sounds written to a file (SDL's disk output) with each but the unlock's
#| silent. Right goes All, Unlocks Only, Off and round, Left back, A opens the three, each kept in
#| the library for that game (`cheevos.popups.GB.<file>`, gone when it is what every game has). Off,
#| the count of its set, two unlocks and a count moving say nothing and sound nothing, and both
#| unlocks are kept, owed to the account; still Off after a power cut. Unlocks Only with the game
#| running, a count moving says nothing and the next unlock has its pop-up and its sound. Another
#| game says its own; with a kind, or both, Off for every game the row says so (Unlocks Only,
#| Progress, Off) and goes to All for this one; and no row where the tab has a sentence
check-game-popups: native
	@python3 tools/game-popups-check.py
