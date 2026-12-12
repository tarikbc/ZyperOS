CHECKS += check-r36s-boards
#| the genuine R36S boards with a part of their own: each overlay in
#| board/r36s/overlays/board-*.dtbo is dtc's build of its .dts and holds what its board's own tree
#| has and nothing else (`board-r46h` and `board-r46hv22`: the R46H's motor line as the joypad's
#| `rumble-gpios`, and the V22's battery capacity and curve; `board-r36xx`: the RK817's LDO9 as `vcc_wifi`, 3.3 V, always on, for the
#| R36XX's Wi-Fi chip, and its model), on the genuine tree's own LDO9 node, which stays empty for
#| every other board; the card carries every overlay, boot-slots.cmd lays `zy_board=`'s after the
#| panel's, a clone board never gets one, r36s-boot.txt names each commented out, and usbrole's
#| facts name each rail. Each overlay laid on the built genuine tree after each panel's is checked
#| by the image build (post-image.sh) and `make r36s-kernel`. Host Python and dtc, no device

# The genuine boards' own overlays and their wiring (plastron/scripts/r36s-board-check.py)
check-r36s-boards:
	@python3 -I plastron/scripts/r36s-board-check.py
