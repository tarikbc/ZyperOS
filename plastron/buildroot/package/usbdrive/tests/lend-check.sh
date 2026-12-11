#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The states the second card is lent to the computer in, said twice: by
# usbdrive, which asks cardslot to hold the card in them (src/second.c's
# LEND, cardslot.h's CS_STATE_* words), and by ZyperOS, which draws Flash
# Drive's page for two drives in them (its src/usbdrive_screen.c,
# usb_drive_second's LEND, card2.h's CARD2_* states). The two lists must
# name the same states, or the page says two drives while one goes, or one
# while two go. Run from the repository's top (make check-usbdrive).
D=plastron/buildroot/package/usbdrive/src
fails=0

# The names in a "LEND[] = { ... };" line of FILE, with PREFIX off, one a line
list() {
	grep -E 'LEND\[\] = \{' "$1" | head -n 1 | grep -oE "$2[A-Z_]+" | sed "s/^$2//" | LC_ALL=C sort
}

US=$(list $D/second.c CS_STATE_)
THEM=$(list src/usbdrive_screen.c CARD2_)
if [ -z "$US" ]; then
	echo "  FAIL no LEND list of CS_STATE_* words in $D/second.c"
	fails=$((fails + 1))
fi
if [ -z "$THEM" ]; then
	echo "  FAIL no LEND list of CARD2_* states in src/usbdrive_screen.c"
	fails=$((fails + 1))
fi
if [ -n "$US" ] && [ "$US" != "$THEM" ]; then
	echo "  FAIL usbdrive lends the second card in: $(echo $US); ZyperOS draws two drives in: $(echo $THEM)"
	fails=$((fails + 1))
fi
# Each a word cardslot writes and a state the launcher reads
for w in $US; do
	grep -q "^#define CS_STATE_$w " plastron/buildroot/package/cardslot/src/cardslot.h ||
		{ echo "  FAIL CS_STATE_$w is not one of cardslot.h's words"; fails=$((fails + 1)); }
	grep -qE "^[[:space:]]*CARD2_$w," src/card2.h ||
		{ echo "  FAIL CARD2_$w is not one of card2.h's states"; fails=$((fails + 1)); }
done
if [ "$fails" -gt 0 ]; then
	echo "lend-check: $fails failed"
	exit 1
fi
echo "lend-check: usbdrive and ZyperOS lend the second card in the same states: $(echo $US | tr 'A-Z' 'a-z')"
