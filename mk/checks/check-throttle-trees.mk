CHECKS += check-throttle-trees
#| MENU > System > Slow Down At on the TrimUI handhelds against their device trees
#| (`tools/throttle-trees-check.py`, text only): each profile's slow-down trip is the one its
#| tree's cooling map hangs on, by its place and its degrees (63 C on the Brick and Brick Pro, 80 C
#| on the Smart Pro, trip 1 of cpu_thermal_zone, whose gpu_thermal_zone has no trips; the Smart Pro
#| S's three zones' 70 C trip 0, once its tree drops trip-point@0); the choices, from the lowest,
#| end at it, never over it, and start there; each one 20 C or more under the critical trip
