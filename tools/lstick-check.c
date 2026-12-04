/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Left Stick as D-pad (src/lstick.h), on a computer: which systems
 * get the left stick as the d-pad (config/systems.cfg's lstick| lines), the
 * RUN key a game of each is sent with the setting on and off, on a handheld
 * with a left stick and on one without, and that Diatom's stick as the
 * d-pad (diatom/src/stick.h, stick_dpad_of) moves at the launcher's own
 * lines (src/stickpad.h): the same numbers, and a straight push held and let
 * go at the same places by both.
 *
 *   make check-lstick
 */
#include "../src/config.h"
#include "../src/lstick.h"
#include "../src/p8pad.h"
#include "../src/stickpad.h"
#include "../src/device/brick_input.h"
#include "../src/device/pixel2_input.h"
#include "../src/device/r36s_input.h"
#include "stick.h"           /* Diatom's: -Idiatom/src -Idiatom/include */

#include <stdio.h>
#include <string.h>

static int fails, checks;

#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* The systems whose controllers had no stick, as systems.cfg's comment
 * gives them, the arcade shelves with them (my choice for #620); and
 * those that keep the stick, with a stick of their own or a
 * core that reads it as something else, or no Diatom game at all. A system
 * added to systems.cfg is in one list or the check fails: someone decides. */
static const char *const DPAD[] = {
	"A2600", "GW", "COLECO", "SG1000", "NES", "MSX2", "A7800", "SMS", "GB", "MD",
	"PCE", "LYNX", "GG", "NEOGEO", "SFC", "SEGACD", "3DO", "32X", "VB", "NEOCD",
	"NGP", "GBC", "WS", "NGPC", "WSC", "GBA", "PKMINI", "NDS", "PICO8", "TIC80",
	"ARCADE", "MAME",
};
static const char *const STICK[] = {
	"A5200", "VECTREX", "SATURN", "PS1", "N64", "DC", "NAOMI", "AW", "PSP",
	"DOOM", "J2ME", "SCUMMVM", "OPENBOR", "PRT",
};

static bool listed(const char *const *l, size_t n, const char *tag)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!strcmp(l[i], tag)) return true;
	return false;
}

static const system_cfg *by_tag(const systems_cfg *c, const char *tag)
{
	int i;

	for (i = 0; i < c->count; i++)
		if (!strcmp(c->systems[i].tag, tag)) return &c->systems[i];
	return NULL;
}

static void systems(void)
{
	static systems_cfg c;
	const size_t nd = sizeof DPAD / sizeof DPAD[0], ns = sizeof STICK / sizeof STICK[0];
	int i;

	printf("lstick-check: the systems\n");
	CHECK(cfg_load_systems("config/systems.cfg", &c), "config/systems.cfg loads");
	for (i = 0; i < c.count; i++) {
		const system_cfg *s = &c.systems[i];
		const bool d = listed(DPAD, nd, s->tag);

		CHECK(d || listed(STICK, ns, s->tag), "%s is in neither list: decide whether its controllers had a stick", s->tag);
		CHECK(s->lstick_dpad == d, "%s: lstick %s in systems.cfg", s->tag, d ? "missing" : "where its games read a stick");
	}
	for (i = 0; i < (int)nd; i++) CHECK(by_tag(&c, DPAD[i]), "%s is a system in systems.cfg", DPAD[i]);

	printf("lstick-check: the RUN key\n");
	{
		const system_cfg *nes = by_tag(&c, "NES"), *n64 = by_tag(&c, "N64"), *p8 = by_tag(&c, "PICO8");

		CHECK(nes && !strcmp(lstick_run_key(nes, true, true), "lstick=dpad"),
		      "the NES, a left stick, On: lstick=dpad");
		CHECK(nes && !strcmp(lstick_run_key(nes, true, false), ""), "the NES, Off: nothing");
		CHECK(nes && !strcmp(lstick_run_key(nes, false, true), ""), "the NES, no left stick: nothing");
		CHECK(p8 && !strcmp(lstick_run_key(p8, true, true), "lstick=dpad"), "PICO-8 (fake08), On: lstick=dpad");
		CHECK(n64 && !strcmp(lstick_run_key(n64, true, true), ""), "the N64, On: nothing, its stick stays the stick");
		CHECK(!strcmp(lstick_run_key(NULL, true, true), ""), "no system: nothing");
	}
}

static void handhelds(void)
{
	const device_profile r36s = { .input = R36S_INPUT }, sp = { .input = SMARTPRO_INPUT };
	const device_profile px2 = { .input = PIXEL2_INPUT }, brick = { .input = BRICK_INPUT };

	printf("lstick-check: the handhelds and the setting\n");
	CHECK(lstick_here(&r36s) && lstick_here(&sp), "the R36S and the Smart Pro have a left stick: the row");
	CHECK(!lstick_here(&px2) && !lstick_here(&brick), "the Pixel 2 and the Brick have none: no row");
	CHECK(!lstick_here(NULL), "no profile: none");
	CHECK(lstick_on(), "On as it ships");
	lstick_set(false);
	CHECK(!lstick_on(), "Off once set");
	lstick_set(true);
	CHECK(lstick_on(), "and On again");
}

/* The launcher's direction for a held d-pad mask, -1 for none */
static int dir_of(uint32_t m)
{
	if (m == DIATOM_BIT(DIATOM_BTN_LEFT))  return STICK_LEFT;
	if (m == DIATOM_BIT(DIATOM_BTN_RIGHT)) return STICK_RIGHT;
	if (m == DIATOM_BIT(DIATOM_BTN_UP))    return STICK_UP;
	if (m == DIATOM_BIT(DIATOM_BTN_DOWN))  return STICK_DOWN;
	return m ? -2 : -1;
}

static int held_of(const stickpad *s)
{
	int i, d = -1;

	for (i = 0; i < STICK_DIRS; i++)
		if (s->held[i]) d = d == -1 ? i : -2;
	return d;
}

static void same_feel(void)
{
	static const int way[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
	const int maxes[] = { 300, 1416, 0x7fff };
	int w, k, m, step, bad = 0;

	printf("lstick-check: Diatom's lines are the launcher's\n");
	CHECK(STICKPAD_ON_PCT == STICK_ON_PCT && STICKPAD_OFF_PCT == STICK_OFF_PCT &&
	      STICKPAD_KEEP_PCT == STICK_KEEP_PCT,
	      "diatom/src/stick.h's lines (%d, %d, %d) are src/stickpad.h's (%d, %d, %d)",
	      STICKPAD_ON_PCT, STICKPAD_OFF_PCT, STICKPAD_KEEP_PCT, STICK_ON_PCT, STICK_OFF_PCT, STICK_KEEP_PCT);
	/* Each straight way, out to the end and back in, a unit at a time: both
	 * hold and let go at the same places (the R36S's range, 1800 less its
	 * 384, libretro's, and a short one where the lines fall on a unit) */
	for (m = 0; m < (int)(sizeof maxes / sizeof maxes[0]); m++)
		for (w = 0; w < 4; w++) {
			stickpad sp = { { false } };
			uint32_t was = 0;

			for (step = 0; step <= 2 * maxes[m]; step++) {
				const int a = step <= maxes[m] ? step : 2 * maxes[m] - step;
				const int x = way[w][0] * a, y = way[w][1] * a;

				stickpad_update(&sp, x, y, maxes[m]);
				was = stick_dpad_of(was, x, y, maxes[m]);
				if (held_of(&sp) != dir_of(was)) {
					if (!bad++) printf("  at %d of %d, way %d: the launcher %d, Diatom %d\n",
					                   a, maxes[m], w, held_of(&sp), dir_of(was));
				}
			}
		}
	CHECK(bad == 0, "a straight push out and back: held and let go at the same places (%d apart)", bad);
	/* And out to the side of a straight way, under the diagonal's line, the
	 * same one way */
	for (k = 0, bad = 0; k <= 20; k++) {
		stickpad sp = { { false } };
		const int x = 30000, y = 30000 * k * 41 / 2000;   /* up to 0.41 of x */

		stickpad_update(&sp, x, y, 0x7fff);
		if (dir_of(stick_dpad_of(0, x, y, 0x7fff)) != held_of(&sp)) bad++;
	}
	CHECK(bad == 0, "pushed right and a little down, short of the diagonal: right for both");
}

/* Your PICO-8 (Lexaloffle's): the left stick as SDL's leftx and lefty on
 * its mapping lines, where the joypad's stick is SDL's first two axes */
#define VPAD_LINE "06000000595a00000900000001000000,ZyperOS pad for PICO-8,a:b1,b:b0," \
	"x:b2,y:b3,back:b8,start:b9,leftshoulder:b4,rightshoulder:b5,dpup:b10,dpdown:b11," \
	"dpleft:b12,dpright:b13,lefttrigger:b6,righttrigger:b7,platform:Linux,"

static void pico8(void)
{
	const device_profile r36s = { .input = R36S_INPUT }, sp = { .input = SMARTPRO_INPUT };
	const device_profile px2 = { .input = PIXEL2_INPUT };
	const dev_sdl_pad pad = PIXEL2_SDL_PAD;
	const dev_stick odd = { true, EVC_ABS_RX, EVC_ABS_RY, IN_LEFT, 0 };
	char line[600], small[8] = "a,b,";
	rm_table t;

	printf("lstick-check: your PICO-8's lines\n");
	CHECK(p8_pad_stick(&r36s.input.stick[DEV_STICK_L]) && p8_pad_stick(&sp.input.stick[DEV_STICK_L]),
	      "the R36S's and the Smart Pro's left stick are ABS_X and ABS_Y: SDL's a0 and a1");
	CHECK(!p8_pad_stick(&px2.input.stick[DEV_STICK_L]) && !p8_pad_stick(&odd) && !p8_pad_stick(NULL),
	      "no stick, or a left stick on other axes: not named");
	rm_identity(&t);
	CHECK(p8_pad_line(&t, &pad, line, sizeof line) && p8_line_stick(line, sizeof line) &&
	      strstr(line, ",platform:Linux,leftx:a0,lefty:a1,") && !strcmp(line + strlen(line) - 18, P8_STICK_FIELDS),
	      "the joypad's line ends with the left stick (%s)", line);
	/* portkeys's pad's, as p8_vpad_line writes it (check-pico8-keys has the
	 * launcher write both, as the R36S) */
	snprintf(line, sizeof line, "%s", VPAD_LINE);
	CHECK(p8_line_stick(line, sizeof line) && !strncmp(line, VPAD_LINE, strlen(VPAD_LINE)) &&
	      !strcmp(line + strlen(VPAD_LINE), P8_STICK_FIELDS),
	      "portkeys's pad's line too (%s)", line);
	CHECK(!p8_line_stick(small, sizeof small) && !strcmp(small, "a,b,"), "a line it would not fit in: as it was");
	line[0] = '\0';
	CHECK(!p8_line_stick(line, sizeof line) && !line[0], "no line: none");
}

int main(void)
{
	systems();
	handhelds();
	same_feel();
	pico8();
	printf("lstick-check: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
