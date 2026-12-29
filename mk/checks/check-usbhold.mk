CHECKS += check-usbhold
#| a port that is a USB host by default (src/usbport.h, the R36S's): a host at boot, its 5 V on, a computer usbrole
#| reads on it told of once a plug, nothing moved for it; File Transfer's hold makes usbrole turn its 5 V off, then the device role, and only then is the link bound;
#| its close unbinds, then lets go, and the port is a host, its 5 V on, once the computer's session is gone; a crash
#| comes back to host (at once, or at the next launcher's start with a computer on); a usbrole restart keeps a
#| living launcher's hold; Flash Drive's hand-over keeps the port a device from the launcher through usbdrive
#| (launch.sh's id, then usbdrive's own), then a host and its 5 V on once usbdrive unbinds and lets go; usbrole and the launcher read a Y3506's word for its port the same, today's and 1.1.2's (a card's `boot.scr` is never updated); the R36S's tree gives the controller its 5 V (vcc_host, the OTG port's own switch on GPIO0_B7, not always on, PWM0 off its pin) to turn off
