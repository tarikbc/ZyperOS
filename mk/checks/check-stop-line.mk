CHECKS += check-stop-line
#| the stop of plastron's `zyperos.init` with a Diatom that does not end when asked: after its 2 s
#| and no longer, one line in the log Diatom writes on the card says so, with where each of its
#| threads waits; no line for one that ends in time or in the last moment, or whose output is no
#| file on the card; nothing killed by force, and the start's marker and shutdown.txt as before
check-stop-line:
	@sh tools/stop-line-check.sh
