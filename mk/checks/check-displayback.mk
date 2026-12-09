CHECKS += check-displayback
#| the display taken back after a game (src/displayback.h), against a stand-in display and clock
#| with Linux's request numbers: a clean end (master at once, the game's last frame left up), a
#| crash (master asked for again until the dying Diatom lets go, then a black picture put up on the
#| CRTC it left empty, in SDL's own format so SDL's next flip is allowed, kept for the next crash),
#| a crash that turned the CRTC off (the panel's preferred mode), QEMU's XRGB8888 frames, a panel
#| listing more modes than it holds, a Diatom that never lets go (refused on the bound), the
#| per-frame try, and a refusal without master; and the boot splash's hand-over against a stand-in
#| splash that keeps master until told to stop: a start to the home (the first frame tells it once,
#| master asked for every millisecond until it lets go, a later game never telling it again), a
#| start straight back into a game (the display let go for the game before any frame: the splash
#| told and waited for, master dropped, the game's first ask given, the wait's own release and the
#| in-game menu's first frame telling and waiting for nothing), a splash that never lets go
#| (refused on the bound once), the port menu telling nothing; and `src/device/pixel2.c`, which
#| `src/device/r36s.c` includes, going through both for its two hooks
