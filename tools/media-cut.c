/* SPDX-License-Identifier: GPL-3.0-only */
/* src/mediafile.c as it is, for check-media, but for the power that goes just
 * before the media_cut-th step of a change of covers, or a card that takes no
 * more from the media_full-th on: the new picture written, a file renamed, or
 * the records written. The launcher has no such hook. */
#include "../src/artsrc.h"
#include "../src/card2io.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

/* 0: never. With media_full_once it takes the next one again. */
int media_cut, media_full, media_refused;
bool media_full_once;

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

static int cut_rename(const char *from, const char *to)
{
	return step() ? -1 : card2io_rename(from, to);
}

static bool cut_records(const char *folder, const char *name, const art_source *shelf, const art_source *before)
{
	return !step() && artsrc_records(folder, name, shelf, before);
}

#define fwrite cut_fwrite
#define card2io_rename cut_rename
#define artsrc_records cut_records
#include "../src/mediafile.c"
