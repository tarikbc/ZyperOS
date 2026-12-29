CHECKS += check-usbrole
#| when the Pixel 2's USB port may be a host (plastron's usbrole, src/rule.c): the nine plugs of a
#| Mac traced on 2026-11-10 never host unanswered; a DAC only on USB Accessory for its own plug;
#| the quick swap (a Mac's cable out, an adapter in a second later) and a plug made during a game
#| asked about and powered on the answer; Automatic after its 2 s settle, a computer on the bus
#| ending it, and the Mac whose port drops and comes back after each feed (2026-11-10, Automatic)
#| fed at most once, its next plugs asked about until the port rests empty 3 s; never with power
#| in, a charger detection or a failed reading; and a port that is a host for good
#| (ROLE=host, the R36S's): a host at boot, a device only while the launcher's hold lives
#| (/run/usbrole/device) or a computer's session is left after it, a host again when the launcher
#| that held it is gone (a crash or restart), and no host for a Y3506's board, whichever word
#| for its port the card's `boot.scr` has (`ur_cmdline_y3506`); the DWC2's registers and VUSB in words; and a
#| handheld fed by another one's port (`ur_fed_*`): its gadget bound at each power-in from a
#| data port (SDP or CDP) and never at a charger's, its input capped once a cable when the other
#| end's kernel sets `UR_FED_CONFIG` and never for a computer's configuration, `fed=` for the
#| launcher (`ur_fed_word`) never "computer" over the Link Cable and "computer" for a computer only
#| once it configured the gadget, the Pixel 2's `FED_GADGET` S40usbgadget's gadget and its cap the
#| stock 450 mA, the R36S's defaults naming neither; the aliases it loads a driver for, a USB
#| device's and an SDIO card's (an R36S clone's RK915 Wi-Fi), nothing else; and the A133's port,
#| whose role is Allwinner's otg manager's and whose other end the AXP2202's Type-C logic tells
#| (`ur_otg_*`): a sink on CC asked about and powered on the answer or after Automatic's settle, a
#| source on CC (power coming, before its 5 V), power in or a failed reading never a host, the Smart
#| Pro's Type-C logic off never a plug, `otg_role` written only to change the role and never a device
#| over the manager's own start, and the Brick's defaults (its root the Smart Pro's too) the AXP2202's
#| USB supply and its Type-C state with no role for good. And the gadget's link where the board names
#| it (`LINK_GADGET`, `src/link.c`, `src/linkio.c`), usbrole its one writer of the gadget's UDC and of
#| `soft_connect`, replayed on a tree and a clock of its own: a computer's plug held for the player's
#| answer, a charger let go after `UL_PROBE_MS`, the pull let go, Developer Mode's replug held with
#| nobody asking, usbdrive's off and on, a request for a plug that has ended answered failed and
#| never run, the last word winning while a write runs, one write at a time, a failed write never
#| tried again on its own and a hung one said late; the port a host (`ul_host`): the plug in hand
#| ended, the gadget let go, the port's own power no plug and a request for a plug failed until it
#| is a device again; the state line, the request file read once and deleted, one from before the
#| start answered and not run, and every request taken however it falls against a look (renamed
#| aside first: 3000 back to back from a thread, each answered); and a computer on a port that is a host
#| (`src/contact.c`, the R36S's), on a stand-in of the RK3326's PHY and the cable's far end: a computer, a
#| wall charger and open lines told apart, a plug that bounces left for the next look, no look with a
#| device on the port, the registers at rest after each look and after one killed at any of its writes,
#| the port's 5 V off only for sustained current into a full battery with both charger inputs offline,
#| no power cut for a phone or a sleeping handheld, power restored on unplug or below the recharge
#| threshold, a new cutoff after immediate reconnection, one number for one plug (over
#| usbrole's own restart too), and the boards whose port is left alone
