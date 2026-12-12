#!/bin/sh
# make smartpros-fetch: the TrimUI Smart Pro S's build inputs that are not
# Buildroot's to download, into the builder's own folders, each checked:
#
#   SMARTPROS_GPU (~/smartpros-runtime/mali-g57)
#     lib64/   ARM's Mali-G57 library, as board/smartpros/closed-files.txt
#              lists it (closed: the image never carries it)
#     include/ the Khronos headers for EGL and GLES (EGL, KHR, GLES, GLES2,
#              GLES3), at the Brick's pinned registry commits, and Mesa's
#              gbm.h (MIT), which the library's GBM matches
#   SMARTPROS_AIC (~/smartpros-runtime/aic8800d80)
#     the AIC8800D80's Wi-Fi and Bluetooth firmware and its license, as
#     linux-firmware has them at c46910a (its tag 20261124): AIC's own
#     license lets the image carry them (package/aic8800-firmware)
#
# Once, before the first make smartpros. As fetch-brick-inputs.sh does for
# the Brick.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
GPU=${SMARTPROS_GPU:-$HOME/smartpros-runtime/mali-g57}
AIC=${SMARTPROS_AIC:-$HOME/smartpros-runtime/aic8800d80}
CLOSED=$HERE/buildroot/board/brick/closed-files.sh
export CLOSED_FILES=$HERE/buildroot/board/smartpros/closed-files.txt
EGL=https://raw.githubusercontent.com/KhronosGroup/EGL-Registry/8e56e86e65687697ef54114cdb1afabdfac756bf/api
GL=https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/6af574a14089ccfee87efe230ebcdd8742859813/api
GBM=https://gitlab.freedesktop.org/mesa/mesa/-/raw/mesa-26.0.1/src/gbm/main/gbm.h
GBM_SHA256=95f3b4a6ee5175c7cc5d47368d4efb100063fe49e5a6f5b19030ac2ceed73b81
FW=https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain
FW_ID=c46910a4cbd8332ac45205424c5383dfbcb99ac5

sum() { if command -v sha256sum > /dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
get() {
	mkdir -p "$(dirname "$2")"
	curl -fsSL --retry 3 -o "$2.part" "$1" && mv "$2.part" "$2" ||
		{ rm -f "$2.part"; echo "fetch-smartpros-inputs: could not fetch $1" >&2; exit 1; }
}
# A file and the SHA-256 it must have
get_sum() {
	get "$1" "$2"
	[ "$(sum "$2" | cut -d ' ' -f 1)" = "$3" ] ||
		{ echo "fetch-smartpros-inputs: $2 is not the file plastron checks" >&2; exit 1; }
}

sh "$CLOSED" verify
grep -v '^[[:space:]]*\(#\|$\)' "$CLOSED_FILES" |
while read -r package path sha name url; do
	case $package in
	mali-g57) get "$url" "$GPU/$path" ;;
	*) echo "fetch-smartpros-inputs: no folder for $package's files" >&2; exit 1 ;;
	esac
done
sh "$CLOSED" check mali-g57 "$GPU" ||
	{ echo "fetch-smartpros-inputs: the GPU's library is not the one plastron checks" >&2; exit 1; }
for h in EGL/egl.h EGL/eglext.h EGL/eglplatform.h KHR/khrplatform.h; do get "$EGL/$h" "$GPU/include/$h"; done
for h in GLES/gl.h GLES/glext.h GLES/glplatform.h GLES2/gl2.h GLES2/gl2ext.h GLES2/gl2platform.h \
	GLES3/gl3.h GLES3/gl31.h GLES3/gl32.h GLES3/gl3platform.h; do
	get "$GL/$h" "$GPU/include/$h"
done
get_sum "$GBM" "$GPU/include/gbm.h" "$GBM_SHA256"

while read -r path sha; do
	get_sum "$FW/$path?id=$FW_ID" "$AIC/${path##*/}" "$sha"
done <<EOF
aic/aic8800d80/fmacfw_8800d80_u02.bin ea91583a4b0004d8e8e7fb304b49a85df9468ddca42fb52841e37c7bb825de42
aic/aic8800d80/fw_adid_8800d80_u02.bin a526cbd02fcdc495f049f3ad6b5933cb08cd984b16790c716a060d582fee1a56
aic/aic8800d80/fw_patch_8800d80_u02.bin be3d13e5cf1adb18a57dc829da34f6bf9450ace5c92b8d9baa39f55ba310318f
aic/aic8800d80/fw_patch_table_8800d80_u02.bin 6fb9284b3d1d6ba88e1495adce7c2da02c0cc8cd0df83a6ca23c2f8a5f0d8a45
aic/aic8800d80/aic_userconfig_8800d80.txt 4dace88ec62c6c6565a84e22c899c61d639f3401fa365e379ce53782d74fdfcc
LICENSES/LICENSE.aic 32abfdc0476b2ddb9942d01b0fbe798a581d4618c88931d50d8e0e8ab142f513
EOF
echo "fetch-smartpros-inputs: the GPU's files in $GPU, the AIC8800's in $AIC, all as plastron checks them"
