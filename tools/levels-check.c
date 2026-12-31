/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's level keys (src/levels.c) as the screens call them, the
 * device, the database, MP4 and the port's file stubbed: what the volume
 * keys do to the boost past the top on each kind of screen, what the bar
 * shows of it, and the gain MP4 is told.
 *
 * The case it holds: music or a video's sound from MP4 heard behind the home
 * (or a shelf, a menu, the in-game menu: every launcher screen but MP4's own
 * says BOOST_HIDE). There the boost is MP4's, as on its own screens - the
 * bar shows the cells, a hold or three presses on the top open them, VOL-
 * empties one before the level moves, and each cell reaches MP4 - where the
 * home showed the bar with no cells and a press down closed the whole boost
 * and took a step too (2026-11-20, on 1.1.0-rc.3: something playing with the
 * software boost keeps that boost in reach from the home). With nothing heard, the menus' own: the bar as it
 * was, nothing opens, a press under the top folds a kept boost. MP4's lock
 * screen never opens one, heard or not.
 *
 * And the two beside it (the same day): the in-game menu over a paused game
 * is the game's place, so VOL- there empties one cell, as in the game, where
 * it threw the game's whole boost away in one press; and MP4 behind a
 * running game hears each step of the game's boost at once
 * (levels_game_boost, from Diatom's LEVEL lines: tools/resident-check.c),
 * not when the game pauses or ends.
 *
 * And what a step is felt and heard as on the launcher's screens (src/boost.h,
 * 2026-12-15): the motor's tap as a step lands on the top and as the boost
 * opens, at Rumble's level and none at Off, and never for a press while
 * already at the top; each volume step's pop (uisound_pop) at the level
 * it reached, after the device has it, with the boost's gain where what
 * plays takes it and none in the menus with nothing heard, none at 0 and
 * none for the brightness.
 *
 * And Right on a level's tile of Quick Settings (levels_step, levels_hold),
 * which is that level's own key: the same presses and holds, by the key and by
 * the tile, leave the same level, cells, taps and pops, for both levels, with
 * something heard and with nothing.
 *
 *   levels-check     checks
 *
 * SDL's headers for platform.h's types; nothing of SDL is called. */
#include "../src/levels.h"
#include "../src/locallevel.h"

#include "../src/db.h"
#include "../src/eq.h"
#include "../src/keyrepeat.h"
#include "../src/mp4c.h"
#include "../src/rumble.h"
#include "../src/uisound.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

/* ---- the neighbours, stubbed ------------------------------------------- */

static unsigned clock_ms = 1000;
static int vol = PLAT_VOL_MAX, bri = PLAT_BRIGHT_MAX;
static int kept_boost[2];          /* volume_boost, brightness_boost */
static int mp4_gain = -1, port_gain = -1, lift = -1, buzzes;
static int buzz_ms;                /* the last buzz's length */
static float buzz_scale;           /* and its strength */
/* The pops (uisound_pop): how many, and each one's gain and the volume
 * the device had as it was asked for */
static int pops, pop_db[64], pop_vol[64];
static bool heard;                 /* MP4 playing, or asked to */

unsigned plat_now_ms(void) { return clock_ms; }

/* platform.c's, on this clock */
bool in_repeat(in_state *st, in_button b)
{
	if (st->pressed[b]) return true;
	if (!st->down[b]) return false;
	if (clock_ms - st->down_since[b] < REPEAT_DELAY_MS) return false;
	if (clock_ms - st->last_repeat[b] < REPEAT_RATE_MS) return false;
	st->last_repeat[b] = clock_ms;
	return true;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int  plat_volume_get(void) { return vol; }
int  plat_brightness_get(void) { return bri; }
void plat_volume_nudge(int delta) { vol = clampi(vol + delta, 0, PLAT_VOL_MAX); }
void plat_brightness_nudge(int delta) { bri = clampi(bri + delta, 0, PLAT_BRIGHT_MAX); }
void plat_osd_show(int kind, int val, int max) { (void)kind; (void)val; (void)max; }
void plat_brightness_lift(int l) { lift = l; }
static int vol_cells;              /* the profile's boost_vol_cells, 0 every handheld's */
int  plat_boost_vol_cells(void) { return vol_cells; }
bool plat_rumble_buzz(float scale, int ms) { buzz_scale = scale; buzz_ms = ms; buzzes++; return true; }
void uisound_pop(int db)
{
	if (pops < 64) { pop_db[pops] = db; pop_vol[pops] = vol; }
	pops++;
}

static int db_one;
db  *db_dev(void) { return (db *)&db_one; }
int  db_get_int(db *d, const char *key, int fallback)
{
	(void)d;
	return !strcmp(key, "volume_boost") ? kept_boost[0] : !strcmp(key, "brightness_boost") ? kept_boost[1]
	     : fallback;
}
bool db_set_int(db *d, const char *key, int val)
{
	(void)d;
	if (!strcmp(key, "volume_boost")) kept_boost[0] = val;
	else if (!strcmp(key, "brightness_boost")) kept_boost[1] = val;
	return true;
}

bool eq_share_gain(int db) { port_gain = db; return true; }
static int menu_steps;
void bgm_local_steps(int steps) { menu_steps = steps; }
bool bgm_audible(void) { return true; }
void mp4c_gain(int db) { mp4_gain = db; }
bool mp4c_heard(void) { return heard; }
static rumble_level rumble_now = RUMBLE_MEDIUM;
rumble_level rumble_menu(void) { return rumble_now; }
int rumble_level_pct(rumble_level l) { return l == RUMBLE_OFF ? 0 : 60; }

/* ---- a screen's frames -------------------------------------------------- */

static in_state in;

/* One pass of a screen's loop at `where`: the keys as they are now, then
 * 16 ms on, this frame's presses gone */
static void frame(int where)
{
	levels_keys(&in, where);
	memset(in.pressed, 0, sizeof in.pressed);
	clock_ms += 16;
}

static void idle(int where, unsigned ms)
{
	for (unsigned t = 0; t < ms; t += 16) frame(where);
}

static void down(in_button b)
{
	in.down[b] = in.pressed[b] = true;
	in.down_since[b] = clock_ms;
	in.last_repeat[b] = 0;
}

/* A press and its let-go, then 200 ms at that screen */
static void press(in_button b, int where)
{
	down(b);
	frame(where);
	in.down[b] = false;
	idle(where, 200);
}

/* Held `ms`, repeating as the launcher's keys do, then let go */
static void hold(in_button b, unsigned ms, int where)
{
	down(b);
	idle(where, ms);
	in.down[b] = false;
	idle(where, 200);
}

static osdbar_look look(void)
{
	osdbar_look l;

	levels_look(OSDBAR_VOLUME, &l);
	return l;
}

static int cells_shown(const osdbar_look *l)
{
	int n = 0;

	for (int i = 0; i < l->ncells; i++) n += l->fill[i] > 0.99f;
	return n;
}

/* A fresh start: the volume at `level`, `kept` cells kept from before */
static void start(int level, int kept)
{
	memset(&in, 0, sizeof in);
	clock_ms += 5000;
	vol = level;
	kept_boost[0] = kept;
	mp4_gain = port_gain = -1;
	buzzes = pops = 0;
	levels_game_paused(false);
	levels_init();
	idle(BOOST_HIDE, 100);
}

/* ---- a level's tile of Quick Settings ----------------------------------- */

/* One pass of the sheet's loop with the cursor on `kind`'s tile (src/quick.c):
 * Right held is said, the level keys, then Left and Right are the tile's.
 * `edges` counts the presses that play the end's sound. */
static int edges;
static bool on_tile;               /* Right went down on it, as the sheet has it */

static void tile_frame(int kind)
{
	if (in.down[IN_RIGHT] && on_tile) levels_hold(kind);
	levels_keys(&in, BOOST_HIDE);
	for (int d = -1; d <= 1; d += 2) {
		const in_button b = d < 0 ? IN_LEFT : IN_RIGHT;
		const bool fresh = in.pressed[b];

		if (fresh) on_tile = d > 0;
		if (in_repeat(&in, b) && !levels_step(kind, d, !fresh) && fresh) edges++;
	}
	memset(in.pressed, 0, sizeof in.pressed);
	clock_ms += 16;
}

/* `b` held for `ms` (0: let go before the next pass) and 200 ms after it */
static void tile_hold(in_button b, unsigned ms, int kind)
{
	on_tile = false;
	down(b);
	for (unsigned t = 0; t == 0 || t < ms; t += 16) tile_frame(kind);
	in.down[b] = false;
	for (unsigned t = 0; t < 200; t += 16) tile_frame(kind);
}

/* What a script of presses leaves: steps are u (up), d (down), U and D a hold
 * long enough to open the boost, O one far past that, . half a second of
 * nothing */
typedef struct { int level, cells, buzzes, pops, kept; } left_as;

static left_as play(const char *s, int kind, bool by_tile, int from)
{
	const bool v = kind == OSDBAR_VOLUME;

	start(v ? from : PLAT_VOL_MAX, 0);
	bri = v ? PLAT_BRIGHT_MAX : from;
	kept_boost[1] = 0;
	levels_init();
	edges = 0;
	for (; *s; s++) {
		const bool up = *s == 'u' || *s == 'U' || *s == 'O';
		const unsigned ms = *s == 'O' ? 3 * BOOST_HOLD_MS : *s == 'U' || *s == 'D' ? BOOST_HOLD_MS + 100 : 0;

		if (*s == '.') {
			for (unsigned t = 0; t < 500; t += 16) by_tile ? tile_frame(kind) : frame(BOOST_HIDE);
		} else if (by_tile) {
			tile_hold(up ? IN_RIGHT : IN_LEFT, ms, kind);
		} else {
			const in_button b = v ? (up ? IN_VOLUP : IN_VOLDN) : up ? IN_BRIGHTUP : IN_BRIGHTDN;

			if (ms) hold(b, ms, BOOST_HIDE);
			else press(b, BOOST_HIDE);
		}
	}
	return (left_as){ v ? vol : bri, levels_boost(kind), buzzes, pops, kept_boost[!v] };
}

static void tile(void)
{
	static const char *const SCRIPT[] = { "U", "O", "uuu", "uuuU", "uuuO", "uu.u", "uuuuu", "Ud", "Uddd", "UD", "OU",
	                                      "uuuUddddu", "U.U", "D", "DO" };
	int kind;

	for (kind = OSDBAR_BRIGHT; kind <= OSDBAR_VOLUME; kind++) {
		const char *name = kind == OSDBAR_VOLUME ? "volume" : "brightness";
		const int top = kind == OSDBAR_VOLUME ? PLAT_VOL_MAX : PLAT_BRIGHT_MAX;

		for (int on = 0; on <= 1; on++) {
			int bad = 0;
			char what[160];

			heard = on;
			for (size_t i = 0; i < sizeof SCRIPT / sizeof SCRIPT[0]; i++)
				for (int from = top; from >= top - 2; from -= 2) {
					const left_as k = play(SCRIPT[i], kind, false, from), t = play(SCRIPT[i], kind, true, from);

					if (!memcmp(&k, &t, sizeof k)) continue;
					bad++;
					printf("       %s from %d: the key %d+%d, %d taps, %d pops, kept %d; the tile %d+%d, %d, %d, %d\n",
					       SCRIPT[i], from, k.level, k.cells, k.buzzes, k.pops, k.kept, t.level, t.cells, t.buzzes,
					       t.pops, t.kept);
				}
			snprintf(what, sizeof what, "the %s's tile with %s heard: Right and Left are its keys, in every script", name,
			         on ? "music" : "nothing");
			ck(!bad, what);
		}
	}

	heard = true;
	ck(play("U", OSDBAR_VOLUME, true, PLAT_VOL_MAX).cells == 1 && edges == 0,
	   "Right held a second on the volume's tile at the top opens its boost, with no end's sound");
	ck(play("uuu", OSDBAR_BRIGHT, true, PLAT_BRIGHT_MAX).cells == 1 && edges == 0,
	   "three presses on the brightness's tile at the top open its boost, with no end's sound");
	ck(play("OO", OSDBAR_BRIGHT, true, PLAT_BRIGHT_MAX).cells == BOOST_BRIGHT_CELLS,
	   "held past the opening it stops at one cell, and held again it fills the rest");
	(void)play("OOu", OSDBAR_BRIGHT, true, PLAT_BRIGHT_MAX);
	ck(edges == 1, "a press on a full boost is the end, and heard");
	heard = false;
	(void)play("u", OSDBAR_VOLUME, true, PLAT_VOL_MAX);
	ck(levels_boost(OSDBAR_VOLUME) == 0 && edges == 1, "the volume at the top with nothing heard: the end, and heard");

	/* The sheet closed, or a question over it, with Right still down: the
	 * hold is let go there */
	heard = true;
	(void)play("", OSDBAR_VOLUME, true, PLAT_VOL_MAX);
	down(IN_RIGHT);
	for (unsigned t = 0; t < BOOST_HOLD_MS / 2; t += 16) tile_frame(OSDBAR_VOLUME);
	idle(BOOST_HIDE, 2 * BOOST_HOLD_MS);
	ck(levels_boost(OSDBAR_VOLUME) == 0 && !levels_moving(), "Right still down as the sheet goes: the charge drains, and nothing opens");
	in.down[IN_RIGHT] = false;
	heard = false;
}

int main(void)
{
	osdbar_look l;

	/* MP4 heard behind the home, a boost of three cells set in the player */
	heard = true;
	start(PLAT_VOL_MAX, 3);
	ck(mp4_gain == 3 * BOOST_DB_CELL && port_gain == 3 * BOOST_DB_CELL, "MP4 heard on the home: the boost set while playing stays, 3 cells told");
	l = look();
	ck(l.ncells == BOOST_VOL_CELLS && cells_shown(&l) == 3,
	   "the home's bar shows the boost cells, three filled");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 2,
	   "VOL- on the home empties one cell, the level stays at the top");
	ck(mp4_gain == 2 * BOOST_DB_CELL && port_gain == 2 * BOOST_DB_CELL && kept_boost[0] == 2, "and MP4 is told 2 cells, the two kept");
	press(IN_VOLUP, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL, "VOL+ on the home fills the next cells, 4 cells to MP4");
	for (int i = 0; i < 4; i++) press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0,
	   "four presses down empty it; it waits at the top, MP4 back to 0 dB");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1, "the next press goes under the top");

	/* opened on the home, the player's way */
	start(PLAT_VOL_MAX, 0);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL && buzzes == 1,
	   "three presses on the top of the home open it, 1 cell to MP4, the rumble felt");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, BOOST_HOLD_MS + 100, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL, "VOL+ held a second on the top of the home opens it");
	press(IN_VOLUP, BOOST_HIDE);
	ck(kept_boost[0] == 2, "a cell filled on the home is kept like the level");

	/* from the player to the home with the bar still up: the same cells */
	start(PLAT_VOL_MAX, 2);
	press(IN_VOLUP, BOOST_OPEN);
	l = look();
	ck(cells_shown(&l) == 3, "Now Playing's press fills a third cell");
	frame(BOOST_HIDE);
	l = look();
	ck(cells_shown(&l) == 3, "back on the home, the bar keeps them");

	/* MP4's lock screen never opens one, heard or not */
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, 3000, BOOST_FILL);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_FILL);
	ck(levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0, "MP4's lock screen still never opens one");

	/* nothing heard (MP4 paused or stopped: the menu music's again): the
	 * menus' own, as before */
	heard = false;
	start(PLAT_VOL_MAX, 3);
	l = look();
	ck(l.ncells == 0, "nothing heard: the home's bar is the bar as it was");
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 3, "a press at the top changes nothing");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1 && levels_boost(OSDBAR_VOLUME) == 0 && mp4_gain == 0 && kept_boost[0] == 0,
	   "a press down goes under the top and folds the kept boost");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, 3000, BOOST_HIDE);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 0, "and nothing opens there");

	/* MP4's own screens open it heard or not, as before */
	start(PLAT_VOL_MAX, 0);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && mp4_gain == 1 * BOOST_DB_CELL, "MP4's own screens open it with nothing heard");

	/* the in-game menu over a paused game, nothing heard: the game's place */
	heard = false;
	start(PLAT_VOL_MAX, 0);
	levels_from_game(OSDBAR_VOLUME, PLAT_VOL_MAX, 3);   /* PAUSED: the game's three cells */
	levels_game_paused(true);
	idle(BOOST_HIDE, 100);
	l = look();
	ck(cells_shown(&l) == 3, "the in-game menu's bar shows the game's three cells");
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX && levels_boost(OSDBAR_VOLUME) == 2,
	   "VOL- in the in-game menu empties one cell, as in the game; the level stays at the top");
	ck(kept_boost[0] == 2 && mp4_gain == 2 * BOOST_DB_CELL, "  ...two kept, the two RESUME hands the game (levels_boost)");
	press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 3, "VOL+ there fills one again");
	start(PLAT_VOL_MAX, 0);
	levels_game_paused(true);
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1, "three presses on the top of the in-game menu open it");
	levels_game_paused(false);
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == PLAT_VOL_MAX - 1 && levels_boost(OSDBAR_VOLUME) == 0,
	   "the game over, the home with nothing heard is the menus' own again");

	/* MP4 behind a running game: each step of its boost said to MP4 at once */
	heard = true;
	start(PLAT_VOL_MAX, 0);
	levels_game_boost(OSDBAR_VOLUME, 1);
	ck(mp4_gain == 1 * BOOST_DB_CELL, "a game's hold opens its boost: MP4 at 1 cell at once");
	levels_game_boost(OSDBAR_VOLUME, 2);
	levels_game_boost(OSDBAR_VOLUME, 3);
	ck(mp4_gain == 3 * BOOST_DB_CELL, "each press in the game: 2 cells, then 3");
	levels_game_boost(OSDBAR_VOLUME, 2);
	ck(mp4_gain == 2 * BOOST_DB_CELL, "VOL- in the game: 2 cells");
	ck(kept_boost[0] == 0 && levels_boost(OSDBAR_VOLUME) == 0 && port_gain == 0,
	   "  ...nothing kept and the ports' file left until the game pauses or ends");
	setenv("ZYPEROS_MIX_PCM", "1", 1);
	levels_game_boost(OSDBAR_VOLUME, 3);
	ck(port_gain == 9 && mp4_gain == 9 && !kept_boost[0], "Java Sound receives the live boost, without saving a step");
	levels_game_boost(OSDBAR_VOLUME, 2);
	unsetenv("ZYPEROS_MIX_PCM");
	levels_game_boost(OSDBAR_BRIGHT, 2);
	ck(mp4_gain == 2 * BOOST_DB_CELL, "the brightness's is Diatom's own: MP4 not told");
	levels_from_game(OSDBAR_VOLUME, PLAT_VOL_MAX, 2);
	ck(kept_boost[0] == 2 && mp4_gain == 2 * BOOST_DB_CELL && port_gain == 2 * BOOST_DB_CELL, "the end hands the two back: kept, the same gain");

	/* A profile with four volume cells (the R36S's): four open and no more,
	 * six kept from before come back as four, a game's six reach MP4 as
	 * four, and the brightness keeps its three */
	vol_cells = 4;
	heard = true;
	start(PLAT_VOL_MAX, 6);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL,
	   "four cells: six kept come back as four, MP4 at 12 dB");
	for (int i = 0; i < 4; i++) press(IN_VOLUP, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 4 && mp4_gain == 4 * BOOST_DB_CELL, "four cells: VOL+ on four fills no fifth");
	levels_look(OSDBAR_VOLUME, &l);
	ck(l.ncells == 4, "four cells: the bar draws four");
	levels_game_boost(OSDBAR_VOLUME, 6);
	ck(mp4_gain == 4 * BOOST_DB_CELL, "four cells: a game's six reach MP4 as four");
	levels_look(OSDBAR_BRIGHT, &l);
	ck(l.ncells == BOOST_BRIGHT_CELLS || l.ncells == 0, "four cells: the brightness's own three");
	vol_cells = 0;

	/* ---- the tap and the pop (src/boost.h's boost_tap, boost_pops) ---- */

	/* on the home with nothing heard: a pop each step at the level the
	 * device has by then, a tap on the step that lands on the top */
	heard = false;
	start(PLAT_VOL_MAX - 3, 0);
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(pops == 3 && pop_vol[0] == PLAT_VOL_MAX - 2 && pop_vol[2] == PLAT_VOL_MAX,
	   "three steps up on the home: three pops, each at the level the device has by then");
	ck(pop_db[0] == 0 && pop_db[2] == 0, "  ...with no gain: nothing heard, the menus' sounds are never boosted");
	ck(buzzes == 1 && buzz_ms == DS_MS_ARM_TAP && buzz_scale > 0.59f && buzz_scale < 0.61f,
	   "  ...and one tap, on the step that lands on the top: the arm-tap at Rumble's level");
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(pops == 3 && buzzes == 1, "presses while already at the top: no pop, no tap");
	hold(IN_VOLUP, 2000, BOOST_HIDE);
	ck(pops == 3 && buzzes == 1, "  ...nor a key held there");
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 2 && pops == 5, "down and up again: it lands on the top again, a tap; a pop each step");

	/* to 0: a pop on the way, none at 0 */
	start(2, 0);
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLDN, BOOST_HIDE);
	press(IN_VOLDN, BOOST_HIDE);
	ck(vol == 0 && pops == 1 && pop_vol[0] == 1, "down to 0: a pop at 1, none at 0 (silence) or for a press there");

	/* MP4 heard: the top taps, the opening taps, each cell pops 3 dB louder */
	heard = true;
	start(PLAT_VOL_MAX - 1, 0);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 1 && pops == 1 && pop_db[0] == 0, "MP4 heard: the step to the top taps and pops with no gain");
	for (int i = 0; i < BOOST_TAPS; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && buzzes == 2 && pops == 2 && pop_db[1] == BOOST_DB_CELL,
	   "  ...two presses on the top charge with neither; the third opens it: a tap and a pop at +3 dB");
	press(IN_VOLUP, BOOST_HIDE);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 2 && pops == 4 && pop_db[3] == 3 * BOOST_DB_CELL, "  ...each cell after it pops, +9 dB at the third, with no tap");
	press(IN_VOLDN, BOOST_HIDE);
	ck(pops == 5 && pop_db[4] == 2 * BOOST_DB_CELL, "  ...a cell emptied pops at +6 dB");
	start(PLAT_VOL_MAX, 0);
	hold(IN_VOLUP, BOOST_HOLD_MS + 100, BOOST_OPEN);
	ck(levels_boost(OSDBAR_VOLUME) == 1 && buzzes == 1 && pops == 1 && pop_db[0] == BOOST_DB_CELL,
	   "VOL+ held a second on the top opens it: one tap, one pop at +3 dB");

	/* a kept boost in the menus with nothing heard: no gain in the pop */
	heard = false;
	start(PLAT_VOL_MAX, 3);
	press(IN_VOLDN, BOOST_HIDE);
	ck(pops == 1 && pop_db[0] == 0 && pop_vol[0] == PLAT_VOL_MAX - 1,
	   "a kept boost folded in the menus: the pop at the step below, no gain");

	/* Rumble Off: no tap; the pop is not the motor's */
	rumble_now = RUMBLE_OFF;
	start(PLAT_VOL_MAX - 1, 0);
	press(IN_VOLUP, BOOST_HIDE);
	ck(buzzes == 0 && pops == 1, "Rumble Off: no tap at the top, the pop still");
	rumble_now = RUMBLE_MEDIUM;

	/* never the brightness's pop; its top taps */
	start(PLAT_VOL_MAX, 0);
	bri = PLAT_BRIGHT_MAX - 1;
	levels_init();
	press(IN_BRIGHTUP, BOOST_HIDE);
	ck(bri == PLAT_BRIGHT_MAX && pops == 0 && buzzes == 1, "the brightness's step to its top: a tap, no pop");
	press(IN_BRIGHTDN, BOOST_HIDE);
	ck(pops == 0, "  ...its steps never pop");

	tile();

	setenv("ZYPEROS_LOCAL_LEVELS", "1", 1);
	heard = false;
	start(PLAT_VOL_MAX, 6);
	ck(!mp4_gain && !port_gain && !levels_boost(OSDBAR_VOLUME), "local red never resumes at boot");
	hold(IN_VOLUP, BOOST_HOLD_MS + 200, BOOST_FILL);
	ck(!levels_boost(OSDBAR_VOLUME), "a locked player cannot open red");
	tile_hold(IN_RIGHT, BOOST_HOLD_MS + 300, OSDBAR_VOLUME);
	bool local_ok = true;
	for (int step = 1; step <= 20; step++) {
		if (step > 1) press(IN_VOLUP, BOOST_HIDE);
		idle(BOOST_HIDE, 300);
		l = look();
		local_ok &= vol == PLAT_VOL_MAX && !kept_boost[0] && mp4_gain == local_value(step) && port_gain == local_value(step) && menu_steps == step &&
		            levels_boost(OSDBAR_VOLUME) == step && l.ncells == 6;
		for (int j = 0; j < 6; j++)
			local_ok &= fabsf(l.fill[j] - clampi(6 * step - 20 * j, 0, 20) / 20.0f) < 0.001f;
	}
	ck(local_ok, "local playback uses twenty steps across six visible cells");
	levels_output_changed();
	ck(!mp4_gain && !port_gain && !levels_boost(OSDBAR_VOLUME), "jack resets local red");
	for (int i = 0; i < 3; ++i) press(IN_VOLUP, BOOST_HIDE);
	ck(mp4_gain == local_value(1) && port_gain == local_value(1), "three presses at Home open the first local step");
	levels_game_boost(OSDBAR_VOLUME, 20);
	ck(mp4_gain == local_value(20), "MP4 follows the game's full red range");

	levels_external(true);
	ck(!mp4_gain && !port_gain && !menu_steps, "local red clears on a USB DAC");
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_HIDE);
	ck(!mp4_gain, "the DAC has no boost at Home");
	heard = true;
	for (int i = 0; i < 3; i++) press(IN_VOLUP, BOOST_OPEN);
	for (int i = 1; i <= 6; i++) {
		if (i > 1) press(IN_VOLUP, BOOST_OPEN);
		ck(mp4_gain == 3*i && port_gain == 3*i && !menu_steps && levels_boost(OSDBAR_VOLUME) == i,
		   "DAC cells still apply 3 dB each");
	}
	levels_external(false);
	ck(!mp4_gain && !port_gain && !levels_boost(OSDBAR_VOLUME), "DAC gain never reaches the speaker");
	unsetenv("ZYPEROS_LOCAL_LEVELS");

	if (fails) { printf("levels: %d FAILED\n", fails); return 1; }
	printf("levels: ok\n");
	return 0;
}
