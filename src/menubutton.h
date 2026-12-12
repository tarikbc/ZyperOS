/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MENUBUTTON_H
#define ZYPEROS_MENUBUTTON_H

/* MENU Button: which button opens MENU (DESIGN.md 11.61), on every handheld,
 * from the choices its controls allow. A handheld with no MENU key of its own
 * (the R36H: the R36S's board in a case with no key on FN's pin) needs one of
 * the others to reach MENU at all; on one that has its key, another can be
 * MENU too.
 *
 *   its own key   MENU, FN, as printed: where its profile has one (the
 *                 buttons table's IN_MENU)
 *   R3, L3        a stick pressed: where its profile prints that stick
 *   Hold SELECT   SELECT alone held MB_HOLD_MS: on every handheld
 *
 * The first one there is in that order is the choice until the player makes
 * another: its own key where it has one, else R3. The handheld's own key is
 * MENU whatever the choice: it has no other use, and a player is never left
 * with no MENU. The button chosen is MENU's alone: a game never sees it
 * (Diatom's RUN menu=), the launcher reads it as MENU (src/inengine.h's
 * ie_menu_as), and so do portkeys (tools/pkkeys.h) and Home's chord
 * (tools/zychord.h).
 *
 * SELECT held (2026-12-10, from a change for the R36H by a contributor, its
 * rule kept): a SELECT let go before the hold is SELECT's press, given as it
 * is let go; SELECT alone held MB_HOLD_MS is MENU, held, its chords judged as
 * MENU's, and it opens MENU as it is let go unless one of them took it. A
 * button pressed under SELECT before then makes it SELECT's chord and no
 * MENU (the hotkeys, SELECT+START's unlock); a button already held as SELECT
 * comes makes SELECT a plain press at once, but the d-pad and a stick, which
 * a hand holds to play.
 *
 * Kept in the device database as MB_DB_KEY, the choice's word; no key when it
 * is the handheld's first choice. Pure: no SDL, no database, so
 * tools/menubutton-check.c holds every profile's answers. */
#include <stdbool.h>
#include <stddef.h>

#include "device/profile.h"
#include "inbutton.h"

typedef enum { MB_OWN, MB_R3, MB_L3, MB_SELECT, MB_COUNT } mb_choice;

/* How long SELECT alone is held to be MENU */
#define MB_HOLD_MS 1000
#define MB_DB_KEY  "menubutton"

/* Whether `p` offers `c`: its own key where it prints one, a stick's press
 * where it prints that stick, SELECT held always */
bool mb_offered(const device_profile *p, mb_choice c);
/* The choices `p` offers, in MB_* order, into `out`: how many (1 to 4) */
int mb_options(const device_profile *p, mb_choice out[MB_COUNT]);
/* The first of them: `p`'s own key, else R3, else L3, else SELECT held */
mb_choice mb_default(const device_profile *p);
/* The next choice `p` offers after `c`, round: dir +1 or -1 */
mb_choice mb_step(const device_profile *p, mb_choice c, int dir);

/* The choice's word, as kept, as RUN menu= and Home's file say it: "menu",
 * "r3", "l3", "select" */
const char *mb_word(mb_choice c);
/* The choice a word names, whatever handheld: false for no word of these */
bool mb_of_word(const char *word, mb_choice *out);
/* A word read back for `p`: its choice where `p` offers it, else `p`'s first
 * (an empty word, a card moved to a handheld without that stick) */
mb_choice mb_parse(const device_profile *p, const char *word);
/* What is kept for `c` on `p`: its word, or "" when it is `p`'s first */
void mb_store(const device_profile *p, mb_choice c, char *out, size_t n);

/* The button that is MENU for `c`: IN_MENU for the handheld's own, else
 * IN_R3, IN_L3 or IN_SELECT */
in_button mb_button(mb_choice c);
/* The stand-in's button, IN_NONE for the handheld's own key: what
 * src/inengine.h's ie_menu_as and Diatom's RUN menu= are told */
in_button mb_stand_in(mb_choice c);

/* The choice the launcher shows MENU as, on its glyphs, its drawing and in
 * its words: `p`'s own key wherever it has one, as that key opens MENU
 * whatever the choice (and MENU's own row and words stay MENU's); `c` on a
 * handheld with none */
mb_choice mb_shown(const device_profile *p, mb_choice c);
/* The word that names the button that opens MENU, as printed: `p`'s own
 * key's (dev_menu_word: MENU, FN), "R3", "L3", or "SELECT" for the hold, which
 * the words that say "hold" (mb_held) name */
const char *mb_menu_word(const device_profile *p, mb_choice c);
/* MENU's key as running text writes it on `p` for `c` (DESIGN.md 11.9), the
 * key mb_shown names: "" where that key carries a mark and no word (the
 * Pixel 2's three dots, which the text draws as the key), else the word it
 * is printed with (MENU, FN, M; SELECT where a handheld with no MENU key has
 * the hold). The mark of the settings pill's MENU hold (src/osdbar.h's
 * OSDBAR_MENU), on the launcher's screens, in a game (RUN menumark=) and
 * over a port. */
void mb_menu_mark(const device_profile *p, mb_choice c, char *out, size_t n);
/* Whether MENU is opened by holding its button rather than pressing it */
static inline bool mb_held(mb_choice c) { return c == MB_SELECT; }

#endif
