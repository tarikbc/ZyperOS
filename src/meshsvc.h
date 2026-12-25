/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHSVC_H
#define ZYPEROS_MESHSVC_H

/* The private networks a player may already have, one line each: all the
 * launcher knows that differs between them. The program behind each speaks
 * the same lines (meshnet/proto.rs), so everything else is one code
 * (src/meshd.c, src/mesh_screen.c). An image without a service's program
 * shows nothing of it. */

typedef struct {
	const char *id;       /* its folder's name on the card, and its word in the image's "has" line */
	const char *name;     /* as its maker writes it, never translated */
	const char *program;
	const char *env;      /* another program in its place, for the checks and a test card */
	/* The program's arguments after its name, up to max with their NULL:
	 * the socket the launcher listens on, the service's folder on the card
	 * and this handheld's name; the strings it makes go into buf */
	void (*args)(const char **argv, int max, const char *sock, const char *dir, const char *name,
	             char *buf, int n);
	/* The file in that folder that says the player is signed in */
	const char *state;
} mesh_service;

extern const mesh_service meshsvc_meshnet;

/* Every one, a NULL at the end */
extern const mesh_service *const mesh_services[];

#endif
