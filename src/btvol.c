/* SPDX-License-Identifier: GPL-3.0-only */
/* See btvol.h. alsa-lib's simple mixer against bluealsa's control plugin:
 * forking amixer out of this process is what menu_wifi exists to avoid. */
#include "btvol.h"

#ifdef __linux__
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <string.h>

/* BlueALSA 4.3's extended playback control. A successful volume write
 * alone tells us nothing about delivery: in pass-through mode BlueALSA
 * caches it even if BlueZ has no MediaTransport1.Volume to write. */
static bool select_mode(snd_mixer_t *mixer, snd_mixer_elem_t *playback, btvol_mode mode)
{
	const char *want = mode == BTV_SOFTWARE ? "software" : "pass-through";
	snd_mixer_elem_t *e;

	for (e = snd_mixer_first_elem(mixer); e; e = snd_mixer_elem_next(e)) {
		const char *name = snd_mixer_selem_get_name(e);
		unsigned current;
		if (!name || strcmp(name, "A2DP Mode") || !snd_mixer_selem_is_enum_playback(e)) continue;
		if (snd_mixer_selem_get_enum_item(e, SND_MIXER_SCHN_FRONT_LEFT, &current) < 0)
			return false;
		int n = snd_mixer_selem_get_enum_items(e);
		for (int i = 0; i < n; i++) {
			char item[32];
			if (snd_mixer_selem_get_enum_item_name(e, i, sizeof item, item) < 0) return false;
			if (strcmp(item, want)) continue;
			if (current == (unsigned)i) return true;
			/* Mute before removing software attenuation. Changing
			 * SoftVolume alone never moves the headset, and BlueALSA
			 * skips identical PCM writes. Opening the switch below
			 * commits the packed volume and mute in native mode even
			 * when the two saved levels happen to be identical. */
			if (mode == BTV_NATIVE && snd_mixer_selem_set_playback_switch_all(playback, 0) < 0)
				return false;
			return snd_mixer_selem_set_enum_item(e, SND_MIXER_SCHN_FRONT_LEFT, i) >= 0;
		}
	}
	return false;
}

bool btvol_apply(const char *sink, btvol_target target)
{
	const btvol_mode mode = target.mode;
	int level = target.level;
	char card[48];
	snd_mixer_t *mixer = NULL;
	snd_mixer_elem_t *e;
	bool done = false;
	int i;

	/* bt_C0_86_B3_A7_48_7F back to C0:86:B3:A7:48:7F. */
	if (!sink || strncmp(sink, "bt_", 3) || strlen(sink) != 3 + 17) return false;
	snprintf(card, sizeof card, "bluealsa:DEV=%s%s", sink + 3, mode == BTV_KEEP ? "" : ",EXT=mode");
	for (i = 0; i < 5; i++) card[sizeof "bluealsa:DEV=" - 1 + 2 + i * 3] = ':';
	if (level > 127) level = 127;
	if (snd_mixer_open(&mixer, 0) < 0) return false;
	/* One device's controls, by its address. The whole `bluealsa` card lists
	 * every connected headset's, and with two connected the first one's was
	 * set - not necessarily the one being heard. Scoped, the control is named
	 * plainly `A2DP`, and a device that is not connected is refused. */
	if (snd_mixer_attach(mixer, card) < 0 ||
	    snd_mixer_selem_register(mixer, NULL, NULL) < 0 ||
	    snd_mixer_load(mixer) < 0) {
		snd_mixer_close(mixer);
		return false;
	}
	for (e = snd_mixer_first_elem(mixer); e; e = snd_mixer_elem_next(e)) {
		const char *name = snd_mixer_selem_get_name(e);

		if (!name || strcmp(name, "A2DP") || !snd_mixer_selem_has_playback_switch(e) ||
		    !snd_mixer_selem_has_playback_volume(e))
			continue;
		if (mode != BTV_KEEP && !select_mode(mixer, e, mode)) {
			fprintf(stderr, "audio: cannot select A2DP volume mode for %s\n", sink);
			break;
		}
		/* BlueALSA takes a recording before io_pcm_scale, which honors
		 * this switch even with native volume. Cut before setting the
		 * gain, and restore the gain before opening the switch. */
		if (target.mute && snd_mixer_selem_set_playback_switch_all(e, 0) < 0) break;
		if (level >= 0 && snd_mixer_selem_set_playback_volume_all(e, level) < 0) break;
		done = target.mute || snd_mixer_selem_set_playback_switch_all(e, 1) >= 0;
		break;
	}
	snd_mixer_close(mixer);
	return done;
}

#else   /* not __linux__ */

bool btvol_apply(const char *sink, btvol_target target)
{
	(void)sink; (void)target;
	return false;
}

#endif

bool btvol_set(const char *sink, int level, bool mute)
{
	return btvol_apply(sink, (btvol_target){ .level = level, .mode = BTV_KEEP, .mute = mute });
}
