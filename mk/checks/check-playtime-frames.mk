CHECKS += check-playtime-frames
#| MENU > Play Time draws from what it worked out once, at the memory's full clock (src/stats_screen.c,
#| src/menu_runner.c): desk mode's dummy window as the Pixel 2, 16 games played, one with a downloaded
#| name and one renamed; MENU still on Play Time until the launcher asks for the memory's slow clock
#| (`state`'s ram_slow), then an A read at that clock (ram_slow_pressed) opens the page at the full
#| clock; frames with nothing pressed read fewer pages of the library than there are frames (`stats`'
#| lib_reads; main read 13 a frame), and so do Down and Up held over the whole list a second time; the
#| names are the shelf's (the downloaded one, the player's own, the file's less its brackets) (builds the
#| host launcher)
