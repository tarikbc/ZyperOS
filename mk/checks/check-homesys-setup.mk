CHECKS += check-homesys-setup
#| ZyperOS Installer's Systems step on the host launcher: home-setup.txt, which launch.sh copies
#| out of the boot partition at a card's first start, sets MENU > Display > Home Systems once (the
#| shelf turned off is gone) and is taken away; a card's own setting is kept, and a file with no
#| hidden= line or a shot changes nothing; every system with games turned off and no group shows
#| them rather than the empty home, the setting kept (builds the host launcher)
