CHECKS += check-diatom
#| Diatom's own suite (diatom/Makefile's check) on its desktop port with the stub core: the port
#| seam, core facts, a core's options as OPTION lines (a long list carried on in OPTMORE lines,
#| whole values only), achievements, screens, the protocol, the state plane, resident cores, save
#| states packed and read back (old ones too), Same Buttons (`SETSAME`: port 1 reads port 0's
#| buttons and stick through the same map, refused between games, while player 2's guest has
#| port 1 and on a core with one port, off at every start), the card's frame of play written once a minute in
#| and never again, Auto Off in a game played with the sticks alone (test/idlesticks.py: a stick off its dead
#| middle is somebody there, IDLE only once they rest), a screenshot felt and said as it is taken (test/shotfeel.py, `check-shotfeel`'s
#| Diatom half), the Microphone hotkey held a blow a core with a microphone open reads every frame
#| and silence otherwise, SELECT+Y the game's before it listens (test/mic.py); then the launcher's own Diatom link against it (tools/gamezone-check.c): the zone
#| chosen in Date & Time reaches a game's clock, a new zone the next game with no restart, and a
#| Diatom started again its first game (skips without SDL2)
