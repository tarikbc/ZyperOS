/* SPDX-License-Identifier: GPL-3.0-only */
/* Why a port closed, from what its run left in ZyperOS's log: beside
 * pm_failure (src/pminstall.h), which reads PortMaster's own.
 *
 * A port's exit code says nothing: its script goes on after its game failed
 * and ends with 0. Its words do, as nearly every PortMaster script sends what
 * it prints to the log. Only what is sure has a name here: the loader's own
 * line, the shell's own line, the kernel's own line. A missing file, an
 * error of the graphics driver's or a word of the game's is in the logs of
 * ports that ran well too, so none of those is a cause (PORTWHY_NONE).
 *
 * Nothing here opens a file or draws: a line at a time is given to it, so a
 * long run's part of the log needs no memory, and `make check-portwhy` holds
 * it to lines of real runs. */
#ifndef ZYPEROS_PORTWHY_H
#define ZYPEROS_PORTWHY_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	PORTWHY_NONE,
	PORTWHY_LIBRARY,          /* name: a library the system does not have */
	PORTWHY_OLD_PORT,         /* name: a library the port brings, too old */
	PORTWHY_OLD_SYSTEM,       /* name: the system's, too old for the port */
	PORTWHY_RUNTIME,          /* name: a PortMaster runtime not on the card */
	PORTWHY_RETROARCH,        /* the port is a script around RetroArch */
	PORTWHY_PORTMASTER,       /* PortMaster is not there, or not whole */
	PORTWHY_MEMORY,           /* the kernel ended it: no memory left */
	PORTWHY_FILES,            /* the kernel could not read the card or a runtime */
	PORTWHY_CRASH,            /* a program of the port's ended by a signal */
} portwhy_cause;

typedef struct {
	portwhy_cause cause;
	char name[64];            /* as its comment above says, else "" */
} portwhy;

/* One line of the port's part of the log, `n` bytes, with no line end. The
 * first cause stays, as what follows comes of it; a crash gives way to any
 * other. Start from a portwhy of zeros. */
void portwhy_line(portwhy *w, const char *line, size_t n);
/* The same of a text of whole lines */
void portwhy_text(portwhy *w, const char *text);

#endif
