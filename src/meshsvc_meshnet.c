/* SPDX-License-Identifier: GPL-3.0-only */
/* NordVPN's Meshnet: meshnet/'s program (src/meshsvc.h) */
#include <stdio.h>
#include <stdlib.h>

#include "meshsvc.h"

static void args(const char **argv, int max, const char *sock, const char *dir, const char *name, char *buf, int n)
{
	/* A stand-in for Nord's service (tools/nord-fake.py), for the checks */
	const char *api = getenv("ZYPEROS_MESH_API");
	int i = 0;

	snprintf(buf, (size_t)n, "%s/state.json", dir);
	if (max < 9) { argv[0] = NULL; return; }
	argv[i++] = "--socket"; argv[i++] = sock;
	argv[i++] = "--state";  argv[i++] = buf;
	argv[i++] = "--name";   argv[i++] = name;
	if (api && *api) { argv[i++] = "--api"; argv[i++] = api; }
	argv[i] = NULL;
}

const mesh_service meshsvc_meshnet = {
	.id = "meshnet",
	.name = "Meshnet",
	.program = "/usr/bin/zyper-meshnet",
	.env = "ZYPEROS_MESHNET",
	.args = args,
	.state = "state.json",
};
