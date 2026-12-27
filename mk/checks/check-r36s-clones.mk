CHECKS += check-r36s-clones
#| the R36S clone boards: each overlay in board/r36s/overlays/clone-*.dtbo is dtc's build of its
#| .dts and holds its board's lines as the board's stock tree has them (the V12 clones' and the G80
#| boards', or the K36's, the XiFan R36 Pro's, the R36 Ultra's and the R36 Ultra X's own: the panel's mode and init
#| commands, whether its clock lane rests while they go out, its reset, its
#| power switch or RK817 rail, the sticks' enable and which axes turn round, a button on another line
#| than the clone tree's (the R36 Ultra X's FN, L2 and R2), the speaker's amplifier
#| line and sound card, the second slot, the battery, and the charge's voltage where it is lower than
#| the stock tree's), written out by hand in the check, apart from
#| the script that makes them; the card carries the clone tree and every overlay, boot-prelude.cmd's
#| zy_clone= boots them, the installer's Clone boards are the same boards, r36s-boot.txt's help lists
#| them too, each id alone, and writes no setting out as a whole line, and the kernel has the
#| amplifier's driver; the clone tree and its overlays name nothing for their one red LED, but the
#| R36 Ultra's, the K36's, the R36 Pro's, the RX6H's and the EE clones', which have a blue one too, on gpio0 PA0, name both and say the light goes dark (LED
#| Lights' Off), and the V12 Variant 2's, which name red alone and say the same, which no tree or overlay of a genuine R36S says, and
#| the Y3506 tree deletes the genuine light with its colours and names its own blue one, on gpio0
#| PA0, which goes dark (Color has Blue and Off there). Each
#| board's sound, played from the files (the kernel's line boot-prelude.cmd
#| gives a clone, etc/default/jackswitch, jackswitch's rule, the clone tree's jack, the card its
#| overlay turns on): with nothing in the jack (its line low) the codec's Playback Mux is the
#| speaker's output (SPK, the class D, for the cards with the speaker on it; HP for the card with an
#| amplifier fed from the headphone output), with headphones in HP. The Y3506 boards (the R36S "Soy
#| Sauce") boot a tree of their own, rk3326-gameconsole-r36s-y3506-zyperos.dts, and their overlays
#| hold only the panel in its stock tree's native mode, the sound card (the class D alone, the class
#| D with its amplifier line on gpio3 PC4, or an amplifier on that line fed from HP) with the jack's
#| polarity, and the battery. Each card, run through the boot scripts, boots the tree its board goes
#| on with its overlay. Each overlay laid on the built tree it goes on is checked by the image build
#| (post-image.sh) and `make r36s-kernel`: the clone tree's jack active high and every button there;
#| on the Y3506
#| tree every button, the volume keys, the sticks, the RK817's interrupt, the DC port, the OTG
#| port's 5 V on the RK817's switch, both slots' UHS modes, the board's sound card and jack, the
#| light (red and blue, blue alone named) and the rails as the board's stock tree has them, and
#| no pin held twice. No overlay turns off a supply it names, and r36s-panel.py, on trees written
#| in the check, takes a panel's enable line with no supply beside it as its power switch. Host
#| Python and dtc, no device

# The R36S clone boards' overlays and their wiring (plastron/scripts/r36s-clone-check.py)
check-r36s-clones:
	@python3 -I plastron/scripts/r36s-clone-check.py
