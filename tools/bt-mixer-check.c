/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise btvol_apply with BlueALSA 4.3.1's control semantics. The ALSA
 * plugin sends a packed volume and switch only when that word changes.
 * Setting SoftVolume alone leaves the headset's last position untouched. */
#include "../src/btvol.h"
#include <alsa/asoundlib.h>
#include <stdio.h>

static struct _snd_mixer_elem { const char *name; } output = { "A2DP" }, mode = { "A2DP Mode" };
static int soft, pcm, headset, audible, exposed, cuts, refuse_cut;

int snd_mixer_open(snd_mixer_t **m, int flags) { *m = (snd_mixer_t *)&output; return 0; }
int snd_mixer_close(snd_mixer_t *m) { return 0; }
int snd_mixer_attach(snd_mixer_t *m, const char *card)
{
	return strcmp(card, "bluealsa:DEV=AA:BB:CC:DD:EE:FF,EXT=mode") ? -1 : 0;
}
int snd_mixer_selem_register(snd_mixer_t *m, struct snd_mixer_selem_regopt *opts, snd_mixer_class_t **cls) { return 0; }
int snd_mixer_load(snd_mixer_t *m) { return 0; }
snd_mixer_elem_t *snd_mixer_first_elem(snd_mixer_t *m) { return &output; }
snd_mixer_elem_t *snd_mixer_elem_next(snd_mixer_elem_t *e) { return e == &output ? &mode : NULL; }
const char *snd_mixer_selem_get_name(snd_mixer_elem_t *e) { return e->name; }
int snd_mixer_selem_has_playback_switch(snd_mixer_elem_t *e) { return e == &output; }
int snd_mixer_selem_has_playback_volume(snd_mixer_elem_t *e) { return e == &output; }
int snd_mixer_selem_is_enum_playback(snd_mixer_elem_t *e) { return e == &mode; }
int snd_mixer_selem_get_enum_items(snd_mixer_elem_t *e) { return 2; }
int snd_mixer_selem_get_enum_item_name(snd_mixer_elem_t *e, unsigned i, size_t size, char *name)
{
	snprintf(name, size, "%s", i ? "software" : "pass-through");
	return 0;
}
int snd_mixer_selem_get_enum_item(snd_mixer_elem_t *e, snd_mixer_selem_channel_id_t ch, unsigned *out)
{
	*out = soft;
	return 0;
}
int snd_mixer_selem_set_enum_item(snd_mixer_elem_t *e, snd_mixer_selem_channel_id_t ch, unsigned value)
{
	if (soft && !value && audible) exposed++;
	soft = value;
	return 0;
}
int snd_mixer_selem_set_playback_switch_all(snd_mixer_elem_t *e, int on)
{
	if (!on && refuse_cut) return -1;
	if (audible != on && !soft) headset = pcm;
	if (audible && !on) cuts++;
	audible = on;
	return 0;
}
int snd_mixer_selem_set_playback_volume_all(snd_mixer_elem_t *e, long value)
{
	if (pcm != value && !soft) headset = value;
	pcm = value;
	return 0;
}

static bool apply(int value, bool mute)
{
	return btvol_apply("bt_AA_BB_CC_DD_EE_FF",
	                   (btvol_target){ .level = value, .mode = BTV_NATIVE, .mute = mute });
}

int main(void)
{
	soft = audible = 1;
	pcm = 9;
	headset = 19;
	if (!apply(9, false) || soft || !audible || exposed || headset != 9) {
		fprintf(stderr, "A2DP handoff failed: PCM %d, headset %d, audible switches %d\n", pcm, headset, exposed);
		return 1;
	}
	if (!apply(6, false) || headset != 6 || cuts != 1) return 1;
	soft = 1;
	if (!apply(7, true) || audible || soft || exposed || !apply(7, false) || !audible || headset != 7) return 1;
	soft = refuse_cut = 1;
	if (apply(9, false) || !soft || headset != 7) return 1;
	puts("ok: A2DP handoff at equal gain, native steps, mute and refused switch");
	return 0;
}
