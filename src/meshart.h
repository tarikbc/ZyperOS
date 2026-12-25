/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHART_H
#define ZYPEROS_MESHART_H

/* Private Network's pictures: a device as a thing in pixels (design/pixel/things),
 * and this handheld with the player's other devices round it. */

#include <SDL.h>
#include <stdbool.h>

typedef enum { MA_HANDHELD, MA_LAPTOP, MA_PHONE, MA_SERVER } meshart_thing;

/* What stands for a device, by the system its service says it runs */
meshart_thing meshart_of(const char *os);

/* A thing in the middle of `box`, each cell `cell` units, or the nearest
 * whole pixels, with its outline round it; at `alpha` */
void meshart_draw(SDL_Renderer *r, meshart_thing t, const SDL_Rect *box, int cell, Uint8 alpha);

/* The network, across `box`: a laptop, this handheld in the middle, a phone
 * and a server, and the two ways between them, moving while `live` */
#define MESHART_NETWORK_H 300
void meshart_network(SDL_Renderer *r, const SDL_Rect *box, bool live, unsigned now);

#endif
