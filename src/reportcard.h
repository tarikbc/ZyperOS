/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORTCARD_H
#define ZYPEROS_REPORTCARD_H

/* Report a Bug's logs on the card (src/reportsend.h's reportsend_save): one
 * pack, replaced each time, in a folder of its own inside ZyperOS's, and
 * beside the handheld's settings the link its code had. Until 1.1.3 the pack
 * was at the card's top; reportcard_tidy moves one still there.
 *
 * The folder is ZyperOS's own, which a System Update sets aside whole
 * (update/apply.sh: ZyperOS becomes ZyperOS.prev, and goes with the update
 * after it), so the same function takes the pack back out of there. A Roll
 * Back sets it aside too, for a version that may look at the top alone:
 * zyperos-update moves the pack there as it writes the step back down
 * (update/main.c). From then to the restart File Transfer offers none, and a
 * pack saved in that time goes with the folder.
 *
 * `card` is the system card's top (P_CARD), `user` the handheld's folder on
 * it (P_USERDATA). No SDL and no platform header, so
 * tools/reportcard-check.c holds it on the host. */
#include <stdbool.h>
#include <stddef.h>

/* The folder, as the screen names it, and the pack in it */
#define REPORT_CARD_DIR  "ZyperOS/logs"
#define REPORT_CARD_PACK "zyperos-logs.tar.gz"
#define REPORT_CARD_LINK "report-logs.txt"
/* In the handheld's folder: a Roll Back that waits for the restart */
#define REPORT_CARD_GOES_BACK "update/rollback"

void reportcard_path(const char *card, char *out, size_t n);

/* The pack `from` (in /tmp) onto the card, whole or not at all, and `link`
 * beside it: false with a full card, or none in (its ZyperOS folder is not
 * there, and none is made), the pack from before then as it was. For a
 * thread of its own: it waits for the card. */
bool reportcard_keep(const char *card, const char *user, const char *from, const char *link);

/* The pack there and its link: false with none. `when` its time, `bytes`
 * its size; any of the three may be NULL. */
bool reportcard_info(const char *card, const char *user, char *link, size_t ln, long *bytes, long long *when);

/* The pack and its link gone; whether there was a pack */
bool reportcard_remove(const char *card, const char *user);

/* A pack at the card's top, or in the folder an update set aside, moved to
 * its place, or gone where the one there is as new or newer; and the half of
 * one a power cut left at the top or in the folder (its name and .new) gone.
 * Those names, and plain files; nothing else there is looked at. No pack
 * moves or goes while a Roll Back waits for the restart (`user`'s note). How many it found. Not
 * before the version is off trial (src/shelf_draw.c's tick_report_logs): one
 * that goes back by itself takes its folder with it. For a thread of its
 * own, as reportcard_keep; the two wait for each other. */
int reportcard_tidy(const char *card, const char *user);

#endif
