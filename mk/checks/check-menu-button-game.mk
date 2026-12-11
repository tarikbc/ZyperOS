CHECKS += check-menu-button-game
#| The MENU Button in a game (diatom/test/menubutton.py), the stub core at 10 fps and the pad by
#| script: RUN menu=r3 makes R3 tapped or held open the menu, R3+L1 MENU's screenshot, and the core
#| never reads R3, L3 still the game's; with no menu= R3 is the game's and opens nothing; RUN
#| menu=select makes SELECT held a second open the menu as it is let go, a short SELECT the game's
#| after it is let go, SELECT+R1 the save. Diatom's desktop port built into diatom/build/menubutton
#| (skips without SDL2)
