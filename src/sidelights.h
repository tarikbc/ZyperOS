/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SIDELIGHTS_H
#define ZYPEROS_SIDELIGHTS_H

#include <stdbool.h>
#include <stddef.h>

/* MENU > Side Lights, on a device with lights of its own that plastron's
 * gauge drives (plat_side_light_parts: the GKD Pixel 2's four, the Brick's
 * LEDs as four, the R36S's one light that is red or green). A page of six
 * switches, fewer where the lights cannot show a part (the R36S: four), each
 * part of what they show on its own
 * (My picks in the side lights lab, 2026-11-06; DESIGN.md 11.27):
 *
 *   Charging Bar           a bar filling on the cable, still when full and
 *                          at the charge limit
 *   Low Battery            the red flash: under 10% once every 5 s, under 5%
 *                          twice every 2 s
 *   Battery Level          the level all the time, still, the picture L2+R2
 *                          flashes, under everything else; off the cable, and
 *                          on it with the bar off. Off to start (from my test
 *                          of 1.0.6, 2026-11-17)
 *   Volume and Brightness  the level on the lights while it changes, eight
 *                          steps, a blinking light for a half
 *   Files and Covers       a wave while files move to or from the card
 *                          (Flash Drive, File Transfer's page), and a climb
 *                          when a File Transfer batch or a Scraper run
 *                          finishes: one row for both (my pick in the
 *                          transfer lights lab, 2026-11-13)
 *   Achievements           a sparkle when one unlocks
 *
 * Every part but Battery Level on for a new card and for one that said Auto;
 * Battery Level is on only once the line names it. L2+R2 flashes the
 * level in all four in every setting: it is a press made on purpose (
 * 2026-11-05). The Pixel 2's lights are on or off, nothing between (GPIO
 * pins, no PWM), so there is no brightness to offer there; RGB lights have a
 * color, an effect and a brightness of their own (below).
 *
 * The setting is a line in a file the gauge reads (plat_side_lights), not a
 * row in the database: the gauge starts long before the launcher and reads it
 * at boot, and one place to keep it means nothing to keep in step. The line
 * starts with one of the four words the gauge knew before the parts (auto,
 * charging, low, off: the bar and the red flash), then a word for each newer
 * part, "level" for on and "-level" for off; a newer part the line does not
 * name is on after auto and off after the others, but for "battery", off
 * unless named. So an older gauge still reads the battery's parts right (and
 * leaves the word it does not know), and a card set to Charging, Low Battery
 * or Off before keeps what it said. plastron's gauge reads it the same way
 * (package/gauge/src/lights.c, lights_parse): a change here is a change there.
 *
 * Pure but for side_lights_say_to's one write, so tools/menu-check.c and
 * tools/sidelights-check.c hold it all without a device. */
typedef enum {
	LP_BAR,
	LP_LOW,
	LP_LEVEL,
	LP_DONE,
	LP_CHEER,
	LP_BATTERY,   /* the last bit, whatever its row's place on the page */
	LP_COUNT
} side_light_part;

/* The parts that are on, a bit each (1u << LP_BAR ...). LIGHTS_DEFAULT is a
 * new card's: every part but Battery Level. */
typedef unsigned side_lights;
#define LIGHTS_ALL ((1u << LP_COUNT) - 1)
#define LIGHTS_DEFAULT (LIGHTS_ALL & ~(1u << LP_BATTERY))

/* The setting's line, and back. NULL, empty or unknown first words read as
 * auto, which is LIGHTS_DEFAULT. A line is at most SIDE_LIGHTS_LINE_MAX - 1
 * bytes, the rest words (below) with every one of them said included. */
#define SIDE_LIGHTS_LINE_MAX 192
side_lights side_lights_parse(const char *text);
void side_lights_line(side_lights on, char *out, size_t cap);

/* A part's row on the page, and the page's row in MENU: "All on", "3 on",
 * "Off", counting the parts the device's lights show (`parts`,
 * plat_side_light_parts) and no other. All on is every one of them on,
 * Battery Level too where it is one. */
const char *side_lights_part_name(side_light_part p);
const char *side_lights_value(side_lights on, side_lights parts, char *buf, size_t cap);

static inline bool side_lights_has(side_lights on, side_light_part p) { return (on >> p) & 1u; }
static inline side_lights side_lights_flip(side_lights on, side_light_part p) { return on ^ (1u << p); }

/* ---- RGB lights at rest ------------------------------------------------------
 *
 * Where the lights are RGB LEDs the gauge writes as one frame (the profile's
 * rgb_lights: the TrimUI Brick's, Brick Pro's and Smart Pro's 23), LED
 * Lights' page has four more things under its parts (DESIGN.md 11.27): the
 * colour the lights show at rest, when they have nothing else to say;
 * its Effect, Off (as it ships: dark at rest, as before), Steady or
 * Breathe; Brightness, Low, Medium (as it ships: the level the lights
 * always had) or High, for every light, the parts' too; and each zone on or
 * off where the profile names zones (the Smart Pro's centre light and its
 * two stick rings; the Brick Pro's top lights, two stick rings and the LEDs
 * off its face), for the colour at rest alone. A part shows over the
 * colour in its own colours, as it always did.
 *
 * Kept in the same side_lights, above the parts' bits, so every device's
 * plat_side_lights and plat_side_lights_set carry them with no change, and
 * written on the same line as words an older gauge leaves alone: "rest=",
 * "color=" (Theme Accent or an accent's id, the row's), "rgb=" (the colour
 * itself, as the gauge cannot know the theme), "glow=" and "unlit=" (the
 * zones turned off, by the words the board's gauge file and the profile
 * share). A setting at its defaults writes none of them, so its line is
 * the line it always was. */
typedef enum { SL_REST_OFF, SL_REST_STEADY, SL_REST_BREATHE, SL_REST_EFFECTS } side_rest_effect;
typedef enum { SL_GLOW_LOW, SL_GLOW_MEDIUM, SL_GLOW_HIGH, SL_GLOW_LEVELS } side_glow;
/* Color's choices: the theme's accent, then each accent of DS_ACCENT */
#define SIDE_COLOR_ACCENT 0
#define SIDE_ZONES_MAX 4

typedef struct {
	side_rest_effect effect;
	int color;         /* SIDE_COLOR_ACCENT, or 1 + an accent's place in DS_ACCENT */
	side_glow glow;
	unsigned unlit;    /* the zones turned off, a bit each in the profile's order */
} side_rest;

#define SIDE_REST_DEFAULT ((side_rest){ SL_REST_OFF, SIDE_COLOR_ACCENT, SL_GLOW_MEDIUM, 0 })

/* The rest settings in a side_lights, and a side_lights with them */
side_rest side_rest_of(side_lights on);
side_lights side_rest_put(side_lights on, side_rest r);
/* The parts' bits alone */
static inline side_lights side_lights_parts(side_lights on) { return on & LIGHTS_ALL; }

/* What the line needs that the setting does not hold: the theme's accent
 * now, 0xRRGGBB, for Theme Accent; and the device's zones' words, in its
 * profile's order, NULL-ended (NULL: none). The launcher says both before
 * it reads or writes the setting (lights_rest_env). */
void side_lights_env(unsigned accent_rgb, const char *const *zone_words);

/* The colour a Color choice shows, 0xRRGGBB: the accent's, or the theme's
 * for SIDE_COLOR_ACCENT */
unsigned side_rest_rgb(int color);
/* A Color choice's words: "accent", or the accent's id */
const char *side_rest_color_id(int color);
/* The choices' names in the language that is on: Theme Accent or the
 * accent's (Theme's own names), Off, Steady or Breathe, and what each
 * Effect does for its list's note; Low, Medium or High, and Brightness's
 * one note */
const char *side_rest_color_name(int color);
const char *side_rest_effect_name(side_rest_effect e);
const char *side_rest_effect_note(side_rest_effect e);
const char *side_glow_name(side_glow g);
const char *side_glow_note(void);

/* ---- one light ----------------------------------------------------------------
 *
 * Where the lights are one LED that shows one colour while its line is high
 * and another while it is low, never dark (the R36S's red and green, gpio2
 * PB5), and the board's device tree names both on that LED's node
 * (led-high-color, led-low-color, as two stock R36S trees name them),
 * LED Lights' page has, under its parts and a rule, Color: the colour the
 * light shows at rest, the low one as it ships or the high one, as the
 * stock firmware's "Change LED to Red/Green" scripts set it (DESIGN.md
 * 11.27). Each part then shows in the other colour (plastron's gauge,
 * lights_one).
 *
 * Some boards of the family have a light that can go dark, on lines of its
 * own: their trees say so on the same node (led-goes-dark), and Color has
 * Off too. The R36 Ultra's names red and blue: Blue as it ships, Red, Off.
 * The clones' names red alone: Off as it ships, Red. The Y3506's names blue
 * alone, as its red line is not known to light anything: Blue as it ships,
 * Off. With Off every part shows as it always does, and the light is dark
 * when none has anything to say.
 *
 * Kept in two bits above the rest settings, written as "one=red" (the light
 * lit: the gauge's LED is red:status, lit red) or "one=off" only when it is
 * one of them, so a card that never had it keeps the line it had. A gauge
 * from before Off reads "one=off" as the low colour.
 *
 * The low colour differs by board (the R36S's is green on some, blue on
 * others) and nothing on the board tells which, so the tree may name two:
 * the R36S tree names "green", "blue", and a board's overlay its own
 * (r36s-boot.txt's zy_light=, which ZyperOS Installer writes for a board
 * whose colour is known). Two are named as one or the other ("Green or
 * Blue"), never as one of them. */
typedef struct {
	int high, low;   /* each a Color choice: 1 + an accent's place in DS_ACCENT; one is 0 where the
	                  * tree names the other alone (dark) */
	int low_or;      /* the other colour it may have low where the board's is not known, else 0 */
	bool dark;       /* it can go dark: Off */
} side_one;

/* The light at rest, in the order Right goes through them */
typedef enum { SL_ONE_LOW, SL_ONE_HIGH, SL_ONE_DARK, SL_ONE_RESTS } side_one_rest;
side_one_rest side_one_of(side_lights on);
side_lights side_one_put(side_lights on, side_one_rest r);

/* The rests `c`'s light can have, into `out`: how many */
int side_one_choices(side_one c, side_one_rest out[SL_ONE_RESTS]);
/* The one it has: the setting's, or as it ships where the light cannot have
 * that (a card from another board), as the gauge shows it: its low colour,
 * or dark where it has none */
side_one_rest side_one_now(side_one c, side_lights on);
/* The setting with the light's next rest (d 1) or the one before (d -1),
 * round what it can show; as it was where it can show none */
side_lights side_one_step(side_one c, side_lights on, int d);

/* The light's colours, as the tree names them: the first LED in
 * <root>/sys/class/leds whose device's node (its of_node, gpio-leds' node)
 * has a child naming one colour high and one low, or two low that are green
 * and blue (the R36S's pair), each an accent's id (DESIGN.md 3.5: "red",
 * "green", "blue"), none of them the high one; or one of the two alone on a
 * light that goes dark.
 * False where no LED's node names such colours: no Color row. `root` NULL
 * or "" is the handheld's own; a computer's checks and shots give a tree
 * of stand-ins. */
bool side_one_read(const char *root, side_one *out);

/* A rest's name for Color's value: the high colour's, the low one's, or
 * "Green or Blue" where two are named, or Off */
const char *side_one_name(side_one c, side_one_rest r);

/* ---- what the launcher tells the gauge --------------------------------------
 *
 * Beside the setting, the launcher sends plastron's gauge one line for each
 * thing worth a glance (package/gauge/src/lights.h, lights_line), on its FIFO.
 * The gauge decides what shows, by the setting and what else is lit; the
 * launcher only says what happened, and never waits to be heard. */
#define SIDE_LIGHTS_FIFO "/run/gauge"

#define SIDE_LIGHTS_DONE     "done"     /* a File Transfer batch or a Scraper run finished */
#define SIDE_LIGHTS_CHEER    "cheer"    /* an achievement unlocked */
/* The FN switch on Lights Off (src/fnswitch.h): every light dark while the
 * switch holds it, but MENU's previews and L2+R2, which are asked for; a
 * state the gauge keeps until told otherwise, so it is said at the start
 * and at each flip. An older gauge leaves both lines alone. */
#define SIDE_LIGHTS_DARK_ON  "dark on"
#define SIDE_LIGHTS_DARK_OFF "dark off"

/* "level volume 12 20" or "level brightness 3 11": the level as it changes,
 * val of max. snprintf's answer. */
int side_lights_level_line(char *out, size_t cap, bool volume, int val, int max);

/* One line into `fifo`, never waiting: false when no gauge reads it (ENXIO:
 * none running, or one too old for the FIFO), when its buffer is full, or
 * when anything else goes wrong, and nothing is kept for later - these are
 * glances. A gauge that dies between the open and the write raises SIGPIPE,
 * which is caught here rather than ending the caller. */
bool side_lights_say_to(const char *fifo, const char *line);

/* While a Board Test runs (src/boardtest_screen.c) the lights are its own:
 * a glance (a level, done, cheer) would light over what the player is asked
 * about, so say_to sends none and answers false. The two lines that are
 * states, the FN switch's dark and File Transfer's move, are kept instead,
 * and the last of each is said as the hold ends. */
void side_lights_hold(bool on);

/* File Transfer's batches, for SIDE_LIGHTS_DONE: true once, when files were
 * arriving and none has for SIDE_LIGHTS_BATCH_MS. The page sends a batch one
 * file after another with a moment between them, so the end of one file is
 * not yet the end of the batch. */
#define SIDE_LIGHTS_BATCH_MS 2000u
typedef struct { bool moved; unsigned last; } side_lights_batch;
bool side_lights_batch_done(side_lights_batch *b, bool arriving, unsigned now_ms);

/* Files moving: the gauge's wave while files go to or from the card (my
 * picks in the transfer lights lab, 2026-11-13; DESIGN.md 11.27), part of
 * Files and Covers. "move IN OUT", bytes a second coming in to the card and
 * going out of it, as package/gauge/src/lights.h reads it; "move 0 0" when
 * they stop. snprintf's answer. Flash Drive's usbdrive sends the same line
 * (its drivestat.h, dst_lights_line). */
int side_lights_move_line(char *out, size_t cap, unsigned long long in_bps, unsigned long long out_bps);

/* File Transfer's page, a frame at a time: the bytes of files arriving (in)
 * and going (out) since the last frame. A line at most every
 * SIDE_LIGHTS_MOVE_MS while they move, their speed over that time; and
 * "move 0 0" once SIDE_LIGHTS_MOVE_IDLE_MS after the last of them, so a
 * pause between two files of a batch keeps the wave (the gauge holds it
 * 1.5 s past a line). True with the line in `line` when the gauge is to
 * hear one. */
#define SIDE_LIGHTS_MOVE_MS      500u
#define SIDE_LIGHTS_MOVE_IDLE_MS 1000u
typedef struct {
	bool started, on;             /* on: the gauge was told files move */
	unsigned at, moved;           /* the window's start; the last bytes */
	unsigned long long in, out;   /* bytes in the window */
	bool up_was, send_was;        /* side_lights_move_files: the last frame's */
} side_lights_move;
bool side_lights_move_step(side_lights_move *m, unsigned long long in, unsigned long long out,
                           unsigned now_ms, char *line, size_t cap);

/* The same from the server's own counts (hare_stats): the bytes in count
 * only while an upload is on its way, the bytes out only while a download
 * is, so the page itself, its covers and its lists, which a browser loads
 * too, are not a transfer. Or was, the frame before: a file's last bytes
 * land in the poll that ends it. */
bool side_lights_move_files(side_lights_move *m, int uploads, int sends, unsigned long long in,
                            unsigned long long out, unsigned now_ms, char *line, size_t cap);

/* The page closing: "move 0 0" now if the gauge was told files move, and
 * the state as new. True with the line when there is one to say. */
bool side_lights_move_end(side_lights_move *m, char *line, size_t cap);

/* MENU > Side Lights: the row under the cursor played on the lights, On or
 * Off, for as long as the cursor stays on it; the gauge loops it
 * (package/gauge/src/lights.h, "preview bar" to "preview battery"). Said again
 * every SIDE_LIGHTS_PREVIEW_MS, as the gauge keeps a preview 2.5 s past its
 * last line; another row at once; "preview off" as the page closes. */
#define SIDE_LIGHTS_PREVIEW_MS 1000u
typedef struct { bool on; int part; unsigned at; char said[40]; } side_lights_preview;

/* One pass of the page, with the part under the cursor (not a part: none).
 * True with the line in `line` when the gauge is to hear one. */
bool side_lights_preview_step(side_lights_preview *p, side_light_part part, unsigned now_ms,
                              char *line, size_t cap);

/* The page closing: "preview off" if a preview was said, and the state as
 * new. True with the line when there is one to say. */
bool side_lights_preview_end(side_lights_preview *p, char *line, size_t cap);

/* MENU > LED Lights: the rows under the cursor that are the look at rest
 * (Color, Effect, Brightness, a zone) preview it as `r` would make it
 * ("preview rest RRGGBB EFFECT GLOW"), said again every
 * SIDE_LIGHTS_PREVIEW_MS and at once when it changes; the gauge keeps it
 * as it keeps a part's. True with the line when the gauge is to hear one. */
bool side_lights_preview_rest(side_lights_preview *p, side_rest r, unsigned now_ms, char *line, size_t cap);

#endif
