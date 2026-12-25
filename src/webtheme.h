/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_WEBTHEME_H
#define ZYPEROS_WEBTHEME_H

/* The handheld's accent and corners as the play page's theme.css
 * (res/web/play, served by p2d's --theme). The page is light or dark by the
 * friend's own phone (prefers-color-scheme), on its own two grounds, Beard's
 * and Salt & Pepper's; what it takes from the handheld is the player's
 * accent, so a held key, a switch that is on and the status light are the
 * color the handheld's own focus is, and its corners (src/look.h). One file
 * with the accent, the text on it and the accent's ink for the light ground,
 * the same three for the dark one inside a prefers-color-scheme block, and
 * --corner: exactly the properties the comment at the top of
 * res/web/play/frame.css lists, so nothing else in the page reads anything
 * it could set. With the accent as it ships the values are frame.css's
 * own, so the page looks the same with the file and without it.
 *
 * Plain C and no SDL, like src/themefile.c: the launcher hands in the accent
 * of the theme it is drawing in and look_square(), and calls webtheme_write
 * when either changes. */

#include <stdbool.h>
#include <stddef.h>

#include "design.h"

/* Where the launcher writes it and p2d is told to read it: /tmp, a RAM
 * filesystem on the device, a fact about this boot like THEME_FILE */
#define WEBTHEME_FILE "/tmp/zyperos-webtheme.css"

/* The file's text for `accent`, with Square corners when `square`, into
 * `out`, NUL ended. Returns its length, and 0, with `out` not to be read,
 * when it and the NUL do not fit in `cap`. */
size_t webtheme_css(ds_rgb accent, bool square, char *out, size_t cap);

/* The same, into `path` atomically: a temporary beside it and a rename, so
 * p2d, which opens the file at each request, never reads half of one. False
 * when it could not be written, and then `path` is as it was. */
bool webtheme_write(const char *path, ds_rgb accent, bool square);

#endif
