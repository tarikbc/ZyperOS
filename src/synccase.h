/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCCASE_H
#define ZYPEROS_SYNCCASE_H

/* A game whose file names differ only in case between two handhelds: one
 * name, everywhere (DESIGN.md 11.83).
 *
 * A save, a state and a game's cheats are named after the game's file, and
 * two cards may spell one game two ways ("Sonic the Hedgehog (USA,
 * Europe).md" on my Pixel 2, "Sonic The Hedgehog (USA, Europe).md" on my
 * R36S). A card is exFAT, which takes the two for one name, so each card
 * holds one of them and cannot take the other: Syncthing says so for every
 * file of it ("remote ... uses different upper or lowercase characters than
 * local ...") and the handheld waits on them for good ("Syncing 99%, 2
 * items"), while a computer's case-sensitive disk holds both (2026-12-12:
 * Cheats/Genesis/.libretro/Sonic the Hedgehog (USA, Europe) and Sonic The
 * Hedgehog (USA, Europe), one .cht in each).
 *
 * So Sync takes such a clash as Syncthing reports it (its FolderErrors
 * event) and makes the two one name: of the two spellings, the newer in
 * Syncthing's global index (its time), a tie the first in byte order, a rule
 * every handheld works out the same from the same index. The handheld whose
 * spelling is not that one renames its file or folder to it (through a name
 * Sync's folders ignore, as exFAT renames a case alone only so), and its
 * index then has the old spelling deleted, which goes to the computer's
 * older copies; the other handheld renames nothing. Two copies with other
 * bytes then meet under one name as two versions do (src/syncconfl.h: the
 * start asks which to play). The game finds its files under its own spelling
 * still (exFAT finds a name in any case). A file replaced on the card is
 * renamed onto the name the card has (src/atomic.h, diatom/src/save.c), but
 * Linux's exfat names it as it was last looked up, and a game looks its
 * files up by its own spelling: measured on a loop-mounted exFAT, a clock
 * Diatom wrote went back to the game's case either way. So the handheld
 * keeps the names it renamed (sync/case-names.txt) and puts each back as a
 * game ends, and as Syncthing starts, before Syncthing looks at the folder:
 * Syncthing never sees the other spelling, and the two never take turns.
 * Such a rename goes through a temporary name for an instant, and Sync's
 * note of it (src/synchold.h) lets the next start do what is left of it
 * (synccase_end).
 *
 * A path comes from Syncthing, another device's name, and is not trusted to
 * stay inside the folder: a part that is empty, "." or "..", an absolute
 * path, or one of Sync's temporary names is refused, the card is read with
 * lstat and a link stops the walk (none is followed out of the folder), and
 * only a plain file or folder under plain folders of the root is renamed,
 * within its own folder. An exFAT card holds no links, but the rule does not
 * lean on that.
 *
 * POSIX only: tools/sync-check.c holds it on scratch folders, which may be
 * case-sensitive (Linux) or not (macOS). */

#include <stdbool.h>
#include <stddef.h>

/* The first part of `rel` (a path in the folder at `root`) that the card
 * has in another case: true, with that part's path as the card spells it
 * (`local`) and as `rel` spells it (`remote`), both from the folder's root
 * and the same up to it. False when every part is there as `rel` spells it,
 * or a part is not there in any case. */
bool synccase_clash(const char *root, const char *rel, char *local, size_t ln, char *remote, size_t rn);

/* Whether every device keeps `remote`'s spelling over `local`'s: the newer
 * by Syncthing's global time (unix seconds), a tie the first in byte order */
bool synccase_keep_remote(long long local_time, long long remote_time, const char *local, const char *remote);

/* `local` (a file or a folder, from `root`) renamed `remote`, a spelling of
 * it in another case, through "<remote>.zyperos-new", which Sync's folders
 * ignore; false when it could not be (nothing is lost: a step that fails
 * puts the name back) */
bool synccase_rename(const char *root, const char *local, const char *remote);
/* What is left of such a rename, done: true when the file has one of its two
 * names now, false when it has neither and nothing is under the temporary
 * one */
bool synccase_end(const char *root, const char *local, const char *remote);

#endif
