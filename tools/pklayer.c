/* SPDX-License-Identifier: GPL-3.0-only */
/* See pklayer.h: portkeys's one picture on a display engine's own layer */
#include "pklayer.h"

void pklayer_landscape(const pklayer_panel *p, int *lw, int *lh)
{
	*lw = p->turned ? p->ph : p->pw;
	*lh = p->turned ? p->pw : p->ph;
}

bool pklayer_put(const pklayer_ops *ops, const pklayer_panel *p, const pk_scene *s, uint32_t *out,
                 size_t out_px, uint32_t *scratch, size_t scratch_px, pk_window *win)
{
	pk_rect u = pkover_union(s);

	if (u.w <= 0 || u.h <= 0 || (size_t)u.w * (size_t)u.h > scratch_px) return false;
	/* The window on the panel as pkover_window places it on the cursor
	 * window: turned, the landscape top along the panel's left edge, ph
	 * the panel's height */
	*win = pkover_window(u, p->turned, p->ph);
	if ((size_t)win->bw * (size_t)win->bh > out_px) return false;
	pkover_render(s, u, *win, p->turned, out, scratch);
	return ops->show(out, win->bw, win->bh, win->x, win->y, win->w, win->h);
}
