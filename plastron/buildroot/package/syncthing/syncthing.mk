################################################################################
#
# syncthing: the engine under ZyperOS's Sync (src/syncd.h)
#
################################################################################

SYNCTHING_VERSION = 2.2.0
# The source release, which carries vendor/: Buildroot's Go vendoring leaves
# a tarball with vendor/ as it is, so nothing is fetched at build time
SYNCTHING_SITE = https://github.com/syncthing/syncthing/releases/download/v$(SYNCTHING_VERSION)
SYNCTHING_SOURCE = syncthing-source-v$(SYNCTHING_VERSION).tar.gz
SYNCTHING_LICENSE = MPL-2.0
SYNCTHING_LICENSE_FILES = LICENSE
SYNCTHING_GOMOD = github.com/syncthing/syncthing
SYNCTHING_BUILD_TARGETS = cmd/syncthing

# Upstream's Linux tags (.github/workflows/build-syncthing.yaml, TAGS_LINUX)
# and noupgrade, as its own packages are built: the card's system brings a
# new Syncthing, never Syncthing itself. With cgo (the Buildroot toolchain's),
# so its database is mattn/go-sqlite3, as in upstream's Linux builds.
SYNCTHING_TAGS = noupgrade sqlite_omit_load_extension sqlite_dbstat netgo osusergo

# build.go's ldflags, the version and a fixed stamp (the release's date,
# 2026-12-08 10:17:33 UTC), so the binary is the same at every build
SYNCTHING_LDFLAGS = -w -buildid= \
	-X github.com/syncthing/syncthing/lib/build.Version=v$(SYNCTHING_VERSION) \
	-X github.com/syncthing/syncthing/lib/build.Stamp=1796725053 \
	-X github.com/syncthing/syncthing/lib/build.User=zyperos \
	-X github.com/syncthing/syncthing/lib/build.Host=plastron \
	-X github.com/syncthing/syncthing/lib/build.Tags=noupgrade,sqlite_omit_load_extension,sqlite_dbstat,netgo,osusergo

$(eval $(golang-package))
