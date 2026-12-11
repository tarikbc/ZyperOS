/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The drive's function in the gadget, mass_storage.0, and its LUNs, each a
 * drive the computer sees: lun.0 the system card's games partition, and
 * while the second card is lent (second.h) lun.1 its partition. One
 * function with two LUNs is how f_mass_storage gives a computer two drives
 * at once, as a card reader with two slots does.
 *
 * configfs's rules for it (the kernel's f_mass_storage.c) set the order:
 *   - lun.0 is the function's own (a default group, made with the function
 *     and gone with it); lun.1 is made with mkdir, and only while the
 *     function is in no configuration (fsg_lun_make: EBUSY once linked);
 *   - a LUN's ro cannot change once it has a file (fsg_store_ro: EBUSY), so
 *     its file is set last;
 *   - lun.1 removed while the function is still in a configuration takes
 *     the whole gadget down (fsg_lun_drop unregisters it), so the link out
 *     of c.1 goes first, then lun.1, then the function (configfs refuses a
 *     group that still has a child made in it);
 *   - a LUN's file goes empty when the computer ejects that drive (START
 *     STOP UNIT with LoEj, do_start_stop) or the handheld takes its medium
 *     away (forced_eject).
 *
 * The gadget's folder is a parameter, so tests/luns-check.c runs these on a
 * stand-in folder with configfs's mkdir, rmdir, symlink and unlink faked.
 */
#ifndef USBDRIVE_LUNS_H
#define USBDRIVE_LUNS_H

#include <stdbool.h>

#define LUNS_MAX 2

typedef struct {
	const char *file;      /* its block device */
	const char *inquiry;   /* what the computer is told it is (inquiry.h) */
} luns_drive;

/* mass_storage.0 made in the gadget at `g` with the `n` drives as lun.0 to
 * lun.n-1, each removable, read-write, honoring FUA, with its inquiry and
 * then its file, and the function linked into c.1. Returns how many took
 * their file: `n`; fewer when a LUN after the first could not be made or
 * would not take its file (it is removed again, and the drive goes with
 * the ones before it); 0 when lun.0 would not take its file or the link
 * could not be made: not exported (luns_off takes it away). */
int luns_on(const char *g, const luns_drive *d, int n);

/* Every LUN's file let go, the function's link out of c.1, the LUNs after
 * the first removed (the last first), then the function, whatever of it is
 * there. The gadget is unbound before it (the caller's). False when a step
 * failed (the rest are still done). */
bool luns_off(const char *g);

/* Whether any of the first `n` LUNs still has its file: the computer has not
 * ejected every drive yet */
bool luns_any_file(const char *g, int n);

/* B: each of the `n` LUNs' medium taken away (forced_eject), as a computer
 * sees a card pulled from its reader */
void luns_eject(const char *g, int n);

#endif
