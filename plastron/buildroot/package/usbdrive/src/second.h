/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The second card as the drive's second LUN, on a handheld with a second
 * card slot (the R36S's TF2): the card is cardslot's (package/cardslot,
 * cardslot.h), and usbdrive borrows it for the export.
 *
 * cardslot alone mounts and unmounts the slot. usbdrive asks it to `hold`
 * the card (one word on its FIFO): cardslot unmounts it and says "held" in
 * its state file, or says why not ("refused hold busy": a program still has
 * a file open on it). usbdrive follows the state file with an inotify watch
 * on its folder, set before the request, until cardslot's next state; no
 * time is waited for. Only "held" lends the card: anything else (refused,
 * the card pulled out, cardslot started again and reading it) leaves the
 * drive with the system card alone. After the export usbdrive says
 * `release`, and cardslot reads the card again, checks it if the computer
 * left it dirty, and mounts it.
 *
 * A card cardslot cannot read (no exFAT, FAT or ext partition, or a mount
 * that failed) is lent too: the computer may read what the handheld cannot,
 * or format it. The LUN is the partition cardslot chose (`dev`), or with
 * none chosen the whole disk (`disk`).
 *
 * The rules (what the state file says, what to answer) are apart from the
 * system calls, and the requests and the wait take the files' paths, so
 * tests/second-check.c runs them on a stand-in FIFO and state file.
 */
#ifndef USBDRIVE_SECOND_H
#define USBDRIVE_SECOND_H

#include <stdbool.h>
#include <stddef.h>

/* What usbdrive reads of cardslot's state file (cardslot.h's lines) */
typedef struct {
	bool there;              /* a state line was read */
	unsigned long seq;       /* one more at each write since cardslot started */
	char state[16];          /* a CS_STATE_* word */
	char disk[32];           /* "mmcblk1" */
	char dev[64];            /* "/dev/mmcblk1p1", empty with no partition chosen */
	char label[64];          /* the filesystem's label, "" for none */
	char refused[64];        /* "hold busy": the last request it could not do */
} sc_state;

/* One state file's text; false (and out->there false) for text with no
 * state line. A line it does not know is skipped. */
bool sc_parse(const char *text, sc_state *out);

/* Whether cardslot can lend the card now: mounted, ejected (unmounted, in
 * the slot), unreadable or failed. Not while it is read or checked, held
 * already, or with no card. */
bool sc_lendable(const sc_state *s);

/* The answer to a hold asked when the state's seq was `asked`, from the
 * state read after a change: SC_WAIT while it is still that write;
 * SC_HELD for "held"; SC_NO for anything else cardslot wrote since, or no
 * state file at all. */
typedef enum { SC_WAIT, SC_HELD, SC_NO } sc_answer;
sc_answer sc_hold_answer(const sc_state *now, unsigned long asked);

/* The block device the LUN takes for a held card: `dev`, or the whole disk
 * (/dev/<disk>) with no partition chosen. False when there is neither. */
bool sc_lun_file(const sc_state *s, char *out, size_t n);

/* Whether /proc/mounts' text has `dev`, or a partition of it, mounted:
 * cardslot said held, and nothing of the card may be mounted when the
 * computer gets it (drive.h's fail closed) */
bool sc_mounted(const char *mounts, const char *dev);

/* The state file at `path`, read whole; false with out->there false when
 * there is none */
bool sc_read(const char *path, sc_state *out);

/* One request to cardslot ("hold" or "release", cardslot.h's CS_REQ_*): one
 * write of the word and a newline on the FIFO at `ctl`, never waiting for a
 * reader. False when no cardslot reads it (no FIFO, nobody on it) or the
 * write failed. */
bool sc_request(const char *ctl, const char *word);

/* The card held for the drive: when the state at `state_path` says it can
 * be lent, "hold" on `ctl`, then the state followed (inotify on its folder,
 * set before the request) until cardslot's answer. True when it was held,
 * with the state it was held in in *held. False at once when it cannot be
 * lent, when no cardslot reads the FIFO, or when the folder cannot be
 * watched; false when cardslot answers anything but "held". */
bool sc_hold(const char *ctl, const char *state_path, sc_state *held);

#endif
