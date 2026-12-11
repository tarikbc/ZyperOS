/* SPDX-License-Identifier: GPL-3.0-only */
/* portkeys's overlay on a display with a layer of its own (tools/pkdev.h's
 * pkdev_layer).
 *
 * On a DRM display the port is the master, and the bar goes up on the panel's
 * cursor window with a copy of the port's own file (tools/portkeys.c). The
 * A133's display engine (the Brick, the Brick Pro, the Smart Pro) is no DRM
 * display: fb0 is one of its layers, which every program's display context
 * pans, and the engine has other layers above it that no program owns. The
 * one picture of everything up (tools/pkover.h: the line, the notice, the
 * bar, the disc) goes on one of those, made by the very code that makes it
 * for the cursor window, and comes off it as the last thing up goes. No
 * master and nothing borrowed: the layer is nobody's, the program's frames
 * go on under it, and nothing it reads or flips changes.
 *
 * pklayer_put is pure; the backend is the device's (tools/pklayer_sunxi.c for
 * the A133's disp2). tools/pklayer-check.c holds both. */
#ifndef ZYPEROS_PKLAYER_H
#define ZYPEROS_PKLAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pkover.h"

/* The panel as the engine scans it, and how the landscape picture goes on it */
typedef struct {
	int pw, ph;        /* 1024 x 768 on the Brick, 720 x 1280 on the Smart Pro */
	bool turned;       /* the picture turned onto it as pkover_render turns it */
} pklayer_panel;

/* What a display with such a layer does for portkeys */
typedef struct pklayer_ops {
	/* The engine and its panel, and the layer off: a frame a portkeys
	 * killed with it up left there. False: no layer here, and no overlay,
	 * as with no display to borrow. */
	bool (*open)(pklayer_panel *p);
	/* `px`, `bh` rows of `bw` premultiplied ARGB pixels whose w x h at the
	 * top left go on the panel at (x, y): written into a buffer of the
	 * layer's that is not on the panel, then switched to in one. False when
	 * it did not go up. */
	bool (*show)(const uint32_t *px, int bw, int bh, int x, int y, int w, int h);
	/* The layer off */
	void (*hide)(void);
	/* The layer off and everything given back, as portkeys ends */
	void (*close)(void);
} pklayer_ops;

/* The landscape surface the picture is made on: lw x lh */
void pklayer_landscape(const pklayer_panel *p, int *lw, int *lh);

/* The scene `s` as one frame on the layer: its picture (pkover_union), the
 * window it takes on the panel (pkover_window) and its pixels
 * (pkover_render), exactly as the cursor window takes them, rendered into
 * `out` (`out_px` pixels of room, this process's own memory) with `scratch`
 * (`scratch_px`), then shown. `*win` the window. False when nothing is up,
 * the picture is more than the room, or the layer did not take it. */
bool pklayer_put(const pklayer_ops *ops, const pklayer_panel *p, const pk_scene *s, uint32_t *out,
                 size_t out_px, uint32_t *scratch, size_t scratch_px, pk_window *win);

/* ---- the A133's, tools/pklayer_sunxi.c ----------------------------------- */

extern const pklayer_ops pklayer_sunxi;

/* What the backend asks of the system, so tools/pklayer-check.c can stand
 * in for /dev/disp, /dev/ion and sysfs: the system's own by default */
typedef struct {
	int (*open)(const char *path, int flags);
	int (*close)(int fd);
	int (*ioctl)(int fd, unsigned long request, void *arg);
	void *(*map)(int fd, size_t len);      /* read and write, shared; NULL refused */
	void (*unmap)(void *p, size_t len);
	int (*read_int)(const char *path);     /* a sysfs number, -1 for none */
} pklayer_sys;
extern const pklayer_sys *pklayer_sunxi_sys;

#endif
