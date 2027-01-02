/* SPDX-License-Identifier: GPL-3.0-only */
#include "quickart.h"

#include "quickart_rows.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ART(name, id) { name, PIXEL_COLOR_##id, PIXEL_COLOR_##id##_W, PIXEL_COLOR_##id##_H }

static const quickart ARTS[] = {
	ART("wifi-0", WIFI_0),       ART("wifi-1", WIFI_1),         ART("wifi-2", WIFI_2),
	ART("wifi-3", WIFI_3),       ART("bluetooth", BLUETOOTH),   ART("night", NIGHT),
	ART("rumble", RUMBLE),       ART("lights", LIGHTS),         ART("padlock", PADLOCK),
	ART("power", POWER),         ART("transfer", TRANSFER),     ART("ssh", SSH),
	ART("appearance", APPEARANCE), ART("clock", CLOCK),         ART("cable", CABLE),
	ART("charge", CHARGE),       ART("globe", GLOBE),           ART("stick", STICK),
	/* for the tiles that come with their own features */
	ART("record", RECORD),       ART("network", NETWORK),       ART("share-screen", SHARE_SCREEN),
	ART("share-games", SHARE_GAMES), ART("colors", COLORS),     ART("saver", SAVER),
	ART("two-handhelds", TWO_HANDHELDS), ART("take-turns", TAKE_TURNS), ART("link", LINK),
	ART("pad", PAD), ART("hotspot", HOTSPOT), ART("play-on", PLAY_ON), ART("quit", QUIT),
	ART("check", CHECK), ART("link-lost", LINK_LOST), ART("chip", CHIP),
	ART("switch-on", SWITCH_ON), ART("switch-on-cursor", SWITCH_ON_CURSOR),
	ART("switch-off", SWITCH_OFF), ART("switch-off-dark", SWITCH_OFF_DARK),
	ART("sun-0", SUN_0),         ART("sun-1", SUN_1),           ART("sun-2", SUN_2),
	ART("sun-3", SUN_3),         ART("sun-4", SUN_4),           ART("sun-5", SUN_5),
	ART("sun-boost", SUN_BOOST),
	ART("speaker-0", SPEAKER_0), ART("speaker-1", SPEAKER_1),   ART("speaker-2", SPEAKER_2),
	ART("speaker-3", SPEAKER_3), ART("speaker-4", SPEAKER_4),   ART("speaker-5", SPEAKER_5),
	ART("speaker-6", SPEAKER_6), ART("speaker-7", SPEAKER_7),
	ART("speaker-off", SPEAKER_OFF), ART("speaker-boost", SPEAKER_BOOST),
	ART("game-speaker-0", GAME_SPEAKER_0), ART("game-speaker-1", GAME_SPEAKER_1),
	ART("game-speaker-2", GAME_SPEAKER_2), ART("game-speaker-3", GAME_SPEAKER_3),
	ART("game-speaker-4", GAME_SPEAKER_4), ART("game-speaker-boost", GAME_SPEAKER_BOOST),
};
#define ART_N ((int)(sizeof ARTS / sizeof ARTS[0]))

int quickart_count(void)
{
	return ART_N;
}

int quickart_at(const char *name)
{
	int i;

	for (i = 0; name && i < ART_N; i++)
		if (!strcmp(ARTS[i].name, name)) return i;
	return -1;
}

const quickart *quickart_get(int i)
{
	return i >= 0 && i < ART_N ? &ARTS[i] : NULL;
}

int quickart_level(const char *name, int level, int max, bool muted, bool boost)
{
	const int top = !strcmp(name, "sun") ? 5 : !strcmp(name, "speaker") ? 7 : !strcmp(name, "game-speaker") ? 4 : 0;
	char full[32];
	int step;

	if (!top) return -1;
	if (muted && top == 7) return quickart_at("speaker-off");
	if (boost) {
		snprintf(full, sizeof full, "%s-boost", name);
		return quickart_at(full);
	}
	if (level <= 0 || max < 1) step = 0;
	else if (level >= max) step = top;
	else step = 1 + (level - 1) * (top - 1) / (max - 1);
	snprintf(full, sizeof full, "%s-%d", name, step);
	return quickart_at(full);
}

int quickart_switch(bool on, bool lit, bool dark)
{
	return quickart_at(on ? lit ? "switch-on-cursor" : "switch-on" : dark && !lit ? "switch-off-dark" : "switch-off");
}

static uint32_t rgb(int r, int g, int b)
{
	return 0xff000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

/* The speaker's waves' letter in palette.txt. The globe's lines have it too,
 * and stay as drawn: only a level's mark gives a `wave`. */
#define WAVE '8'

uint32_t quickart_cell(char cell, quickart_tone tone, ds_rgb wave)
{
	int i, r, g, b;
	long c = -1;

	for (i = 0; i < (int)(sizeof PIXEL_PALETTE / sizeof PIXEL_PALETTE[0]); i++)
		if (PIXEL_PALETTE[i].letter == cell) c = PIXEL_PALETTE[i].rgb;
	if (c < 0) return 0;
	r = (int)(c >> 16 & 0xff);
	g = (int)(c >> 8 & 0xff);
	b = (int)(c & 0xff);
	if (tone == QUICKART_GRAY) {
		const float v = 86.0f + 0.58f * (0.3f * (float)r + 0.59f * (float)g + 0.11f * (float)b);
		const int l = (int)lroundf(v);

		return rgb(l, l, (int)lroundf(0.97f * v));
	}
	if (tone == QUICKART_COLOR && cell == WAVE && (wave.r || wave.g || wave.b)) return rgb(wave.r, wave.g, wave.b);
	if (tone == QUICKART_LIT && g > 120 && g > r && g - b > 80)
		return g > 248 ? 0xffffffffu : g > 225 ? 0xfff5f4eeu : g > 170 ? 0xffc9c7bcu : 0xff8f8d84u;
	return rgb(r, g, b);
}

int quickart_px(int cells, int box, float scale)
{
	const int most = (int)floorf((float)box * scale / (float)cells + 0.01f);
	const int want = (int)lroundf(4.0f * scale);
	const int px = want < most ? want : most;

	return px < 1 ? 1 : px;
}
