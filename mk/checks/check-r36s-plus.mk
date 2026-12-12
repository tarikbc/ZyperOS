CHECKS += check-r36s-plus
#| the R36S Plus on the R36S's card: overlays/panel-plus.dtbo is dtc's build of its .dts and holds
#| the 720x720 ST7703's lines as its stock trees have them (mode, lanes, the 19 init commands with
#| their waits in hex), written out by hand in the check, with its size 72 x 72 mm, not the trees'
#| 153 x 85; the card carries it; the R36S's boot scripts, run for each kind of card, put
#| zyperos.handheld=ID on the kernel's line for a card's zy_handheld=ID whatever its panel, and for a
#| card that names none r36splus for zy_panel=plus alone, nothing for a clone board or a value left
#| in U-Boot's environment; r36splus is a handheld the R36S's image carries; and r36s-boot.txt has
#| a line for each handheld the image carries (zy_panel=plus, zy_handheld=r36h, zy_handheld=r46h) that names it on the
#| kernel's line once its # is off. Host Python and dtc, no device

# The R36S Plus's board files (plastron/scripts/r36s-plus-check.py)
check-r36s-plus:
	@python3 -I plastron/scripts/r36s-plus-check.py
