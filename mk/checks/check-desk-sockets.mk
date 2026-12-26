CHECKS += check-desk-sockets
#@ handhelds
#| tools/desk's sockets from a checkout deeper than a Unix socket's path holds (104 bytes on macOS, with
#| the launcher's ".new"): each handheld's control socket, the launcher's command channel and Diatom's,
#| bound for real, in the temporary folder under a name of the checkout's own; in build-native/desk from a
#| short one; a temporary folder too deep stops it with the reason; the old place refused, or it proves
#| nothing

check-desk-sockets:
	@python3 tools/desk-sockets-check.py
