/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TESTBUILD_SCREEN_H
#define ZYPEROS_TESTBUILD_SCREEN_H

/* MENU > Help > Tests and Fixes > Test This Build (DESIGN.md 11.85): on a
 * test build only, a release candidate or a test card's build
 * (report_test_build, src/reportlink.h), the first row of the page of tests
 * (src/boardtest_screen.h), its value the build's name (rc.3)
 * in **accent-ink**. One screen, Report a Bug's panel (src/reportpanel.h)
 * with three numbered steps beside the code in place of its line:
 *
 *   1  Scan: your tests open        the code opens the Board's tests of this
 *                                   version (<board>/t?h=..&v=..&b=..); nothing
 *                                   is sent
 *   2  Test, answer on the phone
 *   3  Back here: I'm Done          A asks Done Testing (CQ_TEST_DONE): Send
 *                                   Logs sends Report a Bug's pack to the
 *                                   Board (src/reportsend.h), "Sending logs ·
 *                                   N%" and its bar under the steps, the code
 *                                   faded; over a phone's mobile data Report
 *                                   a Bug's question first (CQ_REPORT_METERED)
 *
 * From that yes the screen is the Last Step: steps 1 and 2 ticked, 3 "Scan
 * again to send" lit, and once the Board has the logs, Logs sent and the
 * code with their ticket (&t=). With no internet A asks CQ_TEST_DONE_OFF,
 * Send Without: the Last Step with no ticket and no word about logs. A send
 * the Board did not take says so as Report a Bug does (Logs not sent, or
 * its 429), with steps 1 and 2 ticked and 3 lit, and A asks again. The
 * handheld keeps the step per version (db_dev's testbuild.last), so the
 * screen opens where the tester is.
 *
 * At the first start of a test build, once a version (testbuild.asked),
 * CQ_TEST_START: "This Is a Test Build", Start Testing opening the screen or
 * Later. Never in a shot, nor in a check's headless run. */
#include "app.h"
#include "menu.h"
#include "menumotion.h"

#include <stdbool.h>

/* This build is a test build, and its name ("rc.3"), "" otherwise */
bool testbuild_on(void);
const char *testbuild_name(void);

void testbuild_screen(app *a);

/* The screen's panel from its rows, as panel_show and the panel's copy draw
 * it (PANEL_TEST), at `pose` */
void testbuild_panel(app *a, const menu_row *rows, int n, mm_pose pose);

/* The first start's question is due: a test build whose version has not
 * had it on this handheld */
bool testbuild_offer_due(void);
/* Asked, over the shelf; the version kept as asked whatever the answer
 * but none (POWER), and Start Testing opens the screen */
void testbuild_offer(app *a);

/* A host shot of the screen (--testbuild STATE): "start", "sending" (at
 * 42%), "failed", "limit", "last" (with logs) or "last-off" (without);
 * false for none */
bool testbuild_shot(app *a, const char *state);

#endif
