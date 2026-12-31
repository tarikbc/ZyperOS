#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Linux, real alsa-lib. The existing relay check supplies its scratch folder,
# chain probe, relay plugin and the program with a save gate.
set -eu
W=${1:?scratch directory}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
P=$ROOT/plastron/buildroot/package/zyperos-eq/src
CC=${CC:-cc}
cd "$ROOT"
$CC -O2 -g -std=gnu11 -fPIC -DPIC -shared -Wall -Wextra -Werror -Isrc -o "$W/zymix.so" "$P/zymix.c" -lasound -lm
$CC -O2 -g -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -Isrc -ffunction-sections -Wl,--gc-sections -o "$W/mixpcm" \
    tools/mixpcm-check.c tools/pkshutter.c src/uisound.c src/pcmmix.c src/spawn.c -lasound -lm -lpthread
export ZYPEROS_MIX_V1="mix-alsa-$$" ZYPEROS_MIX_PCM=1 ZYPEROS_EQ_FILE="$W/eq" MIX_FAKE="$W/fake"
printf 'ZEQ1\002\000\000\000\000\000\000\000\000\000\000\000' > "$W/eq"
run_mix() {
    rm -f "$W/fake"
    sh sd/zyperos/eq-port.sh --mix "$W/zymix.so" > "$W/shared.conf"
    sh sd/zyperos/eq-port.sh --after "$W/shared.conf" > "$W/shared.hook"
    HOME=$W XDG_CONFIG_HOME=$W/xdg ALSA_CONFIG_PATH=${ALSA_CONF:-/usr/share/alsa/alsa.conf}:$W/shared.hook \
        "$W/mixpcm" "$@"
}
run_mix lines
run_mix codec
ZYPEROS_LOCAL_LEVELS=1 run_mix restore
run_mix "$W/chain" shared
ZYPEROS_RELAY=$W/zyrelay.so run_mix "$W/chain" shared-relay
ZY_STATE_FDS=0,1 ZYPEROS_RELAY=$W/zyrelay.so run_mix "$W/try" zyperos-pcm write sdl openal poll never
