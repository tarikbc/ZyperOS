/* SPDX-License-Identifier: GPL-3.0-only */
/* What the helper and the launcher both have to know as a number: how long a
 * run takes to end once it is told to, in seconds (the helper's own bounds,
 * and the launcher's, which waits for them before a power-off and no longer,
 * src/boardtest.h's BTEST_END_S), and the exit status of a run whose file is
 * not the one that was read. */
#ifndef BOARDTEST_BOUNDS_H
#define BOARDTEST_BOUNDS_H

/* The most an undo takes; after it, it is killed */
#ifndef ZT_UNDO_S
#define ZT_UNDO_S 20
#endif
#define BT_TERM_S 3                  /* from TERM to KILL, for the test part */
#define BT_GONE_S 5                  /* a killed program has this long to end */

/* The test part and the undo, each with what it left ended after it */
#define BT_END_S (BT_TERM_S + BT_GONE_S + ZT_UNDO_S + BT_GONE_S)

/* The file is not the one whose SHA-256 the launcher gave (--sum), or cannot
 * be read any more: nothing ran, and the launcher's list is out of date */
#define BT_CHANGED_EXIT 14

#endif
