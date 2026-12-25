CHECKS += check-heat
#| "Getting hot": the 85 C trip, two readings in a row, the hysteresis under 80 C, five quiet
#| minutes, the poll's clock; MENU > System > Slow Down At's choices (`src/throttle.h`:
#| 85, 90 and 95 C on a tree at 85 C, the handheld's default until one is saved, the steps
#| round; on the TrimUI handhelds 58 and 63 C on the Brick, 70 to 80 C on the Smart Pro, from the
#| lowest with the tree's own the last and never over it, Right higher everywhere, a saved number
#| no choice has the tree's own), and the warning said at the trip it moves to, again only after the chip cooled 5 C under it
