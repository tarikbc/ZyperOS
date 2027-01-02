/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DESK_H
#define ZYPEROS_DESK_H

/* Desk mode: the host build (make native, build-native/zyperos) in a window
 * as a handheld, for working on the UI without one (docs/building.md, "Work on
 * the UI without a device"). Host only: mk/native.mk builds this file and
 * defines ZYPEROS_DESK; a device build has neither.
 *
 * The window is the handheld's panel, the Pixel 2's 640x480 or the Brick's
 * 1024x768 (--device), at a zoom: ZyperOS draws its 1024x768 screen into a
 * texture as on the Pixel 2, the screen goes down to the panel's pixels and
 * up to the window. Under it, the handheld's buttons, drawn, each with its key:
 * clicked and held with the mouse, and lit while held from anywhere. The
 * keyboard and a game controller are the buttons too, with one key map for
 * desk mode and the Simulator (docs/simulator.md). Frames go up at the
 * panel's 60 a second (ZYPEROS_DESK_HZ, 0 for the display's own), and a
 * control socket (tools/desk) presses buttons, shoots the panel and times a
 * press to its frame.
 *
 * A window run is desk mode; a headless one (ZYPEROS_HEADLESS: the shots,
 * the checks) never is. */

#include <SDL.h>
#include <stdbool.h>

#include "../platform.h"

/* Whether this run is desk mode: a window, not a shot */
bool desk_on(void);

/* The window and its renderer, and the 1024x768 texture ZyperOS draws its
 * screen into, the render target when this returns */
bool desk_video_init(SDL_Window **win, SDL_Renderer **ren);
void desk_video_quit(void);

/* Where ZyperOS's screen is drawn: the texture, in desk mode (else NULL, the
 * window) */
SDL_Texture *desk_screen(void);

/* The screen to the window: down to the panel, up to the zoom, the buttons
 * under it, presented (at the pace asked for). The render target is the
 * screen again after. */
void desk_present(SDL_Renderer *ren);

/* One event from plat_input_poll: keys, the controller, the mouse on the
 * buttons, the window's size, the control socket. True when it was desk
 * mode's (the caller does nothing more with it). */
bool desk_event(const SDL_Event *e, in_state *st);

/* What `quick`, `lock` and `pin` of the control socket call (quick_ask,
 * mk_lock_now, hare_pin), and what `state` asks of the panel: whether it takes
 * an A, with its first row in `front` (desk_panel). Said by main.c, so this
 * file links without the launcher's screens, as the checks link it
 * (mk/native.mk, CHECK_OBJS) */
void desk_asks(void (*quick)(void), bool (*lock)(void), const char *(*pin)(void),
               bool (*panel)(char *front, size_t n));

/* Once a poll, before the events: the wheel's taps let go */
void desk_poll_begin(in_state *st);

/* The shared key map (docs/simulator.md): the button a key is, by its
 * place on the keyboard, or IN_NONE */
in_button desk_key_button(SDL_Scancode sc);

/* The wait for input when there is no input file to poll: until an event
 * comes or ms go by, so a key wakes the launcher at once */
void desk_wait(unsigned ms);

/* The Screen Colors last put on the panel (plat_screen_colors), and whether
 * kept or a list's preview, for `state`: the host has no gamma table, so
 * this is where a script reads what the display's would hold */
void desk_note_colors(const screen_colors *c, bool keep);

/* The backlight as the launcher last set it (plat_backlight, and
 * plat_backlight_dim's lowest rung), for `state`'s "lit" and "dim": the host
 * has none, so this is where a script sees a lock's screen go dark and light
 * again (tools/port-menu-check.py) */
void desk_note_backlight(bool on);
void desk_note_dim(bool dim);

/* The memory's clock as the launcher last asked for it (plat_ram_idle):
 * slow, the screen still, or full, for `state`'s "ram_slow", and as it was
 * when the socket's last press went down, "ram_slow_pressed": the host has
 * no DDR to slow, so this is where a script sees which a screen runs at and
 * which a press was read at (tools/playtime-frames-check.py). And how many
 * times it was asked for since the start, "ram_changes": a clock that goes
 * up and down is seen there, between two looks at "ram_slow"
 * (tools/putdown-walk-check.py) */
void desk_note_ram(bool slow);
bool desk_ram_slow(void);
/* How many times MP4 has looked on the card for an album's cover (a folder
 * listed, a file asked after), "cover_looks": a look is made once for an
 * album and not once a frame while its card waits for its picture
 * (tools/mp4cover-check.py) */
void desk_note_cover_looks(unsigned n);

/* Zyper's song pop-up up or not, as the shelf last drew it (song_popup_draw),
 * for `state`'s "songpop": a script that compares two shots of the home
 * waits for it to go (tools/lockground-check.py) */
void desk_note_songpop(bool up);
/* A toast of the launcher's own is up, or has gone (src/hometoast.c; its news,
 * NULL for gone): `state`'s "message", and "messages", how many came since the
 * start. A walk waits for one to come and go by these. One that stands for as
 * long as its cause does (hometoast_keep) is none */
void desk_note_message(const char *text);
/* The emulator accepted the suggestion overlay for this launch. */
void desk_note_multiplayer_hint(void);

/* Zyper's library pop-up (src/libpop.h) as the shelf last drew it: up or
 * not, how many ms into the start's read of the card that frame was, and
 * its two lines, for `state`'s "libpop"; and the home's row making room
 * for the systems that came (home_arrive): how many arrivals it has drawn
 * and the systems that came in the last, for "arrivals" and "came"
 * (tools/libpop-check.py) */
void desk_note_libpop(bool up, unsigned ms, const char *head, const char *body);
void desk_note_arrival(unsigned arrivals, const char *came);

/* A game, from the launcher's device_display_release to its
 * device_display_take: Diatom's frames from the desk frame file
 * (ZYPEROS_DESK_FB, diatom/include/diatom_deskfb.h) in the window, the keys,
 * the mouse and the controller to Diatom through it. desk_game_wait is
 * device_game_wait: the newest frame shown, the events taken, and the ms the
 * launcher may wait for Diatom's next line. */
void     desk_game_begin(void);
void     desk_game_end(void);
unsigned desk_game_wait(unsigned ms);

/* plat_input_flush's: the queued presses dropped, as on a handheld, and the
 * rest kept for the next poll (the socket's commands, the window closed, a
 * controller plugged in), with the keys that came after `us` (platform.h) */
void desk_flush(uint64_t us);

/* POWER in a game: 1 down, 0 up, -1 none left (device_power_pressed) */
int desk_power_edge(void);

/* What the shelf showed in its last frame, for the control socket's `state`
 * (tools/desk): "systems" or "games", the cursor there and its name, so a
 * script can press a button and read where it landed. A menu panel says the
 * same of itself (src/menu_runner.c, a question's in src/main.c): its
 * heading ("" for none, the in-game menu over a program's) as the screen,
 * the row under the cursor and its words, so a check's walk waits for the
 * screen a key opens rather than for a time (tools/deskwalk.py). A menu over a
 * game is said once a press is its own, and no more as the game goes on. `state`
 * also says each cursor drawn since its last ask (`trail`), so a held key's
 * every step is read however late the ask comes. */
void desk_note_focus(const char *screen, int cursor, const char *name);
/* The line on Multiplayer's pages that says what a match does to the games and
 * the saves, as last drawn, for `state`'s "line" (tools/zypernet/link-desk.py) */
void desk_note_line(const char *text);
/* The frame after this is the paused game's picture and nothing else */
void desk_note_picture(void);

/* The frame went to the card for a game's video (src/shelf_draw.c): counted
 * for `stats`' "media_reads", which a held list leaves as it was
 * (tools/allgames-check.py) */
void desk_media_read(void);

/* A frame of a shelf's Grid: its cells in sight, and how many of them had no
 * cover yet (src/gamegrid.h), and what the covers kept for it hold now and at
 * most, in bytes (src/gridcovers.h), for `stats`' "grid"
 * (tools/gridcovers-check.py) */
void desk_note_grid(int cells, int empty, size_t bytes, size_t most);

/* A keyboard's text in desk mode (platform.h's plat_text): the computer's
 * keyboard is the handheld's buttons here, so text comes from tools/desk's
 * `type TEXT` alone, taken while the on-screen keyboard is open and refused
 * otherwise. desk_text_take hands it over as plat_text_take does. */
void desk_text(bool on);
int desk_text_take(char *out, int cap);

/* The eight stick gains last given to the host's stand-in stick reader
 * (src/device/brick.c's plat_stick_gains: the host has no driver to hold
 * them), for `state`'s "stick_gains" (null until the launcher gives any):
 * a walk reads what a calibration gave, as a handheld's driver would hold
 * it (tools/stickcal-try-check.py) */
void desk_note_stick_gains(const int g[8]);

#endif
