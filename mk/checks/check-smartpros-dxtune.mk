CHECKS += check-smartpros-dxtune
#| the Smart Pro S's memory delays, checked on each unit at every start and tuned where they need it
#| (`tools/smartpros-dxtune-check.sh`): boot loader patch 0006's search built for this computer and run
#| on made-up memories (a healthy unit keeps every value; one at a window's edge goes to its middle; no
#| window, a narrow or unclear one, a slow unit, a clock that stands still or new values that fail leave
#| today's; 600 units at random), failing with any of its rules taken out; its own arm64 traffic on this
#| computer; no supply and no clock in it; the memory's calibration with an end (patch 0007); the
#| start's log lines; and the committed boot loader built with it

check-smartpros-dxtune:
	@sh tools/smartpros-dxtune-check.sh
