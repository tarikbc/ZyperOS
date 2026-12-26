/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BOARDTEST_SCRIPT_H
#define ZYPEROS_BOARDTEST_SCRIPT_H

/* The Script (DESIGN.md 11.93): a Board Test's whole script in **meta**, a
 * line at a time with Up and Down, so who runs it can read it first. A page
 * of src/boardtest_screen.c's. */
#include "app.h"

#include <stddef.h>

/* The script it shows, copied; NULL lets the last one go */
void boardtest_script_set(const char *raw, size_t len);

void boardtest_script_screen(app *a);

/* The panel alone, for a host shot */
void boardtest_script_draw(app *a);

#endif
