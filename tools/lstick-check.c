/* SPDX-License-Identifier: GPL-3.0-only */
/* Left Stick as D-pad, a game's Controls tab's row (src/lstick.h), on a
 * computer: which systems get the left stick as the d-pad
 * (config/systems.cfg's lstick| lines), the RUN key a game of each is sent
 * with the setting on and off, on a handheld with a left stick and on one
 * without; where the row is offered; what is kept for a game and its system
 * and what each falls back to, an Off from the old MENU > System row
 * (lstick.dpad) kept by every game with no choice of its own; and that
 * Diatom's stick as the d-pad (diatom/src/stick.h, stick_dpad_of) moves at
 * the launcher's own lines (src/stickpad.h): the same numbers, and a
 * straight push held and let go at the same places by both.
 *
 *   make check-lstick
 */
#include "../src/config.h"
#include "../src/db.h"
#include "../src/lstick.h"
#include "../src/p8pad.h"
#include "../src/stickpad.h"
#include "../src/device/brick_input.h"
#include "../src/device/pixel2_input.h"
#include "../src/device/r36s_input.h"
#include "stick.h"           /* Diatom's: -Idiatom/src -Idiatom/include */
#include "../diatom/port/stickaxis.h"   /* its ports' reading of an axis */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

static void handhelds(const systems_cfg *c)
{
	const device_profile r36s = { .input = R36S_INPUT }, sp = { .input = SMARTPRO_INPUT };
	const device_profile px2 = { .input = PIXEL2_INPUT }, brick = { .input = BRICK_INPUT };
	const system_cfg *nes = by_tag(c, "NES"), *p8 = by_tag(c, "PICO8"), *n64 = by_tag(c, "N64");

	printf("lstick-check: where the Controls tab has the row\n");
	CHECK(lstick_here(&r36s) && lstick_here(&sp), "the R36S and the Smart Pro have a left stick");
	CHECK(!lstick_here(&px2) && !lstick_here(&brick), "the Pixel 2 and the Brick have none");
	CHECK(!lstick_here(NULL), "no profile: none");
	CHECK(lstick_offered(nes, &r36s) && lstick_offered(nes, &sp) && lstick_offered(p8, &r36s),
	      "an NES game's and a PICO-8 cart's tab on the R36S and the Smart Pro: the row");
	CHECK(!lstick_offered(nes, &px2) && !lstick_offered(nes, &brick) && !lstick_offered(p8, &px2),
	      "on the Pixel 2 and the Brick: no row");
	CHECK(!lstick_offered(n64, &r36s) && !lstick_offered(n64, &sp),
	      "an N64 game's, a system whose games read the stick: no row");
	CHECK(!lstick_offered(NULL, &r36s), "no system: none");
}

/* What is kept on the card (src/lstick.h): a game's own over its system's
 * over lstick.dpad, the old MENU > System row's, On where nothing says Off */
static void store(const systems_cfg *c)
{
	const device_profile r36s = { .input = R36S_INPUT }, px2 = { .input = PIXEL2_INPUT };
	const system_cfg *nes = by_tag(c, "NES"), *n64 = by_tag(c, "N64");
	const char *smb = "Super Mario Bros. 3 (USA).nes", *zelda = "Legend of Zelda, The (USA).nes";
	char v[16];
	bool on = true;

	printf("lstick-check: kept for a game and its system\n");
	CHECK(lstick_base() && lstick_scope("NES", NULL) && lstick_scope("NES", smb),
	      "a new card: On for the system and its games, as it ships");
	CHECK(!lstick_own("NES", NULL, &on) && !lstick_own("NES", smb, &on), "and nothing kept");
	CHECK(nes && lstick_game(nes, smb, &r36s) && !strcmp(lstick_run_key(nes, true, lstick_scope("NES", smb)), "lstick=dpad"),
	      "a game on the R36S is sent lstick=dpad");
	CHECK(nes && !lstick_game(nes, smb, &px2), "on the Pixel 2 it is not");
	CHECK(n64 && !lstick_game(n64, "Mario Kart 64 (USA).z64", &r36s), "nor an N64 game");

	lstick_put("NES", smb, false);
	CHECK(lstick_own("NES", smb, &on) && !on && !lstick_scope("NES", smb), "This Game's Off kept");
	CHECK(db_get_str(db_lib(), "lstick.NES.Super Mario Bros. 3 (USA).nes", v, sizeof v, NULL) && !strcmp(v, "off"),
	      "under the game's whole name in the library");
	CHECK(lstick_scope("NES", zelda) && lstick_scope("NES", NULL), "the system and its other games still On");
	CHECK(!lstick_game(nes, smb, &r36s) && !strcmp(lstick_run_key(nes, true, lstick_scope("NES", smb)), ""),
	      "and the game is sent nothing");
	lstick_put("NES", smb, true);
	CHECK(!lstick_own("NES", smb, &on) && !db_has(db_lib(), "lstick.NES.Super Mario Bros. 3 (USA).nes"),
	      "On again, what it falls back to: the key goes");

	lstick_put("NES", NULL, false);
	CHECK(lstick_own("NES", NULL, &on) && !on && db_has(db_lib(), "lstick.NES"), "the system's Off kept");
	CHECK(!lstick_scope("NES", smb) && !lstick_fallback("NES", smb), "its games follow it");
	lstick_put("NES", smb, true);
	CHECK(lstick_own("NES", smb, &on) && on && lstick_scope("NES", smb), "a game's own On over its system's Off");
	lstick_put("NES", NULL, true);
	CHECK(!lstick_own("NES", NULL, &on) && lstick_scope("NES", NULL), "the system On again: its key goes");
	CHECK(lstick_own("NES", smb, &on) && on, "the game keeps its own");
	lstick_put("NES", smb, true);
	CHECK(!lstick_own("NES", smb, &on) && lstick_scope("NES", smb),
	      "and On put again, now what it falls back to: its key goes too");
}

/* An Off from MENU > System's row in 1.1.1's test builds
 * (lstick.dpad "off" in the device database): every game and system with
 * no choice of its own keeps it Off, and a choice made after it is kept
 * against it */
static void moved(const systems_cfg *c)
{
	const device_profile r36s = { .input = R36S_INPUT };
	const system_cfg *nes = by_tag(c, "NES"), *gb = by_tag(c, "GB");
	const char *smb = "Super Mario Bros. 3 (USA).nes";
	bool on = true;

	printf("lstick-check: the old MENU > System row's Off carries over\n");
	db_set_str(db_dev(), LSTICK_KEY, "off");
	CHECK(!lstick_base(), "lstick.dpad off: the base is Off");
	CHECK(!lstick_scope("NES", NULL) && !lstick_scope("NES", smb) && !lstick_scope("GB", "Tetris (World).gb"),
	      "every system and game with no choice of its own: Off");
	CHECK(!lstick_own("NES", NULL, &on) && !lstick_own("NES", smb, &on), "with nothing written for them");
	CHECK(nes && gb && !lstick_game(nes, smb, &r36s) && !lstick_game(gb, "Tetris (World).gb", &r36s),
	      "and no game is sent lstick=dpad");
	lstick_put("NES", smb, true);
	CHECK(lstick_own("NES", smb, &on) && on && lstick_game(nes, smb, &r36s),
	      "This Game turned On: kept as its own, and sent");
	lstick_put("NES", smb, false);
	CHECK(!lstick_own("NES", smb, &on), "Off again, the old row's: the key goes");
	db_set_str(db_dev(), LSTICK_KEY, "on");
	CHECK(lstick_base() && lstick_scope("NES", smb), "lstick.dpad on (the row turned back On): On");
	db_set_str(db_dev(), LSTICK_KEY, "maybe");
	CHECK(lstick_base(), "a word it cannot read: On, as it ships");
	db_del(db_dev(), LSTICK_KEY);
	db_set_str(db_lib(), "lstick.NES", "sideways");
	CHECK(!lstick_own("NES", NULL, &on) && lstick_scope("NES", NULL), "a library word it cannot read: the fallback");
	db_del(db_lib(), "lstick.NES");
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

/* Whether a hand is on a stick in a game (diatom_port_input_sticks_pushed,
 * Auto Off's) is the launcher's own measure (src/inengine.h, ie_sticks_pushed:
 * stickpad_centred past the dead middle): an axis Diatom's ports read as
 * anything but 0 is exactly an axis the launcher calls pushed, over the
 * ranges and dead middles the handhelds have (the R36S's kernel range
 * -1800..1800 and its 384, a flat of 32, a Pixel 2's 0..255) and each value
 * in them, so the two never disagree on where "nobody there" ends */
static void pushed(void)
{
	static const struct { int min, max, dead; } axes[] = {
		{ -1800, 1800, 384 }, { -1800, 1800, 32 }, { -1800, 1800, 0 }, { 0, 255, 16 },
		{ -32767, 32767, 384 }, { -1800, 1800, 2000 }, { -1800, 1800, 1800 },
	};
	size_t a;
	int v, bad = 0, resting = 0, pushed = 0;

	for (a = 0; a < sizeof axes / sizeof axes[0]; a++)
		for (v = axes[a].min - 5; v <= axes[a].max + 5; v++) {
			int range, launcher = stickpad_centred(v, axes[a].min, axes[a].max, axes[a].dead, &range) != 0;
			int diatom = stick_axis_of(v, axes[a].min, axes[a].max, axes[a].dead) != 0;

			if (launcher != diatom) {
				if (bad++ < 3)
					printf("    axis %d..%d dead %d at %d: launcher %d, Diatom %d\n", axes[a].min,
					       axes[a].max, axes[a].dead, v, launcher, diatom);
			}
			if (launcher) pushed++;
			else resting++;
		}
	CHECK(!bad, "Diatom's ports read an axis as a push where the launcher's stickpad_centred does, on every value (%d differ)", bad);
	CHECK(pushed && resting, "and the sweep has both: %d pushed, %d resting", pushed, resting);
	CHECK(stick_axis_of(384, -1800, 1800, 384) == 0 && stick_axis_of(385, -1800, 1800, 384) != 0 &&
	      stick_axis_of(-384, -1800, 1800, 384) == 0 && stick_axis_of(-385, -1800, 1800, 384) != 0,
	      "the R36S's 384 is the line: at it nobody, one past it a hand");
}

int main(void)
{
	static systems_cfg c;
	char dev[] = "/tmp/lstick-check-dev-XXXXXX", lib[] = "/tmp/lstick-check-lib-XXXXXX";
	int fd = mkstemp(dev), fl = mkstemp(lib);

	systems();
	CHECK(cfg_load_systems("config/systems.cfg", &c), "config/systems.cfg loads");
	handhelds(&c);
	if (fd >= 0) close(fd);
	if (fl >= 0) close(fl);
	CHECK(fd >= 0 && fl >= 0 && db_init(dev, lib, "/dev/null"), "a scratch device database and library");
	if (fd >= 0 && fl >= 0) {
		store(&c);
		moved(&c);
		db_shutdown();
	}
	unlink(dev);
	unlink(lib);
	same_feel();
	pico8();
	pushed();
	printf("lstick-check: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
