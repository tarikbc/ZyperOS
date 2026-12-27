/* SPDX-License-Identifier: GPL-3.0-only */
/* A port that closed as it started, for the launcher that comes back after
 * it: what launch.sh left of its run, why it closed (src/portwhy.h), and the
 * question that says so (src/confirmq.h's CQ_WHY_*, DESIGN.md 11.33). No
 * screen here: port_after_run (src/launch_screen.c) shows it, and `make
 * check-portwhy` holds this to files of its own. */
#ifndef ZYPEROS_PORTCLOSED_H
#define ZYPEROS_PORTCLOSED_H

#include <stdbool.h>

#include "confirmq.h"

/* launch.sh's record of the last run of a port, never of PortMaster (PM_RAN,
 * src/pminstall.h) nor of an emulator's script: "SECONDS STATUS" and, on a
 * line of its own, the script's path. The seconds are of the uptime's clock,
 * which a time set over the network does not move, and of the last start, a
 * new Display being one */
#define PORT_RAN "/tmp/zyperos_port_ran"

typedef struct {
	long seconds;
	int status;
	char path[1024];
} port_ran;

/* The record at `file`, false when there is none or it is not whole */
bool port_ran_read(const char *file, port_ran *r);

/* What to say of that run: its part of the log `log` read, the last a port
 * has there, and its runtimes looked for in `libs`, PortMaster's folder of
 * them. `name` gets the library the question names, or "". CQ_COUNT for
 * nothing to say: it closed well, or why is not sure; and for a runtime that
 * is not on the card, which `name` then has, for the log. */
cq_id port_closed_why(const port_ran *r, const char *log, const char *libs, char *name, int n);

#endif
