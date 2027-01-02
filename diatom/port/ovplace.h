/* SPDX-License-Identifier: GPL-3.0-only */
/* Where the picture over the game stands, for each port: a notice in its own
 * place at the top (toastplace.h), a clip's controls or a rewind's key where the host said. One
 * picture is up at a time, and the two share its room in the port. */
#ifndef DIATOM_OVPLACE_H
#define DIATOM_OVPLACE_H

#include <stdbool.h>

#include "toastplace.h"

/* Until the next call: a day of milliseconds, which no clip and no rewind is */
#define OV_STAYS 86400000u

/* What is up is the host's controls (diatom_port_controls), from this corner */
static bool g_ov_controls;
static int  g_ov_x, g_ov_y;

static inline int ov_place_x(int surface_w, int w) { return g_ov_controls ? g_ov_x : toast_place_x(surface_w, w); }
static inline int ov_place_y(float s, bool bar_up) { return g_ov_controls ? g_ov_y : toast_place_y(s, bar_up); }

#endif
