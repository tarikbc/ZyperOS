CHECKS += check-usblink
#| Charge Only by itself (usblink_charge): the link let go once a computer has configured the
#| gadget and never before, so a plug that stays half open and another handheld on the Link Cable keep it.
#| USB only charges until the player says otherwise: a computer is told of once per plug (where usbrole says, once it
#| configured the gadget), and a charger and another ZyperOS handheld that powers this one never, every
#| choice ends with its screen or its cable, and Developer Mode keeps the link; a port that is a host by default
#| (src/usbport.h) binds nothing for Developer Mode, and tells of nothing usbrole does not read, while nothing holds it,
#| File Transfer holds it (the request for usbrole written with the launcher's id) before it binds,
#| and its close lets the link go first and the hold after, Developer Mode or not; the next launcher's start drops
#| what a crash left (the hold, the link); a launcher's first look asks for a link it finds on, so one a
#| killed launcher left with no address gets it; the bus free with a root hub alone; and USB File
#| Transfer's watch (usblink_transfer_watch): a computer that comes onto the cable after the open, or whose session
#| comes back after the port was a host, has its link made fresh once if it did not take it in 3 s (a
#| Pixel 2 and a Mac on 1.1.1-rc.10 replayed: a fresh link at the open, the port a host, the computer back
#| with the link not configured), a link it took is left alone, one fresh link per plug and none in a loop
#| where the fresh link makes the computer go and come back (the R36S), none where the controller cannot
#| tell (the Brick), and with Developer Mode's look behind the shelf still one; Flash Drive hands the hold
#| on to the launcher's parent, once, the link off first, and File Transfer asks Web Portal or Flash
#| Drive only there, over the cable, once a computer has the link and before anyone came in; MENU's
#| File Transfer row on a free host-by-default port is Wi-Fi's while Wi-Fi has a network (built-in Wi-Fi
#| beside the port, the R36 Ultra's RK915), the cable's with none or while File Transfer holds the port;
#| and a host on demand whose computer only its gadget controller tells (a Y3506 board's) is taken the same
#| way, by that row and by Player 2's page, which offers the cable on it while nothing is plugged in
