CHECKS += check-usbfed
#| a GKD Pixel 2 fed by another ZyperOS handheld's port (the Link Cable) takes the stock
#| 450 mA, a computer's port keeps its 1.5 A: S40usbgadget's configuration 2, "Fed by a handheld",
#| the same NCM function at 450 mA after configuration 1 (a computer's), usbrole's
#| `UR_FED_CONFIG` and the Pixel 2's `FED_INPUT_UA` matching it; the kernel's gadget
#| "configuration" set before the state that wakes usbrole, and the other end's kernel setting it
#| at the first SET_CONFIGURATION (zyperos-fed's `choose_configuration`, built into the Pixel 2's
#| and the R36S's kernels, and the same pick first in the Brick's 4.9 `usb_choose_configuration`,
#| each pick out of its patch run), with no switch from userspace after; the RK817's `input_current_limit` written as a cap for the
#| cable in, let go at plug-in and plug-out, refused with none, and `rk817_ilim_pick` out of its
#| patch run for every port and cap; and bound is not answered: usbrole only binds (no usb0, no
#| address, no DHCP), S40usbgadget configures usb0 only with its Developer Mode bind, `src/gadget.c`'s
#| `gadget_ours` (run on fake controller files) is the launcher's own request alone, and pixel2.c
#| brings usb0 up only on it (File Transfer, Developer (SSH), the Link Cable's host end) or after
#| the Link Cable's join with it or Developer Mode's boot bind (S40usbgadget's mark) behind it, and
#| when the link is let go takes usb0 down, its own address off and the cable's udhcpd stopped,
#| S40usbgadget giving usb0 the unit's own MACs from the boot helper before any bind; and
#| Computer Connected not for a handheld: usbrole's `fed=` written at each change of the UDC's
#| state, in the launcher's words, and the launcher waiting for it and taking "handheld" as answered;
#| and USB Drive offering the drive alone: usbdrive sets the other configurations (the Pixel 2's
#| c.2) aside before the drive goes in c.1 and makes them again after (a Mac set c.2 beside it)

check-usbfed:
	@sh tools/usbfed-check.sh
