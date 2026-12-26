/* SPDX-License-Identifier: GPL-3.0-only */
/* The second card on the shelves (DESIGN.md "A second card"): on a handheld
 * whose profile has two card slots (plat_card_slots() > 1), what cardslot
 * says of the card in the second (src/card2.h) followed from the shelf's
 * loop, and its games in the library as one with the system card's
 * (src/card2lib.h).
 *
 *   - The home comes at its usual time with the system card's games; the
 *     second card's are listed on a thread of their own once cardslot has it
 *     mounted, and join the shelves in one step on the shelf's pass, each
 *     shelf's cursor on the game it was on. The listing is kept on the
 *     system card, so the next start has them at once and reads the card
 *     again behind them. While cardslot reads or checks
 *     it, or its games are listed, the card's mark pulses in the status
 *     corner (card2_shelf_busy).
 *   - A card the launcher has not seen asks once (by its serial) whether
 *     its games join; the answer is its Use for Games (card2_use), which
 *     Storage changes after.
 *   - Out of its slot, its games stay where they are, grey
 *     (card2_shelf_grey); A on one is refused. Back, they are its games
 *     again. A start without it lists none of them.
 *
 * Nothing here runs on a handheld with one slot: every call returns at once
 * and the shelves are what they always were. */
#ifndef ZYPEROS_CARD2_SHELF_H
#define ZYPEROS_CARD2_SHELF_H

#include "app.h"
#include "card2lib.h"
#include "dlcard2.h"

#include <stdbool.h>

/* Once at the start, before the first frame, with the system card's games
 * and the place on the shelves: where that card has no game, and the second
 * card is mounted, used, and the one whose listing the last start kept
 * (src/card2lib.h), its games are on the first frame. Nothing here waits for
 * the card: neither its mount nor its check, and nothing is read from it. In
 * every other case the first frame is the system card's, as it always was. */
void card2_shelf_first(app *a);
/* A pass of the shelf's loop, after its first frame: the card's state
 * followed, a listing that is done joined, the question asked */
void card2_shelf_step(app *a);
/* The same without the question, for a page over the shelf that says what
 * the card is doing (MENU > Downloads with no games) */
void card2_shelf_step_quiet(app *a);

/* While no second card's games are in the library: whether they may still
 * come, and what is done with the card until then. What says "No games yet"
 * asks this first, since only the card's end of it says whether that is so:
 * NONE once it is read, and with no card in, one not used, or one that
 * cannot be read. */
typedef enum { CARD2_COMING_NONE, CARD2_COMING_READING, CARD2_COMING_CHECKING } card2_coming;
card2_coming card2_shelf_coming(void);
/* The games the read under way has found so far (0 with none, or before its
 * first), and how many an earlier read of the same card found into `of`, 0
 * when that is not known */
int card2_shelf_found(int *of);
/* Goes up each time the shelves are built with other games of the second
 * card: what counts them counts again */
unsigned card2_shelf_joins(void);

/* Whether `g` is a second card's game while its card is out: drawn grey,
 * and A on it refused */
bool card2_shelf_grey(const game_entry *g);
/* A on a grey game: the deny sound and "Put the second card back in TF2";
 * true when `g` is one, and nothing starts */
bool card2_shelf_deny(const game_entry *g);

/* A grey game's picture, its cover or its card, made grey in place (the
 * lab's grayscale at 75% of its light: DESIGN.md "A second card"), before
 * it is a texture: every view draws a grey game's from it */
void card2_grey_surface(SDL_Surface *s);
#define CARD2_GREY_LIGHT 75

/* The status corner's mark (src/status.h): whether the card is being read,
 * checked or listed, and its pulse's step at `now`; *next is when the step
 * changes, 0 once it stands still (after its first minute, as the
 * calculating dots do) */
bool card2_shelf_busy(void);
int card2_shelf_pulse(unsigned now, unsigned *next);

/* Whether a second card's games have been in the library since the start:
 * game details' Card row shows from then on */
bool card2_shelf_seen(void);

/* The scan's part (src/shelfbuild.c): the second card's games of system
 * `sc` added to its finished listing `l`, titled by their own folder's
 * rows, those the system card has too left out. How many joined. */
int card2_shelf_join(const system_cfg *sc, game_list *l);
/* A second card's game deleted or renamed: the library's listing follows,
 * so the shelves built again have it as the card has it */
void card2_shelf_forget(const char *tag, const char *file);
/* The system card's copy of a game on both cards deleted: true when the
 * second card's copy is to join in its place (shelves_card2_rebuild) */
bool card2_shelf_unhide(const char *tag, const char *file);
void card2_shelf_renamed(const char *tag, const char *file, const char *new_file,
                         const char *new_name);
/* The card read again at the next pass, when it is in and used: after a
 * Rescan, which reads the system card */
void card2_shelf_reread(void);

/* MENU > Downloads' part on the second card (src/dlcard2.h): its games
 * root, each system's folder there with games on the shelves, and its
 * `there`, while the card whose games are on the shelves is in its slot
 * (cardslot's state followed now, card2_follow) and its Use for Games on.
 * False, `out` empty, with none: a handheld with one slot, no second card,
 * its games not used, or its card out. */
bool card2_shelf_dl(dl_card2 *out);
/* Whether it would say there is one, now, with nothing copied: for a page
 * that follows the card every frame */
bool card2_shelf_dl_in(void);

/* Where a shelf's game is: its card's games root (P_ROMS, or the second
 * card's), and its folder there (its system's, or the one the second card
 * keeps the system's games in). Every place that acts on one game builds
 * its paths from these. */
const char *game_roms_root(const system_cfg *s, const game_entry *g);
const char *game_folder(const system_cfg *s, const game_entry *g);
/* And the folder of the system card that what is kept there alone for a game
 * of either card goes by, its cheats (src/cheats.h, src/dlcard2.h) and its
 * numbers in Storage: its own, and for a second card's game its system's */
const char *game_system_folder(const system_cfg *s, const game_entry *g);

/* The line of a pop-up that names the folders the card could not read
 * (card2_listing.unread), three at most: "2 folders on it cannot be read:
 * gba, megadrive"; "" for none */
void card2_unread_text(const card2_listing *l, char *out, size_t n);

/* A pop-up's words: `fact` ("9 games joined from the second card"; NULL for
 * none), then the folders of `l` the card could not read (NULL for none),
 * then, with `put_in`, "Next time, put it in with the handheld off.", each
 * after a '\n' (src/ds/pop.h) */
void card2_facts_text(const char *fact, const card2_listing *l, bool put_in, char *out, size_t n);

/* The question's words for a card of `bytes`, of format `kind`, with
 * `count` games in its folder `shown` ("roms"; "" at its top): "256 GB ·
 * exFAT · 1019 games in roms/. Add its games to the library?" */
void card2_ask_text(unsigned long long bytes, const char *kind, int count, const char *shown,
                    char *out, size_t n);

/* Host shots and the checks: the card's state as if `out` (its games grey),
 * the details' row on, the corner busy */
void card2_shelf_pose(bool seen, bool out, bool busy);

#endif
