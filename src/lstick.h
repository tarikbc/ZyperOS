/* SPDX-License-Identifier: GPL-3.0-only */
/* Left Stick as D-pad (a game's Controls tab): in a game of a system whose
 * own controllers had a d-pad and no stick, the handheld's left stick moves
 * as the d-pad too, and the d-pad still works.
 *
 * I asked for it on my R36S on 2026-12-03, On from the start, over
 * DESIGN.md's rule that a new setting starts as things were. It was one row
 * in MENU > System then, for the whole handheld. On 2026-12-04, after
 * playing with it on my R36S, I moved it into a game's Controls tab: a
 * game's choice, for this game or every game of its system, as Rumble is
 * (DESIGN.md 11.76).
 *
 * Which systems: config/systems.cfg's `lstick|tag|dpad` lines, which say why
 * each is there and why the others (the N64's, the PlayStation's, the
 * PSP's...) are not: their games read the stick as a stick, and keep it.
 * How the stick moves: Diatom's src/stick.h (stick_dpad_of), with the
 * launcher's own lines (src/stickpad.h), sent with RUN as lstick=dpad and,
 * from the Controls tab while the game is paused, SETLSTICK. Your own
 * PICO-8 (Lexaloffle's, run:ZyperOS/pico8/PICO-8.sh) is no Diatom game: the
 * same setting gives the stick to its SDL mapping line as the left stick,
 * which PICO-8 reads as its directions (src/p8pad.h), from its next start.
 *
 * Only on a handheld with a left stick (the R36S, the Smart Pro): on the
 * Pixel 2 and the Brick there is no row, and nothing is sent.
 *
 * Kept on the card, as Rumble's levels are (src/rumble.h):
 *
 *     lstick.dpad             the device database: the MENU > System row's
 *                             value in 1.1.1's test builds, "off" for Off.
 *                             No row writes it now; it is what a system
 *                             with no choice of its own plays with, so a
 *                             player who turned it Off there keeps it Off
 *                             everywhere, as MENU's old every-system
 *                             `shader` key does for the screens' shader
 *                             (DESIGN.md 11.50)
 *     lstick.<TAG>            the library: a system's own, "on" or "off"
 *     lstick.<TAG>.<file>     the library: a game's own
 *
 * A game falls back to its system's, and a system to lstick.dpad (On where
 * it is not "off"); a key never holds the value it falls back to, so
 * choosing it removes the key. Rename and Delete Game move and remove a
 * game's key with its file (src/gamern.c, src/gamedel.c).
 *
 * The rule for a game and the RUN key are pure; the store reads and writes
 * the two databases (src/db.h) and nothing else: no SDL, so
 * tools/lstick-check.c links it. */
#ifndef ZYPEROS_LSTICK_H
#define ZYPEROS_LSTICK_H

#include <stdbool.h>

#include "config.h"
#include "device/profile.h"

#define LSTICK_KEY "lstick.dpad"

/* The handheld has a left stick for the setting to move: no row, and
 * nothing sent, where it has none */
bool lstick_here(const device_profile *p);

/* The row is offered for a game of `s` on handheld `p`: its controllers had
 * no stick (config.h's lstick_dpad) and the handheld has a left stick */
bool lstick_offered(const system_cfg *s, const device_profile *p);

/* The RUN key for a game of `s` (config.h's lstick_dpad): "lstick=dpad"
 * when its controllers had no stick, the handheld has a left stick (`here`)
 * and the setting is `on`; "" otherwise, so a system with a stick keeps it
 * and Diatom hears nothing new. */
const char *lstick_run_key(const system_cfg *s, bool here, bool on);

/* What a system with no choice of its own plays with: lstick.dpad in the
 * device database, On unless it says "off" */
bool lstick_base(void);

/* The scope's own value: the system's (`file` NULL or "") or a game's.
 * False, and *on untouched, where it has none. */
bool lstick_own(const char *tag, const char *file, bool *on);
/* What the scope falls back to without a value of its own: a game to its
 * system's (or lstick_base), a system to lstick_base */
bool lstick_fallback(const char *tag, const char *file);
/* The scope's value: its own, else what it falls back to */
bool lstick_scope(const char *tag, const char *file);
/* Keeps `on` for the scope; the key goes when `on` is what it falls back to */
void lstick_put(const char *tag, const char *file, bool on);

/* The left stick is the d-pad in game `file` of `s` on handheld `p`:
 * offered there, and On for the game (lstick_scope) */
bool lstick_game(const system_cfg *s, const char *file, const device_profile *p);

#endif
