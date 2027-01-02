/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORT_SAVES_H
#define ZYPEROS_PORT_SAVES_H

/* A port's save states on the launcher's side (src/portstates.h has the
 * words with the helper): the hand-over as a port starts, and Save, Load and
 * Undo Load of the in-game menu over it. */

#include <stdbool.h>
#include <stddef.h>

#include "panel.h"
#include "portstates.h"

/* The port `file` of shelf `s` has save states on this handheld: it is on
 * portstates.txt, and the helper and the kernel are here */
bool port_saves_has(const system_cfg *s, const char *file);
/* As a port is handed to launch.sh: its script `file` of the Roms folder
 * `folder` on shelf `s`. PORT_STATES_FILE written when it has states,
 * removed when not; `fresh` starts it without its resume point, `back` is a
 * start that goes back into it by itself after a power-off, and `record` the
 * "playing" record it is in ("" for none). True: it is written. */
bool port_saves_hand(const system_cfg *s, const char *folder, const char *file, bool fresh, bool back,
                     const char *record);
/* What was handed over goes back into a state by itself */
bool port_saves_back(void);
/* The last start tried that and the state did not load: why, once. Its Auto
 * state is the next start's again */
bool port_saves_back_failed(ps_code *code);
/* It does not start after all: its Auto state is the next start's again */
void port_saves_unhand(void);
/* The shelf's word for it: A would resume it */
bool port_saves_resume(const system_cfg *s, const char *folder, const char *file);

/* In the menu's own process: what was handed over for the port under it */
void port_saves_open(void);
bool port_saves_here(void);
/* Slot `slot`'s state and its picture (either may be NULL) */
void port_saves_slot(int slot, char *state, size_t n, char *pic, size_t pn);
bool port_saves_has_undo(void);

/* Save's or Load's reason, one sentence */
const char *port_saves_why(ps_code code, bool saving);
/* The same reason as the text of the question before a port ends unsaved:
 * a sentence there, so with its full stop (into out) */
const char *port_saves_why_ends(ps_code code, char *out, size_t n);
/* What stands under "Could not save here" or "Could not load this state": the
 * reason, or with none what to do */
const char *port_saves_then(ps_code code, bool saving);
/* The port asked whether it can be saved now, before the slots are shown.
 * False: `code` says why not. */
bool port_saves_can(ps_code *code);
/* The work itself, `draw` called for each frame until it is done, so the
 * menu's picture stays up. True: done, and the port waits, its display let
 * go, until portkeys lets it go on as the menu ends. False: `code`. */
typedef void (*port_saves_draw)(void *ctx);
bool port_saves_save(int slot, port_saves_draw draw, void *ctx, ps_code *code);
bool port_saves_load(int slot, port_saves_draw draw, void *ctx, ps_code *code);

/* A load was done and the port not told to go on yet: it cannot be saved
 * before that, so portkeys lets it go on first, and then saves it itself */
bool port_saves_waits(void);
/* The port ends from the menu (Quit, POWER, the battery): its Auto state, for
 * the next start to go on from. False: `code` says why there is none. */
/* `waiting`: over a port with nothing on the display, which is only asked */
bool port_saves_auto(bool waiting, port_saves_draw draw, void *ctx, ps_code *code);
/* Saved as the handheld turns off: the next start goes back into it */
void port_saves_off(void);

#endif
