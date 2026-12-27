#@ skips: mac
CHECKS += check-border-lists
#@ handhelds
#| Border's two lists, a system's menu's and a game's, as every handheld in config/handhelds, light
#| and dark: the same words in the same order, each once (Off, Blur where the device draws it,
#| Handheld, Handheld, Whole, Your Own), so a shelf's menu built after the shown one (the panel's
#| width, measured over every shelf) can no longer write its words over an open list's
