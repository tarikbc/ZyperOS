CHECKS += check-portstate
#| a port's save states from outside the port (`tools/portstate.c`): the image carries it in
#| `/usr/lib/zyperos` where the device runs ports (`mk/cross.mk`, plastron's `package/zyperos`); on
#| Linux it and its check's two sides (`tools/portstate-check.c`) build with every warning an error,
#| it ends with its script's exit status, and as root (`sudo -n` where it may), in a process number
#| space of its own, its socket says `no notlisted` to `can` and `save` for a script on no list and
#| leaves no state, reads the two numbers a `save` may carry after a tab and says `no failed` to ones that are
#| none, `none` to `why`, `no gl` to `can` for a listed port with gl32's server in its tree, `back` to `goon` with nothing let go, `no failed` to an unknown
#| word, and TERM ends the script with it (it says what it skipped on a Mac or without the right; the
#| saves and loads themselves run in the Simulator VM)

check-portstate:
	@sh tools/portstate-check.sh
