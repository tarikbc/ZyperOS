# SPDX-License-Identifier: GPL-3.0-only
# The config a handheld's kernel is built from, found from its plastron
# flavor (plastron/buildroot/board/<board>/*.flavor with its DEVICE) as
# plastron's scripts find it, for the checks that read a kernel option of
# every handheld (check-sysrq, check-linkcut, check-portkernel,
# check-udc-pullup), and the image each handheld runs (check-portlibs): its
# own, or the one config/handhelds says carries it (a line "id image").
# Sourced from the repository's top, after plastron/scripts/flavor.sh with
# PLASTRON_BOARDS=plastron/buildroot/board.
#
# - SOC=a133: <board>_defconfig as the A133's kernel patches leave it, the
#   Brick's and then the board's own (scripts/build-brick-kernel.sh applies
#   them in this order);
# - SOC=a523: the board's own linux/<board>_defconfig, the whole config
#   scripts/build-smartpros-kernel.sh builds the A523's kernel from;
# - else Buildroot's kernel: the custom config file its defconfig and
#   fragments name, with the kernel fragments they name merged over it.
#
# A handheld none of that finds a config for fails the check that asks,
# saying why: never a handheld left out because its kernel is read another
# way.

KB=plastron/buildroot

# kernel_a133 BOARD DIR [LEAVE]: <BOARD>_defconfig as the A133's kernel
# patches leave it, made in DIR: the Brick's, then the board's own, the
# series as it was before the patch whose file name starts with LEAVE (that
# one and each after it in its folder left out: a later patch has the
# earlier one's lines for context). Prints its path.
kernel_a133() {
	_k_dirs=$KB/board/brick/linux/patches
	[ "$1" = brick ] || _k_dirs="$_k_dirs $KB/board/$1/linux/patches"
	mkdir -p "$2"
	for _k_d in $_k_dirs; do
		_k_stop=
		for _k_p in "$PWD/$_k_d/"*.patch; do
			[ -f "$_k_p" ] || continue
			case ${_k_p##*/} in "${3:-/}"*) _k_stop=1 ;; esac
			[ -z "$_k_stop" ] || continue
			(cd "$2" && git apply --include='arch/arm64/configs/*' "$_k_p") || return 1
		done
	done
	[ -f "$2/arch/arm64/configs/$1_defconfig" ] || return 1
	echo "$2/arch/arm64/configs/$1_defconfig"
}

# kernel_buildroot DEFCONFIG [FRAGMENT...]: the kernel config files the
# system's Buildroot config names, its custom config file and then its kernel
# fragments, as paths here, one a line
kernel_buildroot() {
	_k_files=$KB/configs/$1
	shift
	for _k_f in "$@"; do _k_files="$_k_files $KB/board/$_k_f"; done
	for _k_f in $_k_files; do [ -f "$_k_f" ] || return 1; done
	# shellcheck disable=SC2086
	[ "$(cat $_k_files | grep -E '^(BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG=|# BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG is not set)' |
		tail -n 1)" = BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG=y ] || return 1
	# shellcheck disable=SC2086
	_k_cfg=$(cat $_k_files | sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE="\(.*\)"$/\1/p' | tail -n 1)
	# shellcheck disable=SC2086
	_k_frags=$(cat $_k_files | sed -n 's/^BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="\(.*\)"$/\1/p' | tail -n 1)
	[ -n "$_k_cfg" ] || return 1
	for _k_f in $_k_cfg $_k_frags; do
		# shellcheck disable=SC2016 # Buildroot's own $(...), written as it is
		_k_f=$(printf '%s\n' "$_k_f" | sed 's#^$(BR2_EXTERNAL_PX2_PATH)#'"$KB"'#')
		[ -f "$_k_f" ] || return 1
		echo "$_k_f"
	done
}

# kernel_configs DEVICE DIR: the config files DEVICE's kernel is built from,
# its image's (handheld_image: a handheld another's image carries runs that
# image's kernel), in their order, in KCFG (one a line; the last word on an
# option wins), and what they are in KWHAT; or a non-zero return with why in
# KWHY. DIR is a scratch folder of the caller's, for the A133's patched
# defconfig.
kernel_configs() {
	KCFG= KWHAT= KWHY=
	_k_img=$(handheld_image "$1")
	_k_img=${_k_img:-$1}
	_k_fl=$(flavor_of_device "$_k_img")
	_k_n=$(printf '%s\n' "$_k_fl" | grep -c .)
	if [ "$_k_n" != 1 ]; then
		KWHY="$_k_n of plastron's flavors say DEVICE=$_k_img (plastron/buildroot/board/*/*.flavor): no one kernel to read"
		[ "$_k_img" = "$1" ] || KWHY="it runs the image of $_k_img (config/handhelds), and $KWHY"
		return 1
	fi
	_k_board=${_k_fl%/*}
	_k_board=${_k_board##*/}
	if [ "$(flavor_get "$_k_fl" SOC)" = a133 ]; then
		# An image's defconfig is made once in DIR: a handheld it carries
		# (the Brick Pro on the Brick's) reads the same file, as its kernel
		# is the same one
		if [ -f "$2/$_k_board/arch/arm64/configs/${_k_board}_defconfig" ]; then
			KCFG=$2/$_k_board/arch/arm64/configs/${_k_board}_defconfig
		elif ! KCFG=$(kernel_a133 "$_k_board" "$2/$_k_board"); then
			KWHY="${_k_board}_defconfig does not come out of the A133's kernel patches"
			return 1
		fi
		KWHAT="${_k_board}_defconfig after its patches"
	elif [ "$(flavor_get "$_k_fl" SOC)" = a523 ]; then
		KCFG=$KB/board/$_k_board/linux/${_k_board}_defconfig
		if [ ! -f "$KCFG" ]; then
			KWHY="no board/$_k_board/linux/${_k_board}_defconfig"
			return 1
		fi
		KWHAT="board/$_k_board/linux/${_k_board}_defconfig"
	else
		# shellcheck disable=SC2046 # the fragments, one a word
		if ! KCFG=$(kernel_buildroot "$(flavor_get "$_k_fl" DEFCONFIG)" $(flavor_get "$_k_fl" FRAGMENTS)); then
			KWHY="no kernel config file in its Buildroot config ($_k_fl) that this check reads"
			return 1
		fi
		KWHAT=$(printf '%s\n' "$KCFG" | sed "s#^$KB/##" | tr '\n' ' ' | sed 's/ $//')
	fi
	[ "$_k_img" = "$1" ] || KWHAT="the image of $_k_img: $KWHAT"
	return 0
}

# kernel_unset OPTION... -- CONFIGS...: each OPTION (no CONFIG_) whose last
# word in CONFIGS, in their order, is not "=y", each after a space
kernel_unset() {
	_k_opts=
	while [ "$1" != -- ]; do _k_opts="$_k_opts $1"; shift; done
	shift
	for _k_o in $_k_opts; do
		_k_last=$(cat "$@" | grep -E "^(CONFIG_$_k_o=|# CONFIG_$_k_o is not set)" | tail -n 1)
		[ "$_k_last" = "CONFIG_$_k_o=y" ] || printf ' %s' "$_k_o"
	done
	return 0
}

# kernel_handhelds: every handheld in config/handhelds, one a line: the
# first word of each line, as a line "id image" there is a handheld whose
# image is another's
kernel_handhelds() {
	awk '{ sub(/#.*/, "") } NF { print $1 }' config/handhelds
}

# handheld_image ID: the handheld whose image carries ID, as config/handhelds
# says it: the second word of ID's line, or ID itself where it has an image
# of its own. Nothing where ID is not listed.
handheld_image() {
	awk -v id="$1" '{ sub(/#.*/, "") } NF && $1 == id { print $NF; exit }' config/handhelds
}
