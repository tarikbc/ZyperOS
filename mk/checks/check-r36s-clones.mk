CHECKS += check-r36s-clones
#| the R36S clone boards: each overlay in board/r36s/overlays/clone-*.dtbo is dtc's build of its
#| .dts and holds its board's lines as the board's stock tree has them (dArkOSen-R36S's, or the
#| K36's and the R36 Ultra's own: the panel's mode and init commands, its reset, its power switch or
#| RK817 rail, the sticks' enable and which axes turn round, the speaker's amplifier line and sound
#| card, the second slot, the battery), written out by hand in the check, apart from the script that
#| makes them; the card carries the clone tree and every overlay, boot-prelude.cmd's zy_clone= boots
#| them, the installer's Clone boards are the same boards and the kernel has the amplifier's driver.
#| Each board's sound, played from the files (the kernel's line boot-prelude.cmd gives a clone,
#| etc/default/jackswitch, jackswitch's rule, the clone tree's jack, the card its overlay turns on):
#| with nothing in the jack (its line low) the codec's Playback Mux is the speaker's output (SPK, the
#| class D, for the cards with the speaker on it; HP for the card with an amplifier fed from the
#| headphone output), with headphones in HP. Each overlay laid on the built clone tree is checked
#| by the image build (post-image.sh) and `make r36s-kernel`, the jack active high there. Host
#| Python and dtc, no device

# The R36S clone boards' overlays and their wiring (plastron/scripts/r36s-clone-check.py)
check-r36s-clones:
	@python3 -I plastron/scripts/r36s-clone-check.py
