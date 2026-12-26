#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-kept-kernel: a kept output never keeps a kernel whose source
# changed (plastron/scripts/build.sh, plastron_fresh_kernel).
#
# plastron's build.sh itself, on a copy of its scripts and buildroot/ with
# /src and /work moved into a folder here. make is a stand-in for
# Buildroot's: a defconfig becomes the .config as it is, printvars is
# answered by the real make over that .config and plastron's own
# external.mk, and the rest is written down. flock, which a Mac lacks, does
# nothing. Two parts of build.sh that are not the kernel's are left out for
# time: the local packages' sums, and the 32-bit libraries' own build.
set -u
cd "$(dirname "$0")/.." || exit 1
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
S=$T/src
BR=$T/work/buildroot-$(sed -n 's/^BUILDROOT_VERSION=//p' plastron/scripts/build.sh)
mkdir -p "$S" "$T/bin" "$BR/support/kconfig" "$BR/package/rtl8188eu"
cp -R plastron/scripts "$S/scripts"
cp -R plastron/buildroot "$S/buildroot"
for f in build.sh flavor.sh lock.sh; do
	sed "s#/src/#$S/#g; s#/work#$T/work#g" "plastron/scripts/$f" > "$S/scripts/$f"
done
sed '/^plastron_fresh_locals "\$OUTPUT"$/d' "$S/scripts/build.sh" > "$T/build" && cp "$T/build" "$S/scripts/build.sh"
for f in "$S"/buildroot/board/*/*.flavor; do
	sed "s#^OUTPUT=/work/#OUTPUT=$T/work/#" "$f" > "$T/flavor" && cp "$T/flavor" "$f"
done
# Buildroot's own driver package, as its .mk says what it is
echo '$(eval $(kernel-module))' > "$BR/package/rtl8188eu/rtl8188eu.mk"
# merge_config.sh -m -O OUT BASE FRAGMENT...
cat > "$BR/support/kconfig/merge_config.sh" << 'END'
#!/bin/sh
out=$3
shift 3
cat "$@" | grep -v '^BR2_PACKAGE_LIB32=y' > "$out/.config.new" && mv "$out/.config.new" "$out/.config"
END
cat > "$T/vars.mk" << 'END'
qstrip = $(strip $(subst ",,$(1)))
include $(O)/.config
include $(BR2_EXTERNAL_PX2_PATH)/external.mk
q = $(subst ','\'',$(1))
.PHONY: printvars hooks
printvars:
	@:$(foreach v,$(VARS),$(info $(v)='$(call q,$($(v)))'))
hooks:
	@:$(foreach h,$(LINUX_PRE_BUILD_HOOKS),$(info $($(h))))
END
cat > "$T/bin/make" << END
#!/bin/sh
dir=\$2 out= vars= last=
for a in "\$@"; do
	last=\$a
	case \$a in O=*) out=\${a#O=} ;; VARS=*) vars=\$a ;; esac
done
case " \$* " in
*" printvars "*)
	exec env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL "$(command -v make)" -s --no-print-directory \\
		-f "$T/vars.mk" BR2_EXTERNAL_PX2_PATH="$S/buildroot" O="\$dir" "\$vars" printvars ;;
*"_defconfig "*) mkdir -p "\$out" && cp "$S/buildroot/configs/\$last" "\$out/.config" ;;
*" olddefconfig "*) ;;
*) echo "\$*" >> "$T/made" ;;
esac
END
printf '#!/bin/sh\nexit 0\n' > "$T/bin/flock"
chmod +x "$T/bin/make" "$T/bin/flock" "$BR/support/kconfig/merge_config.sh"
PLASTRON_BOARDS=$S/buildroot/board
. plastron/scripts/flavor.sh

# image: build.sh for the flavor; $again: what of the kernel it built again
image() {
	rm -f "$T/made"
	again=
	PATH=$T/bin:$PATH FLAVOR=$fl PLASTRON_DEV=$dev sh "$S/scripts/build.sh" > "$T/said" 2>&1 ||
		{ again="(stopped: $(tail -3 "$T/said"))"; return; }
	again=$(sed -n 's/.*directory \(linux-dirclean.*\)/\1/p' "$T/made" | sed 's/-dirclean//g')
}
rebuilt() {
	image
	if [ "$again" = "$want" ] && grep -q "^plastron: the kernel.*: building it again ($want)\$" "$T/said"; then
		ok "$n: built again ($want): $1"
	else
		bad "$n: $1: built again '$again', not '$want'"
	fi
}
left() {
	image
	if [ -z "$again" ]; then ok "$n: left as it is: $1"; else bad "$n: $1: built again $again"; fi
}
changed() { # FILE: a line more in it, then it and the record as they were
	cp "$1" "$T/kept"
	cp "$out/.plastron-src/kernel" "$T/record"
	echo "# changed" >> "$1"
	rebuilt "${1#"$S"/} changed"
	cp "$T/kept" "$1"
	cp "$T/record" "$out/.plastron-src/kernel"
}

seen=0
hook=$S/buildroot/external.mk
for flavor in "$PLASTRON_BOARDS"/*/*.flavor; do
	fl=$(basename "$flavor" .flavor)
	n=$fl
	dev=
	out=$(flavor_get "$flavor" OUTPUT)
	grep -qx 'BR2_LINUX_KERNEL=y' "$S/buildroot/configs/$(flavor_get "$flavor" DEFCONFIG)" || continue
	seen=$((seen + 1))
	image
	[ -f "$out/.config" ] || { bad "$n: $again"; continue; }
	want=linux
	for p in aic8800 px2sim rk915 rtl8188eu; do
		grep -qx "BR2_PACKAGE_$(echo $p | tr a-z A-Z)=y" "$out/.config" && want="$want $p"
	done
	# As a build leaves it
	mkdir -p "$out/build/linux-7"
	left "nothing changed"

	# Every file of this tree that the config or a hook names is in the sum
	eval "$(PATH=$T/bin:$PATH make -C "$out" printvars VARS="BR2_LINUX_KERNEL_PATCH BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES LINUX_PLASTRON_INPUTS")"
	named=$(printf '%s ' "$BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE" "$BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES" | tr -d '"')
	lists=$(sed -n 's#^CONFIG_[A-Z0-9_]*="/src/\(.*\)"$#'"$S"'/\1#p' $named)
	hooks=$(env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL make -s --no-print-directory -f "$T/vars.mk" O="$out" \
		BR2_EXTERNAL_PX2_PATH="$S/buildroot" hooks |
		tr ' \t' '\n\n' | grep "^$S/" | sed 's#/\*[^/]*$##' | sort -u)
	for p in $lists $hooks; do
		found=
		for i in $LINUX_PLASTRON_INPUTS; do case $p in "$i" | "$i"/*) found=1 ;; esac; done
		[ -n "$found" ] || bad "$n: the kernel's build takes ${p#"$S"/}, and LINUX_PLASTRON_INPUTS lacks it"
	done

	# One file of each folder changed, and each file named on its own
	for p in $(printf '%s' "$BR2_LINUX_KERNEL_PATCH" | tr -d '"') $named $lists $hooks; do
		[ -d "$p" ] && p=$(find "$p" -type f | LC_ALL=C sort | tail -1)
		changed "$p"
	done
	if [ -n "$hooks" ]; then
		cp "$hook" "$T/hook"
		cp "$out/.plastron-src/kernel" "$T/record"
		sed 's#^	cp \$(BR2_EXTERNAL_PX2_PATH)/board/#	cp -p $(BR2_EXTERNAL_PX2_PATH)/board/#' "$T/hook" > "$hook"
		rebuilt "a hook's line changed"
		cp "$T/hook" "$hook"
		cp "$T/record" "$out/.plastron-src/kernel"
	fi
	find "$S/buildroot/board" -type f -exec touch -t 203001010000 {} +
	left "every file is as it was, its time is not"
	rm "$out/.plastron-src/kernel"
	rebuilt "no record of its source"
	dev=1
	image
	left "a development build, nothing changed"
	set -- $named
	changed "$1"
done
[ $seen -gt 0 ] || bad "no flavor's kernel is Buildroot's"

[ $fails = 0 ] || { echo "kept-kernel: $fails failed" >&2; exit 1; }
echo "kept-kernel: ok ($seen systems)"
