CHECKS += check-brick-pad
#| the Brick's and the Brick Pro's keys and sticks (brick-pad, the Brick kernel's patch 0057): each
#| handheld's device tree gives its own pins and codes, the Brick's the same 19 as the driver had,
#| the Brick Pro's TrimUI's input daemon's 22 (firmware 1.1.1, written out by hand) with the Brick's
#| codes and L3, R3 and HOME on codes the Brick never sends; its sticks as that daemon reads them
#| (twi3 on PE3/PE4, 0x29 and 0x28, register 0xb0, 16 ms, inverted, full scale at 1450 and 2750, a
#| round dead middle of 0.1); and the driver built on the host from the patches with a stand-in
#| for the kernel, its probe on both trees, polls, stick frames, gains in sysfs, suspend and resume.
#| The Brick and the Smart Pro unchanged: the Brick's tree key for key against the driver's table
#| before (pin, code, order, pull-up); the driver before patch 0057 and the driver now, each run on
#| the Brick (trace.c), the same input device line for line (its EV_KEY bits, no EV_ABS, pins, no
#| I2C, a 10 ms poll, each pin low its one code) but the freezable workqueue; and Diatom's table,
#| every code the Brick and the Smart Pro send the same button as main's; each comparison shown to
#| fail on a changed row. Host Python, dtc and a C compiler, no device

# brick-pad's trees and the driver on the host (plastron/scripts/brick-pad-check.py)
check-brick-pad:
	@python3 -I plastron/scripts/brick-pad-check.py
