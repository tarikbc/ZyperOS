/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCBIOS_H
#define ZYPEROS_SYNCBIOS_H

/* What Syncs' BIOS group: the card's Bios/ folder, shared (DESIGN.md 11.83).
 * A DS state made with BIOS dumps does not load where the card runs
 * DSperate's free BIOS (src/dsbios.h), so a handheld that resumes another
 * one's game needs the same files. Four rules, each held whatever order
 * the handhelds meet in:
 *
 *   1. A file only one handheld has is copied to the others.
 *   2. Two of one name, one a size a good copy is and one not: the good
 *      one, everywhere. A file is judged by its size alone, by the name's
 *      firmware line (config/systems.cfg, as src/biosfile.h judges it); a
 *      name with no line is any size. A file of a wrong size is never sent:
 *      it is in the folder's ignore lines while it is there.
 *   3. Two of one name, both good, other bytes: the copy Sync already
 *      shares stays, and the other goes to the folder's older copies
 *      (.stversions), never to a conflict copy beside it. firmware.bin is
 *      the case: each DS console's own, with its owner's name and language.
 *   4. A file deleted on one handheld is never deleted on the others:
 *      Syncthing's ignoreDelete on this folder, which takes no delete from
 *      another device (Syncthing's docs, folder-ignoredelete, 1.29 to 2.1:
 *      "incoming updates with the delete flag set are ignored"); the folder
 *      reads as up to date where it is set, and the device that deleted
 *      sees the others needing the delete, which Sync does not count.
 *
 * Syncthing's own rule for two of one name is the newer by its time, the
 * other renamed a conflict copy beside it, which breaks 2 and 3: a handheld
 * joining with its own firmware.bin, newer, takes the name on every one
 * (measured, Syncthing 2.2.0, two of them on one loopback). So Sync owns
 * the folder's scans (no watcher, no rescan of Syncthing's own) and its
 * ignore lines, and keeps two lists in them:
 *
 *   - held: every file the folder had as Sync first gave it to Syncthing,
 *     none of them in this handheld's list for the others until another
 *     device's list of the folder is in. Then each is shared (no other
 *     has it, or the same bytes: Syncthing's blocksHash, which this
 *     computes the same way), or set aside into the older copies and the
 *     shared one taken (rule 3), or, the one there a wrong size where this
 *     is good (a computer's), shared as the newer;
 *   - a wrong size: never sent, and set aside once another device has a
 *     good one, which then comes (rule 2).
 *
 * A conflict copy that comes all the same (two handhelds that first shared
 * at once, a core writing its file on both while apart) goes to the older
 * copies, or takes the name when it is good and the file under the name is
 * not. The older copies keep the folder's paths (.stversions/dc/...).
 *
 * POSIX only, no SDL: tools/sync-check.c holds it on scratch folders. */

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "config.h"

#define SYNCBIOS_FOLDER "zyperos-bios"
#define SYNCBIOS_REL    300     /* a file's path in Bios/ */
#define SYNCBIOS_MAX    256     /* files looked at */

typedef enum {
	SBJ_ANY,     /* no firmware line names it: any size */
	SBJ_GOOD,    /* a size a good copy of its name is */
	SBJ_BAD,     /* not */
} syncbios_judged;

/* `rel` ("bios7.bin", "dc/dc_boot.bin") of `size` bytes, by the firmware
 * lines `fw` (systems_cfg's, `nfw` of them); a name's case does not count,
 * as on the card */
syncbios_judged syncbios_judge(const cfg_firmware *fw, int nfw, const char *rel, long long size);

typedef struct {
	char rel[SYNCBIOS_REL];
	long long size;
	time_t mtime;
	bool conflict;          /* a Syncthing conflict copy ("x.sync-conflict-...bin") */
} syncbios_file;

/* The files in `root` (its folders too, four deep), not Syncthing's own
 * (.stfolder, .stversions, .stignore), Sync's (*.zyperos-new) or the card
 * check's (FILE*.CHK); how many */
int syncbios_list(const char *root, syncbios_file *out, int max);

/* A conflict copy's name without its mark: "firmware.sync-conflict-
 * 20261212-185630-C4QU6PM.bin" is "firmware.bin"; false for a name that is
 * not one */
bool syncbios_conflict_of(const char *rel, char *out, size_t n);

/* The ignore lines Sync writes as Bios/.stignore: its own temporary files',
 * then the held names under "// held", then the ones of a wrong size under
 * "// wrong size" (a name in both, once). Each a path from the folder's
 * root, its pattern characters escaped. */
size_t syncbios_ignores(char *out, size_t n, char (*held)[SYNCBIOS_REL], int nheld,
                        char (*bad)[SYNCBIOS_REL], int nbad);
/* The held names in such a text; how many (at most `max`) */
int syncbios_held(const char *text, char (*out)[SYNCBIOS_REL], int max);

/* What a held file, or one of a wrong size, becomes once another device's
 * list is in */
typedef enum {
	SBS_HOLD,          /* kept as it is, not sent */
	SBS_SHARE,         /* sent: no other has it, or the same bytes */
	SBS_ASIDE,         /* into the older copies; the shared one comes */
	SBS_SHARE_NEWER,   /* sent as the newer of the two (the shared one is a wrong size) */
} syncbios_step;

typedef struct {
	bool there;               /* the folder's global copy: there, not deleted */
	long long size;
	syncbios_judged judged;
	bool same;                /* its bytes this file's (Syncthing's blocksHash) */
} syncbios_global;

syncbios_step syncbios_decide(syncbios_judged local, const syncbios_global *g);

/* A conflict copy against the file under its name: true when the copy takes
 * the name (it is good, and the file there a wrong size) */
bool syncbios_copy_wins(syncbios_judged copy, bool name_there, syncbios_judged name);

/* Syncthing's blocksHash of a file, as its REST API gives it (base64): the
 * SHA-256 of each block's SHA-256, blocks of 128 KiB under 250 MiB
 * (protocol.BlockSize); false when it cannot be read */
bool syncbios_blocks_hash(const char *path, char *b64, size_t n);

/* `rel` in `root` into root/.stversions under Syncthing's version name, at
 * `t` (src/syncconfl.h's names), its folders made; false when it could not
 * be moved (nothing is ever deleted) */
bool syncbios_aside(const char *root, const char *rel, time_t t);

#endif
