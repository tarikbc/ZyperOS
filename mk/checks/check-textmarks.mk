CHECKS += check-textmarks
#| Vietnamese capitals with two marks over them (Ấ, Ể, Ỗ, Ắ), the only letters of ZyperOS's
#| languages that stand over Lexend's ascent: SDL_ttf draws such a line lower in its surface,
#| and ui_text lifts it back by ui_text_overhang, so in Lexend's roles and in MP4's
#| handwriting the line keeps its baseline (with the word MENU in it too) and its marks are
#| drawn, not cut (skips without SDL2)
