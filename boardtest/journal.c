/* SPDX-License-Identifier: GPL-3.0-only */
/* The journal, STATE/tests/running on the card (boardtest.h has its lines):
 * there from before the script's first line to the end the player is shown,
 * so that after a restart, or without the launcher, it says which test was
 * stopped and what was answered. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "boardtest.h"

static bool state_path(const bt_run *r, const char *name, char out[PATH_MAX])
{
	if (snprintf(out, PATH_MAX, "%s%s", r->o->state, name) < PATH_MAX) return true;
	errno = ENAMETOOLONG;
	return false;
}

/* A folder's names on the disk, not only its files' bytes */
static bool flush_folder(const char *path)
{
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC), err;
	bool ok;

	if (fd < 0) return false;
	ok = !fsync(fd);
	err = errno;
	close(fd);
	errno = err;
	return ok;
}

/* The answers so far, from the run's own file */
static bool put_answers(const bt_run *r, FILE *to)
{
	char path[BT_PATH_MAX], *text = NULL;
	size_t cap = 0;
	FILE *f;
	bool ok;

	bt_path(r, "answers", path);
	f = fopen(path, "re");
	if (!f) return false;
	while (getline(&text, &cap, f) > 0) fprintf(to, "answer %s", text);
	ok = !ferror(f);
	free(text);
	fclose(f);
	return ok;
}

bool journal_write(bt_run *r)
{
	char dir[PATH_MAX], path[PATH_MAX], tmp[PATH_MAX];
	bool ok;
	FILE *f;
	int err;

	if (!state_path(r, "/tests", dir) || !state_path(r, "/tests/running", path) ||
	    !state_path(r, "/tests/running.new", tmp))
		return false;
	/* It would be two lines */
	if (strchr(r->o->file, '\n')) {
		errno = EINVAL;
		return false;
	}
	if (!mkdir(dir, 0755)) {
		if (!flush_folder(r->o->state)) return false;
	} else if (errno != EEXIST) {
		return false;
	}
	f = fopen(tmp, "we");
	if (!f) return false;
	fprintf(f, "file %s\nid %s\nitem %d\nname %s\n", r->o->file, r->h->id, r->h->item, r->h->name);
	if (r->step) fprintf(f, "step %d %d\n", r->step, r->total);
	ok = put_answers(r, f) && !ferror(f) && !fflush(f) && !fsync(fileno(f));
	err = errno;
	if (fclose(f) && ok) {
		ok = false;
		err = errno;
	}
	/* The run's first takes the place of an earlier test's, which must not be
	 * lost to a run that is then refused: a folder that does not flush says
	 * so before that. Should it say so only after, the new one goes, as the
	 * test it names never ran */
	if (ok && !r->journaled && !flush_folder(dir)) {
		ok = false;
		err = errno;
	}
	if (ok && !rename(tmp, path)) {
		if (flush_folder(dir)) return r->journaled = true;
		if (r->journaled) return false;
		err = errno;
		unlink(path);
	} else {
		if (ok) err = errno;
		unlink(tmp);
	}
	errno = err;
	return false;
}

bool journal_drop(const bt_run *r)
{
	char dir[PATH_MAX], path[PATH_MAX];

	return state_path(r, "/tests", dir) && state_path(r, "/tests/running", path) && !unlink(path) && flush_folder(dir);
}
