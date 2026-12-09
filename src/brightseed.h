/* SPDX-License-Identifier: GPL-3.0-only */
/* The brightness a new card starts at, a rung of each handheld's own ladder
 * (src/device/<id>_levels.h): the device database's seed for "brightness"
 * (src/db.c), which the launcher sets when it first starts on the card. The
 * Brick's and the Smart Pro's splash lights a card that keeps no level yet,
 * its first start, at the same rung of their ladder (plastron's splash-fb.c,
 * FIRST_BRIGHT), so the light does not step when the launcher takes over.
 *
 * Pure, no includes: plastron's splash reads it where it is (splash.mk), as
 * ZyperOS's check-splashbright and check-db do. */
#ifndef ZYPEROS_BRIGHTSEED_H
#define ZYPEROS_BRIGHTSEED_H

#define BRIGHT_SEED_RUNG 7

/* The same rung as the word the database keeps */
#define BRIGHT_SEED_WORD_(r)  #r
#define BRIGHT_SEED_WORD__(r) BRIGHT_SEED_WORD_(r)
#define BRIGHT_SEED_WORD      BRIGHT_SEED_WORD__(BRIGHT_SEED_RUNG)

#endif
