/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ABOUT_THANKS_H
#define ZYPEROS_ABOUT_THANKS_H

#include "i18n.h"
#include "menu.h"

/* Where a tip is left, and the list of the latest */
#define ABOUT_TIP_ADDRESS "zyperos.com/tip"

/* About's Thanks page: the projects ZyperOS is built on, then everyone who
 * wrote code for it, translated it or tested it, and the people who left a
 * tip. The names are here and nowhere else (src/about_thanks.c's tables):
 * a release adds its own there, as docs/releases/README.md says.
 *
 * The page is as long as its tables. Its rows are made for the panel's width,
 * so they are counted from the text and allocated, never held to a number
 * that a longer list would pass: no name is left out. */
typedef struct {
	menu_row *rows;
	int n;
	char *text;      /* the helpers' lines, which the rows point into */
} about_thanks_page;

/* Every row of the page. `kernel_who` and `kernel_what` are the handheld's
 * kernel's row; `std` is a row's width in the panel every page has, `most` in
 * the widest one, `air` the least room between a row's two texts, and `width`
 * how wide a text is in the rows' font. Only the rule and the note at its end,
 * which the page holds at its foot, when there is no memory for the rest. */
void about_thanks_build(about_thanks_page *p, const char *kernel_who, const char *kernel_what,
                        int std, int most, int air, int (*width)(const char *text));
void about_thanks_free(about_thanks_page *p);

/* The people, a table a group, each ended by a row with no `who`
 * (tools/about-thanks-check.c reads every name of them back from the page) */
typedef struct {
	const char *who;
	const char *what;
	str_id      what_s;      /* its words, where `what` is NULL */
} about_person;
extern const about_person ABOUT_CODE[], ABOUT_TRANSLATIONS[], ABOUT_TESTING[];

#endif
