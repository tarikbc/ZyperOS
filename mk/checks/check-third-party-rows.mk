CHECKS += check-third-party-rows
#@ handhelds
#| each handheld's package list (plastron's `board/<board>/third-party-packages.md`) has a row for every
#| package its defconfig turns on that any board's list names, before a release build refuses it; and
#| each image's `Licenses/plastron-packages.md` is that list, as its post-build script makes the folder

check-third-party-rows:
	@python3 tools/third-party-rows-check.py
