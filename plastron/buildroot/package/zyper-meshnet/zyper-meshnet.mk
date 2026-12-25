################################################################################
#
# zyper-meshnet: Private Network's Meshnet program (meshnet/README.md)
#
################################################################################

# libtelio's version. The program is a crate of its own (meshnet/program) and
# its lock file, with libtelio and every crate it needs at one version each, is
# what is vendored: a change there needs a new hash here.
ZYPER_MESHNET_VERSION = 6.2.6
ZYPER_MESHNET_SITE = $(call github,NordSecurity,libtelio,v$(ZYPER_MESHNET_VERSION))
ZYPER_MESHNET_LICENSE = GPL-3.0-only
ZYPER_MESHNET_LICENSE_FILES = LICENSE
ZYPER_MESHNET_SUBDIR = meshnet/program
# llt-proto, one of libtelio's crates, builds from a file two folders above its
# own, and what is vendored of a crate is its own folder only. At the commit
# meshnet/program/Cargo.lock names.
ZYPER_MESHNET_LLT_PROTO = 4a9e79beebee837a7873636a164c88cf0971a4df
ZYPER_MESHNET_EXTRA_DOWNLOADS = https://raw.githubusercontent.com/NordSecurity/llt-proto/$(ZYPER_MESHNET_LLT_PROTO)/ens/ens.proto
# protoc, for the messages Meshnet's devices send each other (telio-proto)
ZYPER_MESHNET_DEPENDENCIES = host-protobuf

ZYPER_MESHNET_SRC = /zyperos/meshnet
ZYPER_MESHNET_RS = $(addprefix $(ZYPER_MESHNET_SRC)/,main.rs proto.rs run.rs session.rs store.rs api.rs tunnel.rs)
ZYPER_MESHNET_CARGO = $(addprefix $(ZYPER_MESHNET_SRC)/program/,Cargo.toml Cargo.lock)
# What of this repository it is built from (plastron/scripts/build.sh)
ZYPER_MESHNET_PLASTRON_INPUTS = $(ZYPER_MESHNET_RS) $(ZYPER_MESHNET_CARGO)
define ZYPER_MESHNET_ADD_PROGRAM
	mkdir -p $(@D)/$(ZYPER_MESHNET_SUBDIR)
	cp $(ZYPER_MESHNET_RS) $(@D)/meshnet/
	$(INSTALL) -D -m 0644 $(ZYPER_MESHNET_DL_DIR)/ens.proto $(@D)/ens/ens.proto
	cp $(ZYPER_MESHNET_CARGO) $(@D)/$(ZYPER_MESHNET_SUBDIR)/
endef
ZYPER_MESHNET_POST_PATCH_HOOKS += ZYPER_MESHNET_ADD_PROGRAM

# libtelio's build.rs wants a list of secrets to look for in the source, or this
ZYPER_MESHNET_CARGO_ENV = BYPASS_LLT_SECRETS=1

define ZYPER_MESHNET_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/$(ZYPER_MESHNET_SUBDIR)/target/$(RUSTC_TARGET_NAME)/release/zyper-meshnet \
		$(TARGET_DIR)/usr/bin/zyper-meshnet
endef

$(eval $(cargo-package))

# The sources are vendored before the program is beside them, so from its own
# place: after the line above, which names the one in the subdirectory
ZYPER_MESHNET_DOWNLOAD_POST_PROCESS_OPTS += -m$(ZYPER_MESHNET_SRC)/program/Cargo.toml
