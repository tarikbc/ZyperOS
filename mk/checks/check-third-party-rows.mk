CHECKS += check-third-party-rows
#@ handhelds
#| each handheld's package list (plastron's `board/<board>/third-party-packages.md`) has a row for every
#| package its config turns on that any board's list names or that is plastron's own, before a release build
#| refuses it, and its rows stand in the order a release writes them (by name, each once); and no defconfig
#| turns on a package that waits for another one of plastron's own it has not

check-third-party-rows:
	@python3 tools/third-party-rows-check.py
