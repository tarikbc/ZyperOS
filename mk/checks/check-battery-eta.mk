CHECKS += check-battery-eta
#| the time left on the battery: the average use since the last charge, from how long the percents
#| take to fall, against a simulated gauge at several loads, across the clock's wrap, a change of
#| load, a power-off kept and one with a charge in between, a start mid-discharge (the gauge's one
#| current sample is not the time), a stall, the cable and a gauge that corrects itself; the gauge's
#| current averaged by time; and the corner's rounding
