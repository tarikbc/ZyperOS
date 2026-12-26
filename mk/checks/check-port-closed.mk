CHECKS += check-port-closed
#| back from a port that closed as it started, in the real launcher (tools/port-closed-check.py), desk
#| mode's dummy window as the R36S with launch.sh's record of the run and its part of the log: a
#| missing library says the port's name with Close and Report a Bug, which opens; no memory left says
#| it with Close alone; both leave the shelf on the port; and nothing is said at the next start, of a
#| port that was played, with no sure cause, whose runtime is not on the card, of PortMaster, nor
#| after MENU+START (builds the host launcher)

check-port-closed: native
	@python3 tools/port-closed-check.py
