/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STICKCAL_SCREEN_H
#define ZYPEROS_STICKCAL_SCREEN_H

/* The sticks' calibration on screen (DESIGN.md 11.74; my picks in the stick
 * calibration lab, 2026-12-01). The Sticks row, in a game's Controls tab
 * and in MENU > System, on a handheld whose sticks the driver can scale
 * (plat_stick_tuning_here), opens Calibrate Sticks: both sticks let go, then
 * the left one spun round its edge and the right one, a circle showing
 * each one's push and the outline of where it has been. It ends by itself
 * once the outline has held still a second, keeps the reaches and writes
 * the gains (src/stickcal.h), and Try It follows: a stand-in game whose
 * hero runs past 90% of a push, the push's share each way, Y the gains of
 * before. B cancels at any moment and puts back the gains that were there;
 * X, while a calibration is kept, asks and then resets to the device
 * tree's. The tutorial's sticks step is the same measure on its own stage
 * (src/tourdraw.c). */

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "ds/gauge.h"
#include "panel.h"
#include "stickcal.h"

/* The Sticks row's value: Calibrated while the handheld keeps a
 * calibration (in accent-ink in the Controls tab, as a changed button),
 * else Default */
bool stickcal_row_calibrated(void);
const char *stickcal_row_value(void);

/* A on the Sticks row: over `over`'s backdrop with its power rule (a game's
 * Controls tab: the paused game), or over the shelf (NULL: MENU > System),
 * as wide as `over`'s panel or the widest one */
void stickcal_screen(app *a, const menu_style *over, void *ctx);

/* The measure's two lines for where `r` is: what to do, and its note */
void stickcal_lines(const stickcal_run *r, const char **one, const char **two);

/* The gauge of stick `stick` as `r` has it, the push at `raw` (gain 100),
 * at (cx, cy) with its full-scale ring R, into `g` (ds_gauge_draw draws it) */
void stickcal_gauge_of(const stickcal_run *r, int stick, const int raw[2], uint32_t now,
                       float cx, float cy, float R, ds_gauge *g);

/* For the shots (src/shots.c, --stickcal STAGE): the measure at each of its
 * stages, as my R36S-V21's sticks would make it (#558's ends), Try It
 * calibrated and before, and Reset's question over the measure */
enum { SCS_REST, SCS_LEFT, SCS_LEFT_HOLD, SCS_RIGHT, SCS_RIGHT_HOLD, SCS_TRY, SCS_TRY_BEFORE, SCS_ASK,
       SCS_STAGES };
/* `r` filled to stage `stage` (SCS_REST to SCS_RIGHT_HOLD), the sticks'
 * reads then in left and right: the moment it was, ms from its begin */
uint32_t stickcal_shot_run(stickcal_run *r, int stage, int left[2], int right[2]);
/* One frame of the screen at `stage`, over what the caller drew (`over`
 * for its width, NULL the widest), with a calibration kept (`kept`: X
 * Reset in its keys) */
void stickcal_shot(app *a, const menu_style *over, int stage, bool kept);
/* A shot's stand-in for the card's calibration: -1 the card's, 0 none, 1
 * one kept (--sticks-kept) */
extern int shot_sticks_kept;
/* Try It's push in a shot (--stickcal-push STICK X Y): stick 0 left, 1
 * right (-1 the default, the left fully left), X and Y in percent of a
 * full push, Y below 0 up */
extern int shot_stickcal_push[3];
/* Try It's hero in a shot partway through his secret (--stickcal-egg N): 1
 * asleep, 2 waking in his bow with a yawn, 3 stretching his hind legs, 4
 * in his cape, 5 flying off, 6 coming back; 0 none */
extern int shot_stickcal_egg;

#endif
