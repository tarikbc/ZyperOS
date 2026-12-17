CHECKS += check-r36s-cpu-steps
#| the R36S family's CPU steps against their own stock trees: the genuine tree runs 1008, 1296 and
#| 1512 MHz, 1512 at 1.35 V as the R36S's stock tree and dArkOSRE's genuine boards' trees have it
#| (rockchip,max-volt 1.35 V), with rk3326.dtsi's 1416 MHz turbo step out; the Y3506 tree and the
#| clone tree stay at 1296, their boards' stock tops; no turbo step under a plain one; vdd_arm reaches
#| each top voltage; no overlay touches a CPU table; Diatom's hold and full power take
#| cpuinfo_max_freq. The image build (post-image.sh) checks the trees it made, their cooling map
#| too. Host Python, no device

# The R36S trees' CPU tables (plastron/scripts/r36s-cpu-steps-check.py)
check-r36s-cpu-steps:
	@python3 -I plastron/scripts/r36s-cpu-steps-check.py
