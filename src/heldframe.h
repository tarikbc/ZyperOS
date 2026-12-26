/* SPDX-License-Identifier: GPL-3.0-only */
/* A frame that is drawn and not shown, sent on all the same: the launcher's
 * frames while a game still holds the display (plat_present, display_lost).
 *
 * A present does two things to a frame's drawing before its flip. SDL hands
 * it to the driver, and the buffer swap tells the driver to run it. With
 * neither, both keep it: SDL every frame's vertices, the driver every draw
 * and the memory it needs. */
#ifndef HELDFRAME_H
#define HELDFRAME_H

#include <SDL.h>

static inline void heldframe_send(SDL_Renderer *r)
{
	typedef void (*gl_flush)(void);
	gl_flush run;

	SDL_RenderFlush(r);
	run = (gl_flush)SDL_GL_GetProcAddress("glFlush");
	if (run) run();                 /* none on SDL's software renderer, which keeps nothing */
}

#endif
