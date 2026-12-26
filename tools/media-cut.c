/* SPDX-License-Identifier: GPL-3.0-only */
/* src/mediafile.c as it is, for check-media, but for the power that goes just
 * before the media_cut-th step of a change of covers, or a card that takes no
 * more from the media_full-th on: the new picture written, a file renamed, or
 * the records written. Or for a file that comes to media_meanwhile while the
 * records are written, as File Transfer brings one. media_list_full is a
 * system card with no room for the renames' list, and media_unsynced a card
 * that renames and does not write out. The launcher has no such hook. */
#include "../src/artsrc.h"
#include "../src/card2io.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

/* 0: never. With media_full_once it takes the next one again. */
int media_cut, media_full, media_refused;
bool media_full_once;
const char *media_meanwhile;      /* once */
bool media_list_full, media_unsynced;

/* Goes with the power, or true on a full card */
static bool step(void)
{
	if (media_cut && !--media_cut) _exit(9);
	if (!media_full) return false;
	if (media_full > 1) {
		media_full--;
		return false;
	}
	if (media_full_once) media_full = 0;
	media_refused++;
	errno = ENOSPC;
	return true;
}

static size_t cut_fwrite(const void *p, size_t size, size_t n, FILE *f)
{
	return media_full && step() ? 0 : fwrite(p, size, n, f);
}

static bool refused_for_room(void)
{
	if (media_list_full) errno = ENOSPC;
	return media_list_full;
}

static bool cut_list_full(void) { return media_list_full; }

static int cut_rename(const char *from, const char *to)
{
	int r = step() || refused_for_room() ? -1 : card2io_rename(from, to);

	return !r && media_unsynced ? 1 : r;
}

static int cut_place_new(const char *got, const char *part, const char *dest)
{
	return refused_for_room() ? -1 : card2io_place_new(got, part, dest);
}

static int cut_rename_out(const char *from, const char *to)
{
	return step() ? -1 : card2io_rename_out(from, to);
}

static bool cut_records(const char *folder, const char *name, const art_source *shelf, const art_source *before)
{
	bool ok = !step() && artsrc_records(folder, name, shelf, before);
	FILE *f = media_meanwhile ? fopen(media_meanwhile, "wb") : NULL;

	media_meanwhile = NULL;
	if (f) {
		fputs("the player's own, meanwhile", f);
		fclose(f);
	}
	return ok;
}

#define fwrite cut_fwrite
#define card2io_rename cut_rename
#define card2io_rename_out cut_rename_out
#define card2io_place_new cut_place_new
#define card2io_list_full cut_list_full
#define artsrc_records cut_records
#include "../src/mediafile.c"
