CHECKS += check-rtl8188eu-link
#| a handheld with an RTL8188EU adapter (the TL-WN725N v2/v3) joins the next network after the last
#| one went away with no goodbye: a match whose host was switched off, a router that restarted. The
#| driver looked for it again, gave up, and told cfg80211 of a failed connect where a link had ended;
#| from then on each connect got "already connected" until the adapter was taken out. plastron's
#| `make rtl8188eu-link-check`: the driver's own functions with the package's patches on them
#| (`board/zyperos/patches/rtl8188eu`), run against Linux 7.1.2's own of cfg80211: a lost network, one
#| that is back in time, one that refuses, a disconnect in the middle, a plain failed connect; and a
#| move between two access points of one home network, which ended in "pre-shared key may be
#| incorrect": one connect with no end told in the middle of it, and the new network's keys go in.
#| Host cc, no adapter

# The RTL8188EU's link as cfg80211 knows it (plastron/buildroot/board/zyperos/rtl8188eu-link-check.c)
check-rtl8188eu-link:
	@$(MAKE) --no-print-directory -C plastron rtl8188eu-link-check
