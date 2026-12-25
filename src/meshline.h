/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHLINE_H
#define ZYPEROS_MESHLINE_H

/* A private network's status, as its program says it: one JSON object a
 * line (meshnet/proto.rs). No SDL and no system calls: tools/mesh-check.c. */

#include <stdbool.h>

typedef enum {
	MS_NEED_TOKEN,  /* not signed in, or the sign-in was refused */
	MS_JOINING,
	MS_UP,
	MS_KNOWN_ONLY,  /* the sign-in ended: the devices known by then still connect */
	MS_FAILED
} mesh_state;

typedef enum {
	MW_NONE,
	MW_TOKEN,       /* the service refused the token */
	MW_OFFLINE,     /* the service did not answer */
	MW_SERVICE,     /* it answered with an error */
	MW_TUNNEL,      /* the kernel gave no tunnel */
	MW_FULL,        /* the account has all the devices it may have */
	MW_REMOVED      /* the player took this handheld off the network elsewhere */
} mesh_why;

#define MESH_DEVICES 64

typedef struct {
	char name[64];
	char addr[16];
	char os[16];
	bool online;
	long long seen;  /* when it was last connected here, 0 never */
} mesh_device;

typedef struct {
	mesh_state state;
	mesh_why why;
	char name[64], addr[16];     /* this handheld's own there */
	mesh_device dev[MESH_DEVICES];
	int ndev;
} mesh_status;

/* A line into out. False, and out as it was, for a line that is no status. */
bool meshline_read(const char *line, mesh_status *out);

#endif
