CHECKS += check-cpu-boost
#| CPU Boost on the GKD Pixel 2 (DESIGN.md 11.78): the device tree's PX30S table has 1416 and 1512
#| MHz at its plain 1.15 V as turbo-mode steps, so the top is 1296 MHz with boost off and 1512 with
#| it on, every step a rate BL31's SCMI clock sets and none over the table's own top voltage; the
#| RK3326 table a Pixel 2 with an RK3326 runs on is as it was; plastron's
#| `9-px2-cpufreq-boost-off.patch` works the top out of the table afresh, so boost goes off again;
#| and src/device/pixel2_cpuboost.h, on stand-in trees, offers it and writes boost and the ceiling
#| only on a PX30S whose kernel has the steps, never on an RK3326 or an older system. Host Python
#| and C, no device

# The device tree and the kernel patch (plastron/scripts/px2-cpu-boost-check.py),
# then the Pixel 2's CPU Boost hooks on stand-in files (tools/cpuboost-check.c).
check-cpu-boost:
	@python3 -I plastron/scripts/px2-cpu-boost-check.py
	@mkdir -p build-native && cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O1 -Isrc \
	  -o build-native/cpuboost-check tools/cpuboost-check.c && ./build-native/cpuboost-check
