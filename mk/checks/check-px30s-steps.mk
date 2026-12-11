CHECKS += check-px30s-steps
#| the GKD Pixel 2's CPU steps in its device tree: the PX30S table has 1416 and 1512 MHz at its own
#| 1.15 V as plain steps (no turbo-mode), as GKD's tree has them; no step asks for more than the
#| table's top voltage or for a rate BL31's SCMI clock does not set; the RK3326 table a Pixel 2
#| with an RK3326 runs on is unchanged. Host Python only, no device

# The device tree's CPU tables (plastron/scripts/px2-cpu-steps-check.py).
check-px30s-steps:
	@python3 -I plastron/scripts/px2-cpu-steps-check.py
