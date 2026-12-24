/* See procrecords.h. */
#include "procrecords.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "procfile.h"
#include "recsum.h"

static bool is_new(const char *name)
{
	size_t n = strlen(name), k = strlen(RECSUM_NEW);

	return n > k && !strcmp(name + n - k, RECSUM_NEW);
}

/* The new ones that no note speaks for */
static void drop_new(const char *dir)
{
	struct dirent *e;
	char a[2048];
	DIR *d = opendir(dir);

	if (!d) return;
	while ((e = readdir(d)))
		if (is_new(e->d_name) && (size_t)snprintf(a, sizeof a, "%s/%s", dir, e->d_name) < sizeof a) unlink(a);
	closedir(d);
}

/* The note's folder, a line, then its files, a line each; its last line is
 * a "/", which is no file's name: without it the note is not whole */
static bool note_write(const char *note, const char *work, const char *dir)
{
	char tmp[2048], up[2048], *cut;
	struct dirent *e;
	DIR  *d;
	FILE *f;
	bool ok;

	if (strchr(dir, '\n') || (size_t)snprintf(tmp, sizeof tmp, "%s.tmp", note) >= sizeof tmp) return false;
	if (!(d = opendir(work))) return false;
	if (!(f = fopen(tmp, "we"))) { closedir(d); return false; }
	ok = fprintf(f, "%s\n", dir) > 0;
	while (ok && (e = readdir(d))) {
		if (strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX))) continue;
		ok = !strchr(e->d_name, '\n') && fprintf(f, "%s\n", e->d_name + strlen(PF_RECORD_PREFIX)) > 0;
	}
	closedir(d);
	ok = ok && fputs("/\n", f) >= 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (fclose(f) != 0) ok = false;
	if (!ok || rename(tmp, note) != 0) { unlink(tmp); return false; }
	snprintf(up, sizeof up, "%s", note);
	if ((cut = strrchr(up, '/'))) *cut = '\0';
	return pf_dir_sync(cut ? up : ".");
}

/* A line of the note, or false at its end */
static bool line(FILE *f, char *s, size_t n)
{
	if (!fgets(s, (int)n, f)) return false;
	s[strcspn(s, "\n")] = '\0';
	return true;
}

static bool in_note(FILE *f, const char *name)
{
	char s[1024];

	rewind(f);
	if (!line(f, s, sizeof s)) return false;
	while (line(f, s, sizeof s) && strcmp(s, "/"))
		if (!strcmp(s, name)) return true;
	return false;
}

bool pr_finish(const char *note)
{
	char  dir[1024], s[1024], a[2048], b[2048];
	struct dirent *e;
	struct stat st;
	bool  whole = false, ok = true;
	DIR  *d;
	FILE *f = fopen(note, "re");

	if (!f) return errno == ENOENT;
	if (line(f, dir, sizeof dir))
		while (line(f, s, sizeof s)) whole = !strcmp(s, "/");
	/* Never half a note: it was renamed to here whole */
	if (!whole) { fclose(f); return false; }
	rewind(f);
	line(f, s, sizeof s);
	while (line(f, s, sizeof s) && strcmp(s, "/")) {
		if ((size_t)snprintf(a, sizeof a, "%s/%s" RECSUM_NEW, dir, s) >= sizeof a ||
		    (size_t)snprintf(b, sizeof b, "%s/%s", dir, s) >= sizeof b ||
		    /* In its place already, before the cut */
		    (rename(a, b) != 0 && (errno != ENOENT || access(b, F_OK) != 0)))
			ok = false;
	}
	/* What the state has not, after its own are there */
	if ((d = opendir(dir))) {
		while (ok && (e = readdir(d))) {
			if ((size_t)snprintf(a, sizeof a, "%s/%s", dir, e->d_name) >= sizeof a || stat(a, &st) ||
			    !S_ISREG(st.st_mode) || in_note(f, e->d_name))
				continue;
			if (unlink(a) != 0) ok = false;
		}
		closedir(d);
		ok = pf_dir_sync(dir) && ok;
	} else if (errno != ENOENT) {
		ok = false;
	}
	fclose(f);
	return ok && unlink(note) == 0;
}

bool pr_put(const char *work, const char *dir, const char *note)
{
	char a[2048], b[2048];
	struct dirent *e;
	DIR *d;
	bool ok = true;

	/* One that was cut off is not this one's to forget */
	if (!pr_finish(note) || !(d = opendir(work))) return false;
	drop_new(dir);
	while (ok && (e = readdir(d))) {
		if (strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX))) continue;
		/* The app makes the folder with a game's first record */
		if (mkdir(dir, 0755) != 0 && errno != EEXIST) { ok = false; break; }
		ok = (size_t)snprintf(a, sizeof a, "%s/%s", work, e->d_name) < sizeof a &&
		     (size_t)snprintf(b, sizeof b, "%s/%s" RECSUM_NEW, dir, e->d_name + strlen(PF_RECORD_PREFIX)) < sizeof b &&
		     pf_copy(a, b, true);
	}
	closedir(d);
	if (ok && access(dir, F_OK) == 0) ok = pf_dir_sync(dir);
	if (!ok || !note_write(note, work, dir)) {
		unlink(note);
		drop_new(dir);
		return false;
	}
	if (pr_finish(note)) return true;
	/* The game that ran goes on and writes its own again: a later start must
	 * not put these over them */
	unlink(note);
	return false;
}
