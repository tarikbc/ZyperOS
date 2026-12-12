CHECKS += check-lstick
#| Left Stick as D-pad, a game's Controls tab's row (`src/lstick.h`): every system in `config/systems.cfg`
#| decided (its controllers had no stick, `lstick|tag|dpad`, or it keeps its stick), `lstick=dpad` sent for
#| the NES and PICO-8 with the setting On on a handheld with a left stick and never Off, without one, or for
#| the N64; the row offered for an NES game and a PICO-8 cart on the R36S and the Smart Pro, never on the
#| Pixel 2 and the Brick or for the N64; a game's own value over its system's over the old MENU > System
#| row's (`lstick.dpad`), On on a new card, an Off there kept by every game with no choice of its own, a
#| key removed when it equals what it falls back to; Diatom's stick as the d-pad held and let go at the
#| launcher's own places (`src/stickpad.h`); an axis Diatom's ports read as a push (`diatom/port/stickaxis.h`,
#| Auto Off's) the very axis the launcher calls pushed, on every value; and your PICO-8's lines with the left stick as SDL's `leftx`
#| and `lefty` where the stick is ABS_X and ABS_Y
