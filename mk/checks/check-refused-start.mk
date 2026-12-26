CHECKS += check-refused-start
#| a start U-Boot refuses, on the Pixel 2, the R36S, the G350 and QEMU: each board's whole `boot.scr` run
#| with U-Boot's commands stubbed over a made-up boot partition. A good slot starts at once with nothing
#| written; a slot with no kernel, no device tree, a damaged one, or one the panel's overlay cannot go
#| on is tried twice, then the other slot starts, with its own files, root and slot; `bootstate.txt`
#| says which one fell where U-Boot refused the files, and stays as it was where the card did not read
#| them, so the next start tries the slot again, and the kernel's line says that this one is for one
#| time (`zyperos.once=1`); with no other system, or none that starts, the handheld turns off
