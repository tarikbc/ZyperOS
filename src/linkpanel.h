/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LINKPANEL_H
#define ZYPEROS_LINKPANEL_H

#include "app.h"
#include "panel.h"

/* A page of two handhelds that meet (DESIGN.md 11.72): Share Games' and Sync's.
 * A panel over what is behind it, as the in-game menu's pages are (11.3): the
 * heading over a rule, one large line in the middle, a code under it, the
 * lines under it that say what to do, three dots while it waits, the
 * handhelds found as rows to choose from, and the key legend at the foot. */

/* The lines under the large one, at most: Share Games' Send To for an app has
 * five on a handheld with the cable's ends, once it has looked long */
#define LINKPANEL_LINES 5
#define LINKPANEL_HOSTS 6
/* The panel's rows as a page hands them to PANEL_LINK, with no host: the
 * large line, the lines, the dots, the code and the legend */
#define LINKPANEL_ROWS  (LINKPANEL_LINES + 4)

typedef struct {
	const char *heading;
	const char *big;                       /* the large line */
	const char *code;                      /* under it, the host's code; NULL for none */
	bool        secret;                    /* its lines are private: a device's ID to compare
	                                        * (src/private.h); a code of either kind always is */
	const char *lines[LINKPANEL_LINES];    /* under it, NULL for none */
	bool        dots;                      /* waiting: three dots, going round */
	const char *hosts[LINKPANEL_HOSTS];    /* the hosts found, as rows */
	int         nhosts;
	int         sel;                       /* the host under the cursor */
	const char *legend;                    /* the key legend (src/keyhints.h) */
} linkpanel;

/* Where the panel is, at rest, in the launcher's 1024x768: the same for
 * every page, so it does not jump as the link goes from one to the next */
SDL_Rect linkpanel_rect(const linkpanel *p);

/* The width a line has, on every page: what a caller fits its own words to
 * (UI_F_META, a line under the large one) */
int linkpanel_line_w(void);

/* The panel at rest, its lift included (the caller's pass moves it); the
 * dots at `now_ms` */
void linkpanel_draw(SDL_Renderer *r, const linkpanel *p, bool lift, unsigned now_ms);

/* PANEL_LINK, drawn from the rows that a page gave panel_show (LINKPANEL_ROWS of
 * them, and its handhelds before the last one), at `pose` */
void linkpanel_rows(app *a, const char *heading, const menu_row *rows, int n, int sel,
                    unsigned accent, mm_pose pose);

#endif
