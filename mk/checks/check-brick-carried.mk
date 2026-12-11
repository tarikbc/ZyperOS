CHECKS += check-brick-carried
#| a handheld the Brick's card names: the Brick's boot scripts (`boot-prelude.cmd`, `boot-slot.cmd`),
#| run for each kind of card (`plastron/scripts/ubootsh.py`), boot `brick.dtb` with the kernel's line
#| as before on a card with no `brick-boot.txt`; for its `zy_handheld=ID` they boot `ID.dtb` from the
#| starting slot and add `zyperos.handheld=ID` last, nothing else; a slot with no `ID.dtb` boots
#| `brick.dtb` and names none; no other line of the file is taken, nor a value left in U-Boot's
#| environment; the Smart Pro's do the same with `smartpro.dtb`; the release's system pack takes every
#| device tree of the image and zyperos-update puts every `boot/` file into the slot. Host Python, no
#| device

# The Brick's card line for a carried handheld (plastron/scripts/brick-carried-check.py)
check-brick-carried:
	@python3 -I plastron/scripts/brick-carried-check.py
