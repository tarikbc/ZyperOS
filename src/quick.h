/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_QUICK_H
#define ZYPEROS_QUICK_H

/* Quick Settings: SELECT or MENU in the first menu pulls a sheet down, with
 * the song, the two levels and one tile for everything one press switches
 * (DESIGN.md 11.99). A tile is a second door, never a second setting: it
 * reads and writes the same value as its row in MENU, and X (Details) opens
 * that row's page.
 *
 * THE TABLE. Every tile is one quick_tile: whether this handheld has it now,
 * what it shows, what A does, and its page. The sheet (src/quick.c) knows
 * nothing of Wi-Fi or lights: it asks the table. A tile's code lives with
 * the thing it switches, so a new tile is a row here and one struct in its
 * own file, and no file of the sheet changes:
 *
 *     src/quick_tiles.c    the song, the levels, Game Volume, Night Mode, Rumble,
 *                          Mute, LED Lights, Record Screen, Lock Screen,
 *                          Power Off, Appearance, Auto Off, Player 2
 *     src/quick_usb.c      the unified USB menu
 *     src/quick_radio.c    Wi-Fi, Network, Bluetooth, USB Cable, File Transfer,
 *                          Private Network, Share Games, Share Screen, SSH
 *
 * Screen Colors and Screensaver have a place of their own on the sheet
 * (src/quick_layout.h) and no tile yet.
 *
 * NOTHING BLOCKS. `state` runs every frame the sheet is open, `has` once a
 * second and `press` on the launcher's loop, on a handheld that has 16.6 ms
 * for the whole frame. `state` and `has` read values the launcher already
 * holds: no file, no program, no ioctl, nothing of the card. `press` may
 * write a setting as its row in MENU does; it never waits for a radio, a
 * file on the network or another program. A tile whose work takes time starts it,
 * answers QUICK_BUSY from then on, and the sheet steps its mark; a press on
 * a busy tile is denied by the sheet and never reaches `press`. */

#include <stdbool.h>
#include <stdio.h>

#include "app.h"
#include "confirmq.h"
#include "i18n.h"
#include "osdbar.h"
#include "panel.h"
#include "quick_layout.h"

/* A word of a state's line, as the sheet draws it: its width in units
 * (src/quick_draw.c) */
int quick_word_w(const char *s);

/* Where the sheet is open: what stands under it decides which tiles show
 * (Player 2 over a game alone) and what some do (the Private Network rests
 * in a game) */
typedef enum {
	QUICK_AT_HOME,      /* the home, a shelf, a page of MENU, an app */
	QUICK_OVER_GAME,    /* a game Diatom runs, paused as the in-game menu pauses it */
	QUICK_OVER_PORT     /* a port or PICO-8, stopped as its menu stops it */
} quick_where;

typedef enum {
	QUICK_KIND_SONG,
	QUICK_KIND_LEVEL,    /* Left and Right step it at once; no A */
	QUICK_KIND_SWITCH,   /* on or off: the mark stands in a square, solid when on */
	QUICK_KIND_VALUE,    /* A goes to the next value; the mark is bare */
	QUICK_KIND_ACTION    /* A does it, or opens its page; the mark is bare */
} quick_kind;

typedef enum {
	QUICK_OFF,
	QUICK_ON,
	QUICK_BUSY,          /* turning on or off, connecting: the mark steps */
	QUICK_FAILED,        /* the last try failed: `line` says why, in the warning's color */
	QUICK_UNSET          /* not set up yet (no account): no switch, A opens the page */
} quick_phase;

/* What a tile shows this frame. `state` fills it; the sheet zeroes it first. */
typedef struct {
	quick_phase phase;
	/* The line beside or under the name: a T() string or `buf`; NULL none.
	 * Off, Connected, a network's name, a time, a preset. */
	const char *line;
	/* `line` names a network, an account or an address: the sheet draws it
	 * through private_name() (src/private.h), so a recording of the whole
	 * screen and a share never show it */
	bool line_private;
	/* A level's: 0 to `max`, and the boost past the top as it is now, in the
	 * look's own words (src/osdbar.h) */
	int level, max;
	osdbar_look bar;
	/* The mark's step, where the mark has steps (the sprite's -0 -1 -2
	 * files): Wi-Fi's strength 1 to 3, the sun's and the speaker's 0 to 2.
	 * While QUICK_BUSY the sheet steps the mark itself. */
	int mark_step;
	/* A recording's or a share's running time in seconds; -1 none */
	int seconds;
	char buf[128];      /* room for MP4's entire mu_now.title, including its terminator */
} quick_state;

/* The line that says `who`: a network, a headset, an address. Every tile with
 * one has it from here, a picture's too (quick_made), so none has the name
 * without its mark, and a picture of one shows whether the mark holds */
static inline void quick_line_who(quick_state *st, const char *who)
{
	snprintf(st->buf, sizeof st->buf, "%s", who);
	st->line = st->buf;
	st->line_private = true;
}

/* What a press did, for the sheet's sound and its next frame */
typedef enum {
	QUICK_DONE,          /* switched, or begun: the tile dips, the tick plays */
	QUICK_DENIED,        /* cannot now: deny plays, nothing moves */
	QUICK_ASK,           /* ask first: the sheet shows `ask`'s question, the cursor on Cancel */
	QUICK_PAGE,          /* the tile ran a page itself; the sheet is gone when it returns */
	QUICK_PANEL,         /* the tile ran a question of its own over the sheet (power_ask) and
	                      * the answer was no: the sheet stays, drawn again */
	QUICK_LEAVE          /* the sheet goes up at once, then `after` runs with no sheet on the screen */
} quick_result;

/* A question before a press takes effect (Wi-Fi off while File Transfer
 * runs over it): one of src/confirmq.h's, whose left answer is Cancel, with
 * its words as cq_text gives them. The sheet asks it over itself, the
 * cursor on Cancel. A name of a network, an account or an address in the
 * words is the tile's to put through private_name() (src/private.h). */
typedef struct {
	cq_id id;
	char text[768];  /* several services can lose the same radio */
} quick_question;

typedef struct quick_tile {
	quick_id id;
	quick_kind kind;
	/* The name, as its row in MENU has it. `name_now`, where it is not
	 * NULL, gives another for this moment ("File Transfer" with no Wi-Fi):
	 * a T() string, never a network's, an account's or a device's name,
	 * which belong in the state's `line` with `line_private`. */
	str_id name;
	const char *(*name_now)(app *a);
	/* The mark: a sprite of design/pixel/marks without its step ("wifi",
	 * "sun", "night", "lights") */
	const char *mark;
	/* The words its state's line can be, whole in every language, as string ids ending with
	 * S_COUNT: its place is made for the longest of them, so the tile
	 * stands where it is when its state changes. NULL: the line is
	 * measured as it is now. A name (`line_private`) is never listed. */
	const str_id *says;
	/* ...and where they are made and not strings (Auto Off's times): the
	 * longest of them in units, measured with quick_word_w. NULL none. */
	int (*says_w)(app *a);
	/* A line of its state that says two things at once ("Phone ·
	 * Connected"), at its longest, in units. Its tile has a wide place for
	 * it, and where that is still too narrow the line slides while the
	 * cursor is on the tile, as a name does. NULL none. */
	int (*slides_w)(app *a);
	bool beside;         /* a level in the row of the level before it (src/quick_layout.h) */
	bool hidden_first;   /* not on a new card: Edit shows it */

	/* Whether this handheld has it NOW, where the sheet is open: the part
	 * is there (the adapter is in), the feature is built for it, Developer
	 * Mode is unlocked. False: no tile, and the others close up. Asked as
	 * the sheet opens and once a second while it is open. Never NULL. */
	bool (*has)(app *a, quick_where where);
	/* What it shows this frame. Never NULL, never blocks. */
	void (*state)(app *a, quick_where where, quick_state *out);
	/* A. NULL for a level. */
	quick_result (*press)(app *a, quick_where where);
	/* After QUICK_ASK: the question, and the press once it is answered yes */
	void (*ask)(app *a, quick_where where, quick_question *out);
	quick_result (*confirmed)(app *a, quick_where where);
	/* After QUICK_LEAVE: what runs once the sheet has left the screen (a
	 * recording starts with no sheet in its first frame; the lock) */
	void (*after)(app *a, quick_where where);
	/* Left (-1) and Right (+1) on a level; `held` for a repeat. False at an
	 * end: the edge sound, once. NULL for all but levels. */
	bool (*step)(app *a, int dir, bool held);
	/* X, Details: the row's page in MENU, opened over the sheet's place;
	 * the sheet is gone when it returns. NULL: X is denied. */
	void (*details)(app *a, quick_where where);
	/* That page knows a paused game: it is drawn over the game, POWER on it
	 * stops the game first, and B is the sheet again (sheet_over,
	 * src/sheetdoor.h). False, as a tile that says nothing is: over a game
	 * the tile has no page (quick_page_of). */
	bool page_over_game;
	/* Y on the song: Play and Pause. NULL elsewhere. */
	quick_result (*second)(app *a, quick_where where);
} quick_tile;

/* X on `t` where the sheet is open: its page, or NULL for none there. The one
 * place that says so; nobody reads `details` past it. */
static inline void (*quick_page_of(const quick_tile *t, quick_where where))(app *a, quick_where where)
{
	return where == QUICK_AT_HOME || t->page_over_game ? t->details : NULL;
}

/* The table, by quick_id; an entry is NULL until its file is in the build */
extern const quick_tile *const quick_tiles[QUICK_TILES];

/* src/quick_tiles.c */
extern const quick_tile quick_tile_song, quick_tile_brightness, quick_tile_volume, quick_tile_night,
       quick_tile_rumble, quick_tile_mute, quick_tile_lights, quick_tile_lock, quick_tile_power, quick_tile_appearance,
       quick_tile_auto_off, quick_tile_record, quick_tile_player2, quick_tile_gamevol;
/* Game Volume's state at a level: its own, and a picture's */
void quick_gamevol_at(int level, quick_state *out);
/* src/quick_usb.c */
const quick_tile *quick_connection_tile(void);
/* src/quick_radio.c */
extern const quick_tile quick_tile_wifi, quick_tile_bluetooth, quick_tile_transfer, quick_tile_ssh, quick_tile_cable,
       quick_tile_network, quick_tile_wifi_info, quick_tile_share_games, quick_tile_share_screen;

/* THE DOOR. Open the sheet over what is on the screen and run it until it
 * closes (B, SELECT, MENU, a tile that leaves). The caller draws the
 * screen under it; the sheet takes a still of it, dims it, and gives the screen
 * back as it was. Over a game and a port the caller has paused it first, as
 * for its own menu. Returns false if it did not open (no tile at all). */
bool quick_open(app *a, quick_where where);
/* Whether the sheet is on the screen: a hotkey's and the screenshot's ask */
bool quick_is_open(void);
/* The opening key above the first menu and B below its panel. */
void quick_menu_hint(app *a, float alpha, bool paused);
/* The sheet as what stands behind a question a tile asks over it
 * (power_ask's `over`): the sheet at rest under the question's scrim. NULL
 * while the sheet is not open. */
const menu_style *quick_over(void);
/* Open it at the home's next pass, with no key: desk mode's word (tools/desk
 * quick) and a check's. quick_asked reads the ask and clears it. */
void quick_ask(void);
bool quick_asked(void);
/* SELECT opens the sheet (the door's word, once): from then on the still
 * home makes the first frame of an opening ahead (quick_warm). While no key
 * opens it, nothing is made ahead and nothing is kept for it. */
void quick_door(bool open);
/* How often the sheet came on the screen, a tile's own page left for it
 * included: a tile's state that costs a read keeps what it read for one of
 * these, and reads again after its own press. */
unsigned quick_opened(void);
/* THE LESSON'S PICTURE. The sheet's first page as a small still in `stage`,
 * over what the caller drew there, `down` of its way down (0 above the
 * screen, 1 at rest): for the tutorial and a guide's picture. The tiles'
 * states are made up, on the handheld's own layout. No song, no network
 * name and no question to the hardware. Not while the sheet is open. */
void quick_scene(app *a, SDL_Rect stage, float down);
/* What a picture of the sheet says in place of the answers of the computer
 * it is taken on, which has no radio and plays nothing: the radios' tiles
 * say what the top bar's marks say (--status), so the two never speak
 * against each other. A shot's alone: no launcher a player starts reads it,
 * and the tiles are drawn by the code that draws a player's. */
typedef struct {
	bool game;              /* over a paused game: the tiles that place has */
	int  wifi;              /* --status's Wi-Fi: under 0 as the computer says, 0 on and not
	                         * connected, 1 to 3 connected at that strength */
	bool no_wifi;           /* no Wi-Fi in the handheld, or its adapter is out */
	bool bt;                /* --status's bt: Bluetooth on */
	const char *net;        /* the connected network's name; NULL none, and the tile says On */
	const char *headset;    /* the connected headset's; NULL none, and the tile says On */
	void (*under)(app *a);  /* what stands under the sheet; NULL the home */
	int  down;              /* how far down the sheet is, in hundredths, for a frame of its way; 0 at rest */
	int  usb;               /* accessory power: positive on, negative off, zero live */
	int  turning;           /* both radios on their way: over 0 on, under 0 off; 0 at rest */
	int  level;             /* the level the cursor stands on (OSDBAR_VOLUME, OSDBAR_BRIGHT); 0 the page's first tile */
	bool over_menu;         /* opened over a menu with MENU: both ways back at the foot */
	bool split;             /* a song plays over the game: show Game Volume */
	int  game_volume;       /* ...at this level */
	const char *from, *to;  /* the cursor on its way from one tile of the page to another, by quick_id_word; NULL at rest */
	const char *on;         /* the cursor at rest on this tile, on whatever page it is; NULL as above */
	bool paced;             /* and say on stderr how often the sheet is drawn while it stands (tools/quick-slide-check.py) */
	int  way;               /* ...and how far on it, in hundredths of its time */
} quick_made;
/* --quick N: the sheet at rest on its page N (the last one for a larger N),
 * the cursor on its opening tile, drawn into the frame as a shot takes
 * it; over the home with the computer's own states for no `made`. False with
 * no tile. */
bool quick_shot(app *a, int page, const quick_made *made);
/* --quick-fit: in each language, the tiles this handheld has (at home, as
 * a new card has them and with the two that only fill a row placed for
 * sure; and over a game) and every tile of the build, as the sheet places
 * them on this handheld's canvas, a line a tile on stderr; no name and no
 * state's word may be cut (tools/quick-fit-check.py holds each line).
 * `red` makes every name too long for any place: the check's proof that it
 * sees a cut one. */
void quick_fit_report(app *a, bool red);
/* Every texture of the sheet goes: the renderer is about to (beside
 * ui_quit) */
void quick_forget(void);
/* What the first frame of an opening shows, made while the home stands
 * still, so the frame of the press makes none of it: one texture a call,
 * again after the theme, the language, a state or the clock's minute
 * changed, and a look once a second when nothing did. True while more are
 * to make: the caller's next pass comes at once. */
bool quick_warm(app *a);

/* WHAT THE SHEET EXPECTS FROM OTHER FILES. A function is declared here
 * until its owner's header has it, with these words; then it leaves this
 * list. What already has a header:
 *
 *   src/menukeys_screen.h   mk_lock_now(): the lock of MENU+L2 at the next
 *                           frame; called in `after`, with the sheet gone
 *   src/lightsdark.h        side_lights_dark_can() (the tile's `has`),
 *                           side_lights_dark(), side_lights_dark_set()
 *   src/powerask.h          power_ask(): the question and POWER's own way off
 *   src/osdbar.h            osdbar_render_tile(), osdbar_cell(): a level's
 *                           pill as the keys' pill draws it
 *   src/btjob.h, bt_run.h   bt_turn_now(), bt_turn(): Bluetooth's one state and
 *                           a turn that returns at once */

#endif
