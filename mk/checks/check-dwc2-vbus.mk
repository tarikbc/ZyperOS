CHECKS += check-dwc2-vbus
#| the RK3326 handhelds' USB port as it turns from a host into a device while its root hub wakes
#| (`tools/dwc2-vbus-check.sh`): the driver's own two functions that turn the port's 5 V on and off,
#| out of the kernel patch that holds both whole, in two orders the check forces: the role changed
#| between the resume's look at the mode and its turn on, and while the regulator is on its way on.
#| The 5 V are off in a device after both, on again in a host, and as before on a port with no role
#| switch. The driver without the patch must fail at those two orders and nowhere else

check-dwc2-vbus:
	@sh tools/dwc2-vbus-check.sh
