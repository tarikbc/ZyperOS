/* SPDX-License-Identifier: GPL-3.0-only */
/* Is the process the resident's pid file names a Diatom, and how long has it
 * been there (src/resident.c). launch.sh's diatom_running asks the same. */
#pragma once

#include <stdbool.h>

/* `pid` in `proc` (/proc; a check gives its own). A Diatom by its name or
 * its command line, or one that launch.sh has just forked: a copy of
 * launch.sh, under launch.sh's name, until its exec has read Diatom's file
 * from the card. On a slow card that takes seconds, and taken for none it
 * got a second Diatom beside it for a game that resumes at the start, which
 * nothing ended.
 * `script` is launch.sh, the launcher's own parent: only a child of its
 * counts as its copy, so a number some other process has by now does not.
 * *age_ms (or NULL) is the time since its fork; UINT_MAX for no Diatom, or
 * where it cannot be read. */
bool diatom_pid_is(const char *proc, long pid, long script, unsigned *age_ms);
