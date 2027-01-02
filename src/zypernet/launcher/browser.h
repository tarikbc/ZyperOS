/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_BROWSER_H
#define ZYPERNET_BROWSER_H

/* A friend's browser as player 2 of the game that runs here, the launcher's
 * side: on the Wi-Fi network that the handheld has joined, on its own hotspot
 * (src/hotspot.h) or on a computer on the USB cable.
 *
 *   Diatom      shares the game's frames and reads the guests' buttons
 *               (SETGUEST, ../gameshare.h)
 *   ZyperNet    serves the page and its WebSocket (../stream.h)
 *   this file   starts and stops the two on the way that is held (ways.h),
 *               and says when a player joins or leaves
 *
 * On the network anyone on it could open the page, so ZyperNet asks for the
 * code's key or the PIN there (../door.h). It makes them at the first start in a
 * game and says them, and the line stays here until the game is over. So a
 * friend's page that comes back after a stop and a start plays again by itself,
 * as on the cable, the count of wrong PINs goes on, and a PIN that had too many
 * is a new one at the next start.
 *
 * Started from the page over the paused game, on for the rest of the game:
 * Continue goes back to the game with it on. Every end of the game ends it
 * (zn_browser_stop), and so does B on the code's page. */

#include "seats.h"
#include "session.h"
#include "ways.h"

/* Diatom's answer to SETGUEST, "GUEST\tid=ID\ton=1\tbuttons=0x01FD\tplayers=2"
 * or "GUEST\tid=ID\ton=0", read as its key=value pairs in any order: false for
 * a line that is no GUEST answer, or another session's. `buttons` and
 * `players` may be NULL, and are left alone when the line does not say them. */
bool zn_guest_answer(const char *line, const char *id, bool *on, unsigned *buttons, int *players);

/* On for the game running `core`, over `way`: SETGUEST on=1 with the session's
 * ID and the system's buttons and players, taken or refused by Diatom's answer;
 * the theme file; then the way, and ZyperNet as soon as that has an address: it
 * binds it once, at its start. At once where it is there already, else from
 * zn_tick, and the page says what it waits for meanwhile. False when it did not
 * start, and the state says FAILED (or OFF for a core or way it cannot be on).
 * A start while on does nothing; one after a failure stops what was left first.
 * Diatom's answers to an older session are not this one's. Takes as long as the
 * hotspot's start takes, up to two seconds. */
bool zn_browser_start(const char *core, zn_way way);
/* The local Multiplayer page alone starts a match: a core of two linked
 * handhelds, or a game begun for two. `held` is the way it already has, which
 * goes over to this session, or is closed when there is none. */
bool zn_browser_start_match(const char *tag, const char *core, zn_path *held);

/* From every tick while it is on, in a game and in the screens over its
 * pause: the way, and ZyperNet on it; what it says; the guests coming and going
 * (a notice for each; a guest gone for less than 5 s, a link that dropped
 * and came back, was never gone); and ZyperNet or the way going away, which is
 * FAILED and a notice that it stopped. The share gone, or ZyperNet ending by
 * itself with 0 (which it does when the share goes), is the game ending, which
 * says nothing. Bounded: never waits, and a failure stops only what stops at
 * once; zn_browser_stop does the rest. And the USB controller of seats.h. */
void zn_tick(unsigned now_ms);

/* The way of a session that is no streamed one (another handheld, or a DS
 * game's browser), in its setup and again in its match, NULL after each:
 * zn_tick moves it along, in the game and in every screen. The hotspot answers
 * a phone's DNS questions only so, and a phone without answers leaves it. A
 * way that is gone ends nothing here: ZyperNet hears of it by itself. */
void zn_match_way(zn_path *p);
/* And once the two play: a way that goes comes again, and the match goes on
 * (mp_away). Until zn_match_way(NULL). */
void zn_match_room(mp_room *room);
/* The way that the game's other player is on, such a session's or a browser's:
 * ZN_WAY_NONE with nobody on one */
zn_way zn_player_way(void);

/* ZyperNet has a page for a browser here, or is about to: port 80 and
 * zyperos.local are its own, in a DS game's session as in a streamed one */
bool zn_page_served(void);

/* The game is over, however it ended: from here the tick does nothing and
 * no notice is said (the share is gone, and a guest's "left" over no game
 * is noise), and zn_browser_stop removes the share's file too. The launcher says
 * it the moment its wait for the game ends, before anything that ticks. The
 * game's key and PIN go with it, a browser on or not: the next game has its own.
 * Take Turns and the USB controller are off. */
void zn_game_over(void);

/* Everything off, in the reverse order: the share's file first once the game
 * is over (so ZyperNet tells its guests the game ended, not that it was turned
 * off), ZyperNet (SIGTERM, SIGKILL after a second), SETGUEST on=0, then the way
 * (the hotspot's end brings the Wi-Fi back, a second or two). At every end of a
 * game and from the page; nothing at all when nothing is on. */
void zn_browser_stop(void);

/* The theme changed while it is on: the file again, once, for the page's
 * next load (ZyperNet reads it at each request) */
void zn_browser_theme(void);

zn_browser_state zn_browser_now(void);
/* The way it is on, ZN_WAY_NONE while off and after a start Diatom refused */
zn_way zn_browser_way(void);
/* The way has no address yet: the hotspot is not up, or the Wi-Fi joins again */
bool zn_browser_coming(void);
/* The session, for the page: its stage, address, code and PIN. MP_IDLE while
 * there is none. */
mp_session *zn_browser_session(void);
/* The way that it holds, for the handheld's name on it (device.h) */
const zn_path *zn_browser_path(void);
/* The guests as last read, bit k for player k+2 */
unsigned zn_browser_guests(void);
/* How many play at once, the handheld's player too: 2 on the NES; 0 off */
int zn_browser_players(void);
/* Changes when the radio owner is replaced during a confirmation. */
unsigned zn_browser_radio(void);
/* The notice under the pop-up as the game goes on (11.7's, as a player's
 * join): the browser has player 2 and nobody has joined, so a game played on
 * after B never hides that the handheld waits for one (on its own hotspot, with
 * the internet off) */
bool zn_browser_waits_for_one(zn_seat now, zn_browser_state st);

#endif
