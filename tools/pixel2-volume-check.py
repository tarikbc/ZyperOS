#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compile the actual level paths with a memory codec and jack switch."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def fn(source, signature):
    start = source.index(signature + '\n{')
    return source[start:source.index('\n}', start) + 2] + '\n'


def block(source, first, last):
    i = source.index(first)
    return source[i:source.index(last, i)]


launcher = Path('src/device/pixel2.c').read_text()
game = Path('diatom/port/pixel2.c').read_text()
port = Path('tools/portkeys.c').read_text()
backend = Path('tools/pkdev_pixel2.c').read_text()
audio = Path('src/audioout.c').read_text()
quiet = Path('src/speakerquiet.h').read_text()
code = r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "device/pixel2_levels.h"
#include "boost.h"
#include "ladder.h"
#define RK_LEVELS 0
#define RK_FN_SW -1
#define PKDEV_JACK 1
#define GAIN_LEVELS 20
#define JACK_UNSET (-2)
static int state, cur_vol, jack_was = JACK_UNSET, closed, jack;
static long codec, dac;
static bool tv, tv_quiet_was, boost;
static int jack_state(void) { return state; }
static struct { int vol; bool ready, bluetooth; boost_bar bar[1]; } L;
static int applied, kept;
static void levels_apply(int k) { applied++; assert(!boost_db(&L.bar[k])); }
static void levels_keep(int k) { kept++; assert(!L.bar[k].cells); }
static void ctl_write(const char *name, long value) {
    if (!strcmp(name, GAIN_CTL)) codec = value;
    else { assert(!strcmp(name, USB_CTL)); dac = value; }
}
static int gain_io(long *v, int write) { if (write) codec = *v; else *v = codec; return 0; }
static int ctl_io(const char *name, long *v, int write) { assert(write); ctl_write(name,*v); return 0; }
'''
code += block(quiet, 'static inline bool spkquiet_cuts(', '/* Whether the codec')
code += fn(quiet, 'static inline bool spkquiet_cut(int level, bool muted, bool cuts)')
code += fn(audio, 'int aout_level_to_raw(int level, int level_max, int win_top, int win_bottom)')
code += r'''
'''
code += fn(Path('src/levels.c').read_text(), 'void levels_output_changed(void)')
code += r'''
static bool tv_quiet_now(void) { return spkquiet_cuts(tv, false, state, false, false); }
'''
code += fn(launcher, 'static int volume_route(int state)')
code += fn(launcher, 'static void apply_volume_on(int v, int route)')
code += fn(launcher, 'static void apply_volume(int v)')
code += fn(launcher, 'void plat_audio_jack_poll(void)')
code += r'''
static bool g_muted, g_tv_quiet_was, g_jack_moved;
static int g_level, g_jack_was = JACK_UNSET, g_gamma_want;
typedef enum { DIATOM_LEVEL_VOLUME, DIATOM_LEVEL_BRIGHTNESS } diatom_level_kind;
static int backlight_read(void) { abort(); }
static void backlight_write(int v) { abort(); }
static int bright_nearest(int v) { abort(); }
#define BRIGHT_LEVELS BRIGHT_MAX
'''
code += block(game, '#if RK_LEVELS\n/* For the volume', 'static int ctl_io(')
for name in ['static void gain_apply_on(int route)', 'static void gain_apply(void)', 'static void gain_jack_poll(void)',
             'int diatom_port_level_read(diatom_level_kind kind)',
             'void diatom_port_level_write(diatom_level_kind kind, int pos)']:
    code += fn(game, name)
code += r'''
static struct { boost_bar bar; } g_boost[1];
static bool bluetooth;
static int changes;
static void boost_apply(int k) { changes++; assert(!boost_db(&g_boost[k].bar)); }
'''
code += fn(game, 'bool diatom_port_level_plugged(void)')
code += 'static void game_tick(void) {\n' + block(Path('diatom/src/levels.c').read_text(),
    'if (diatom_port_level_plugged()', '/* The bar: its look while it is up;') + '}\n'
code += r'''
static int mixer;
static bool pkdev_muted(void) { return false; }
static void pkdev_ctl_write(int fd, const char *name, long value) { ctl_write(name, value); }
static void tune_jack(void) {}
static bool tv_quiet_look(void) { return tv_quiet_now(); }
static bool shared_pcm = true, reported_plug;
static void headset_volume(void) {}
#define eq_port_put(share,v,m,hp) (reported_plug = (hp))
static bool close_boost(void) { if (boost) closed++; boost = false; return false; }
#define pk_boost_output_changed(db,bo) close_boost()
'''
code += block(backend, '#ifdef RK_GAIN_HEADPHONES', '/* And the overlay')
code += fn(backend, 'void pkdev_volume(int mixer, int vol, bool jack, bool quiet)')
code += '#define apply_volume port_apply\n#define jack_was port_jack_was\n'
code += block(port, 'static void apply_volume_for(', '/* The speaker\'s tuning')
code += '#undef apply_volume\n#undef jack_was\n'
code += 'static void lose_input(void) {\n' + block(port, 'if (fds[i].fd == jack)', '/* Discard its pending').replace('fds[i].fd', '44') + '}\n'
code += r'''
int main(void) {
    const int trial[] = {0,163,168,174,181,188,195,202,208,214,220,225,230,234,238,241,244,247,250,253,255};
    for (int v = 0; v <= 20; ++v) {
        int hp = v ? 255 - ladder_window_raw(v,20,11,188) : 0;
        for (state = -1; state <= 1; ++state) {
            int want = state ? hp : trial[v];
            tv = false;
            apply_volume(v);
            assert(codec == want && dac == hp && cur_vol == v);
            assert(diatom_port_level_read(DIATOM_LEVEL_VOLUME) == (state < 0 ? -1 : v));
            diatom_port_level_write(DIATOM_LEVEL_VOLUME, v);
            assert(codec == want && dac == hp);
            L.vol = v;
            port_apply();
            assert(codec == want && dac == hp && reported_plug == (state == 1));
            tv = true;
            apply_volume(v);
            assert(codec == (state ? hp : 0) && dac == hp);
            gain_apply();
            assert(codec == (state ? hp : 0) && dac == hp);
            port_apply();
            assert(codec == (state ? hp : 0) && dac == hp);
            assert(!spkquiet_cuts(true,false,state,true,false));
            assert(!spkquiet_cuts(true,false,state,false,true));
        }
    }
    tv = false;
    int failures = 0;
    L.ready = true;
    for (int from = -1; from <= 1; from += 2) {
        state = from;
        jack_was = g_jack_was = JACK_UNSET;
        cur_vol = g_level = 20;
        g_jack_moved = false;
        boost_init(&L.bar[0],20,20,1,1);
        boost_init(&g_boost[0].bar,20,20,1,1);
        applied = kept = changes = 0;
        plat_audio_jack_poll();
        gain_jack_poll();
        game_tick();
        assert(codec == 244 && L.bar[0].open && g_boost[0].bar.open && !applied && !kept && !changes);
        plat_audio_jack_poll();
        gain_jack_poll();
        game_tick();
        assert(L.bar[0].open && g_boost[0].bar.open && !applied && !kept && !changes);
        state = -from;
        plat_audio_jack_poll();
        assert(cur_vol == 20 && codec == 244);
        gain_jack_poll();
        game_tick();
        assert(g_level == 20 && codec == 244);
        int home_ok = !L.bar[0].open && applied == 1 && kept == 1;
        int game_ok = !g_boost[0].bar.open && changes == 1;
        fprintf(stderr, "20: jack %d to %d, launcher closed=%d, game closed=%d\n", from,state,home_ok,game_ok);
        failures += !home_ok + !game_ok;
        plat_audio_jack_poll();
        gain_jack_poll();
        assert(!diatom_port_level_plugged() && applied == home_ok && changes == game_ok);
    }
    if (failures) return 1;
    /* A physical jack edge must not reset the active headset's own
     * volume. Both the launcher and the game consume the edge once. */
    L.bluetooth = bluetooth = true;
    boost_volume_route(&L.bar[0], true, BOOST_VOL_CELLS);
    boost_volume_route(&g_boost[0].bar, true, BOOST_VOL_CELLS);
    boost_open_at(&L.bar[0], 10);
    boost_open_at(&g_boost[0].bar, 10);
    applied = kept = changes = 0;
    for (state = 0; state <= 1; ++state) {
        plat_audio_jack_poll();
        gain_jack_poll();
        game_tick();
        assert(!diatom_port_level_plugged() && !applied && !kept && !changes);
        assert(L.bar[0].cells == 10 && g_boost[0].bar.cells == 10);
        assert(!boost_db(&L.bar[0]) && !boost_db(&g_boost[0].bar));
    }
    L.bluetooth = bluetooth = false;
    for (int on = 0; on <= 1; on++) {
        state = 0;
        apply_volume(10);
        tv = true;
        plat_audio_jack_poll();
        assert(codec == 0 && cur_vol == 10 && diatom_port_level_read(DIATOM_LEVEL_VOLUME) == -1);
        tv = false;
        plat_audio_jack_poll();
        assert(codec == 220);
        state = -1;
        assert(diatom_port_level_read(DIATOM_LEVEL_VOLUME) == -1);
        diatom_port_level_write(DIATOM_LEVEL_VOLUME,10);
        assert(codec == px2_gain_raw(10,1));
        state = 0;
        gain_jack_poll();
        assert(codec == 220 && g_level == 10 && g_jack_moved);
        L.ready = true;
        boost_init(&L.bar[0],20,20,1,on);
        applied = kept = 0;
        state = -1;
        plat_audio_jack_poll();
        assert(codec == px2_gain_raw(10,1) && !L.bar[0].open && applied == on && kept == on);
        state = 1;
        plat_audio_jack_poll();
        assert(codec == px2_gain_raw(10,1));
        state = 0;
        plat_audio_jack_poll();
        assert(codec == 220 && cur_vol == 10);
        for (state = -1; state <= 1; ++state) {
            gain_jack_poll();
            assert(g_level == 10 && codec == px2_gain_raw(10, state != 0));
        }
        for (int plug = 0; plug <= 1; ++plug) {
            L.vol = 10;
            state = port_jack_was = plug;
            jack = 44;
            port_apply();
            closed = 0;
            boost = on;
            state = -1;
            lose_input();
            assert(jack == -1 && codec == px2_gain_raw(10,1) && !reported_plug && !boost && closed == on);
            boost = on;
            state = 1 - plug;
            plug_changed();
            assert(codec == px2_gain_raw(10,state) && reported_plug == state && !boost && closed == 2*on);
            boost = on;
            plug_changed();
            assert(boost == on);
        }
    }
    puts("ok: 21 positions, launcher, game read and write, port, unknown jack, USB, TV, boost and recovery");
}
'''
def exercise(code):
    with tempfile.TemporaryDirectory() as d:
        binary = Path(d) / 'levels'
        subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Werror',
                        '-Isrc', '-Idiatom/port', '-x', 'c', '-', '-o', binary], input=code, text=True, check=True)
        subprocess.run([binary], check=True)


exercise(code)

# Compile each other port's real gain writer. Unknown still means the same
# as unplugged, including on a device whose jack has no usable switch.
for name in ('r36s', 'g350', 'smartpros', 'brick', 'rg35xxsp'):
    source = Path('tools/pkdev_' + name + '.c').read_text()
    shared = 'PKDEV_LEVELS_H' in source
    writer = backend if shared else source
    policy = (block(writer, '#ifdef RK_GAIN_HEADPHONES', '/* And the overlay') if shared else
              next(line for line in writer.splitlines() if line.startswith('const bool pkdev_unknown_headphone_gain')))
    switch = next((line for line in source.splitlines() if line.startswith('#define PKDEV_JACK')), '')
    ctrl = 'RG35XXSP_GAIN_CTL' if name == 'rg35xxsp' else 'GAIN_CTL'
    other = r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include "audioout.h"
#define PK_VOL_MAX 20
#include "device/DEVICE_levels.h"
SWITCH
POLICY
static int state;
static long raw;
static int jack_state(void) { return state; }
static bool pkdev_muted(void) { return false; }
static void pkdev_ctl_write(int fd, const char *ctl, long v) { if (!strcmp(ctl, CONTROL)) raw = v; }
'''.replace('DEVICE', name).replace('SWITCH', switch).replace('POLICY', policy).replace('CONTROL', ctrl)
    if name == 'rg35xxsp':
        other = other.replace('static bool pkdev_muted(void) { return false; }', '')
    if name == 'brick':
        other += fn(quiet, 'static inline bool spkquiet_cut(int level, bool muted, bool cuts)')
    other += fn(audio, 'int aout_level_to_raw(int level, int level_max, int win_top, int win_bottom)')
    other += fn(port, 'static int jack_route(void)')
    other += fn(writer, 'void pkdev_volume(int mixer, int vol, bool jack, bool quiet)')
    other += r'''
int main(void) {
    assert(!pkdev_unknown_headphone_gain);
    for (int v = 0; v <= 20; ++v) {
        long value[3];
        for (state = -1; state <= 1; ++state) {
            assert(jack_route() == (state == 1));
            raw = -1;
            pkdev_volume(0, v, jack_route() != 0, false);
            assert(raw >= 0);
            value[state+1] = raw;
#ifdef PKDEV_JACK
            int hp = state == 1 && PKDEV_JACK;
            assert(raw == (v ? GAIN_RAW_MAX - aout_level_to_raw(v,20,
                   hp ? HP_ATT_TOP : SPK_ATT_TOP, hp ? HP_ATT_BOTTOM : SPK_ATT_BOTTOM) : 0));
#endif
        }
        assert(value[0] == value[1]);
    }
}
'''
    exercise(other)
    print('ok', name, 'port jack policy and 21 writes')
