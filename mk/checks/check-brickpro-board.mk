CHECKS += check-brickpro-board
#| the TrimUI Brick Pro on the Brick's image: its device tree includes the Brick's and, compiled,
#| differs from it only in what TrimUI's own Brick Pro tree (firmware 1.1.1) has otherwise, written
#| out by hand in the check (its keys' and sticks' node is check-brick-pad's): the panel's timings
#| (57 MHz, 1184 x 800) and its backlight on PH11, twi3
#| on PE3/PE4 with its alias, the sticks' 5 V (PD11) as a regulator always on and so no
#| `led_power_gpio`, and 5000 mAh; kernel patch 0053's gh7003 table is the Brick Pro U-Boot's 167
#| commands and waits, found by 0xda-0xdc reading 70 03 0a after the Brick's six and not in the Smart
#| Pro's set, and the jd9168 table is that U-Boot's too; the kernel's build makes every tree of the
#| board, post-image.sh copies them and the card has `a/brickpro.dtb`. Host Python and dtc, no device

# The Brick Pro's board on the Brick's image (plastron/scripts/brickpro-board-check.py)
check-brickpro-board:
	@python3 -I plastron/scripts/brickpro-board-check.py
