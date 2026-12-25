#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The tests of zyper-meshnet's own parts (meshnet/Cargo.toml says which).
cd "$(dirname "$0")" || exit 1
exec cargo test --quiet --target-dir "${MESHNET_TARGET:-../build-native/meshnet}" "$@"
