#!/bin/sh
# The Pixel 2's kernel config, plastron/buildroot/board/px2/linux.config
# (the R36S's too, with its fragment), is what plastron's
# scripts/kernel-config.sh makes from linux.config.rocknix and
# linux-px2.config, and never a hand edit: an option put in linux.config
# alone is gone the next time the script runs. Without a kernel or Docker:
#
# 1. linux.config's first lines are the script's, and name the sha256 of its
#    two sources and of the config below them; both must match, so a source
#    changed without `make kernel-config` in plastron/ fails, and so does an
#    edit of linux.config itself.
# 2. Every option linux-px2.config sets (its last word on each, as the
#    kernel's merge_config.sh takes it) holds in linux.config: one whose
#    dependencies are not met is dropped by olddefconfig, and the script only
#    says so in a note.
#
# `make -C plastron kernel-config-check` makes the file again in Docker and
# compares it whole (a kernel patch that changes a Kconfig default shows only
# there).
set -u
cd "$(dirname "$0")/.."
P=plastron/buildroot/board/px2
C=$P/linux.config
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() { if command -v sha256sum > /dev/null; then sha256sum; else shasum -a 256; fi | cut -c1-64; }

# 1. The script's header, and the two sums in it
stamp=$(sed -n '3s/^# sources \([0-9a-f]\{64\}\) config \([0-9a-f]\{64\}\)$/\1 \2/p' "$C")
if ! sed -n 1p "$C" | grep -q "^# Made by plastron's scripts/kernel-config.sh " || [ -z "$stamp" ]; then
	bad "$C does not start with kernel-config.sh's header and sums: it was not made by the script (make kernel-config in plastron/)"
else
	want_src=${stamp% *}
	want_cfg=${stamp#* }
	[ "$(cat $P/linux.config.rocknix $P/linux-px2.config | sha)" = "$want_src" ] &&
		ok "linux.config was made from linux.config.rocknix and linux-px2.config as they are" ||
		bad "linux.config.rocknix or linux-px2.config changed after linux.config was made: run make kernel-config in plastron/"
	[ "$(tail -n +4 "$C" | sha)" = "$want_cfg" ] &&
		ok "linux.config is the script's output, not edited by hand" ||
		bad "linux.config was edited after kernel-config.sh made it: change linux-px2.config and run make kernel-config in plastron/"
fi

# 2. Each of linux-px2.config's options, its last word, as linux.config has it
held=0
for symbol in $(sed -n -E 's/^(# )?(CONFIG_[A-Za-z0-9_]+)( is not set|=).*/\2/p' $P/linux-px2.config | sort -u); do
	want=$(sed -n -E "s/^# $symbol is not set\$/n/p; s/^$symbol=(.*)\$/\\1/p" $P/linux-px2.config | tail -n 1)
	got=$(sed -n "s/^$symbol=//p" "$C")
	[ -n "$got" ] || got=n
	if [ "$got" = "$want" ]; then
		held=$((held + 1))
	else
		bad "linux-px2.config asks $symbol=$want and linux.config has $symbol=$got (its dependencies, or a later line)"
	fi
done
[ "$held" -gt 0 ] && ok "$held options of linux-px2.config hold in linux.config"

# 3. The USB Wi-Fi adapters that rtl8xxxu drives only with an option or a
#    firmware file the stock setup leaves out: the RTL8188CUS's ids (0bda:8176
#    and the rest) are in rtl8xxxu's table only under RTL8XXXU_UNTESTED, and
#    the RTL8188GU (0bda:b711) loads rtlwifi/rtl8710bufw_*.bin, which
#    Buildroot's RTL_81XX option does not install: external.mk adds them, and
#    both defconfigs must turn that option on
[ "$(sed -n 's/^CONFIG_RTL8XXXU_UNTESTED=//p' "$C")" = y ] &&
	ok "linux.config builds rtl8xxxu's RTL8188CUS ids (RTL8XXXU_UNTESTED)" ||
	bad "$C lacks CONFIG_RTL8XXXU_UNTESTED=y: no driver claims 0bda:8176 (RTL8188CUS)"
for f in rtl8710bufw_SMIC rtl8710bufw_UMC; do
	grep -q "^LINUX_FIRMWARE_FILES += .*rtlwifi/$f\.bin" plastron/buildroot/external.mk &&
		ok "external.mk installs rtlwifi/$f.bin (RTL8188GU)" ||
		bad "external.mk does not add rtlwifi/$f.bin: an RTL8188GU (0bda:b711) finds no firmware"
done
for d in px2 r36s; do
	grep -qx 'BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y' plastron/buildroot/configs/${d}_defconfig &&
		ok "${d}_defconfig turns on LINUX_FIRMWARE_RTL_81XX, which external.mk's two files hang on" ||
		bad "${d}_defconfig lacks BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y: no RTL8188GU / RTL8188CUS firmware"
done

echo "kernel-config: $fails failed"
[ "$fails" = 0 ]
