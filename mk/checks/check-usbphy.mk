CHECKS += check-usbphy
#| a GKD Pixel 2 started with a computer on the cable (`tools/usbphy-check.sh`): its USB PHY
#| driver's own state machine and charger detection, out of the kernel patch that holds both whole,
#| over a port that the check plays. No answer powers the PHY off while the cable has power, also
#| not "wall charger" read on the lines of a link in use, which cut the link until a replug; a wall
#| charger's PHY goes off with its cable, a host cable and a cable put in later work as before, and
#| each answer is one line in the kernel's log. The driver without the patch must fail, and what the
#| extcon says, which sets the RK817's input limit, is the same in both, at the same moments. The
#| patch has as many lines below its change as above it: GNU patch, which a kernel build uses,
#| refuses it otherwise

check-usbphy:
	@sh tools/usbphy-check.sh
