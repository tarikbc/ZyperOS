/* SPDX-License-Identifier: GPL-3.0-only */
/* The two ways this process plays with another handheld. Both talk to the
 * launcher's private broker on this device and to nothing else. */
#ifndef DIATOM_NETPLAY_H
#define DIATOM_NETPLAY_H

#include <stdbool.h>
#include <stdint.h>
#include "diatom.h"

/* A DS game: RUN radio=. The core has the socket, two consoles run apart. */
bool diatom_radio_attach(diatom_core *core, const char *path, unsigned seat);

/* A match: RUN match=, system=, seat=. Both handhelds run the same game from
 * its first frame with the same two pads (src/zypernet/zypernet.h), inside
 * the one frame loop, so the keys, the levels and the launcher's lines are a
 * game's as ever. One at a time. The calls below follow the game's life. */
typedef enum {
	MATCH_RUN,        /* the next frame can run */
	MATCH_WAIT,       /* the other one's input is not here yet */
	MATCH_AWAY,       /* and not for a while: the other one is paused, or the link to it is broken */
	MATCH_OVER        /* diatom_match_over says why */
} diatom_match_turn;

typedef enum {
	MATCH_NONE,
	MATCH_LOST,       /* the broker ended it: the other player left, or the two cannot go on */
	MATCH_DIFFERS,    /* another core or game there, or the two ran apart */
	MATCH_REFUSED,    /* nothing here to play: the core, the game, the socket */
	MATCH_LEFT        /* `leave` said so */
} diatom_match_end;

/* The system's word in RUN, for a check of a line before anything is opened */
bool diatom_match_system(const char *system);
/* The other handheld found, and the core and the game agreed on, and the way
 * of drawing: `gpu`, this device gives a core one. It waits for that handheld
 * to get here, up to two minutes, asking `leave` meanwhile. */
bool diatom_match_open(const char *system, unsigned seat, const char *socket, const char *library,
                       const char *game, bool gpu, bool (*leave)(void));
/* The agreed game to `core`, and its pads, its ports and its options */
bool diatom_match_start(diatom_core *core);
/* Both games are in, and stand at the same first frame. Waits as above. */
bool diatom_match_ready(double fps);

/* A frame: this handheld's pad sent, once; a look at what is here, which
 * waits at most a picture's time; the frame, after MATCH_RUN alone. */
bool diatom_match_offered(void);
void diatom_match_offer(void);
diatom_match_turn diatom_match_look(bool wait);
void diatom_match_run(void);

/* This handheld's game pauses or goes on, for the other one */
void diatom_match_pause(bool paused);
/* Once a turn, and often while no frame runs here: what came is taken, and a
 * sign of life sent when one is due. False once the match is over. */
bool diatom_match_alive(void);
bool diatom_match_away(void);
bool diatom_match_menu(void);   /* and it is the other player's pause, as that one said */
int  diatom_match_fd(void);
diatom_match_end diatom_match_over(void);
void diatom_match_close(void);

uint16_t diatom_env_local_pad(void);
uint16_t diatom_env_local_controls(int16_t *x, int16_t *y, int16_t *rx, int16_t *ry);
void diatom_env_keys_poll(void);

#endif
