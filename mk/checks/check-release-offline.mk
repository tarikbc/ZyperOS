CHECKS += check-release-offline
#@ handhelds
#| a build that publishes nothing needs no network for its own checks (`tools/release.sh`): in a
#| repository whose origin is a folder that is not there, a kit and a release that are only built
#| come past them, and `--publish` stops before the build
check-release-offline:
	@sh tools/release-offline-check.sh
