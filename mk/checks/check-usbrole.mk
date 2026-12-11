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
#| that held it is gone (a crash or restart); the DWC2's registers and VUSB in words; and a
#| handheld fed by another one's port (`ur_fed_*`): its gadget bound at each power-in from a
#| data port (SDP or CDP) and never at a charger's, its input capped once a cable when the other
#| end's kernel sets `UR_FED_CONFIG` and never for a computer's configuration, `fed=` for the
#| launcher (`ur_fed_word`) never "computer" over the Link Cable and "computer" for a computer only
#| once it configured the gadget, the Pixel 2's `FED_GADGET` S40usbgadget's gadget and its cap the
#| stock 450 mA, the R36S's defaults naming neither; and the A133's port, whose role is Allwinner's
#| otg manager's and whose other end the AXP2202's Type-C logic tells (`ur_otg_*`): a sink on CC
#| asked about and powered on the answer or after Automatic's settle, a source on CC (power coming,
#| before its 5 V), power in or a failed reading never a host, the Smart Pro's Type-C logic off
#| never a plug, `otg_role` written only to change the role and never a device over the manager's
#| own start, and the Brick's defaults (its root the Smart Pro's too) the AXP2202's USB supply and
#| its Type-C state
