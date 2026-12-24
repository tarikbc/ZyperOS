/* See procrecords.h. */
#include "procrecords.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "leftover.h"
#include "procfile.h"
#include "recsum.h"
#include "safemove.h"

static bool is_new(const char *name)
{
	size_t n = strlen(name), k = strlen(RECSUM_NEW);

	return n > k && !strcmp(name + n - k, RECSUM_NEW);
}

/* The new ones that no note speaks for. False: one is still there */
static bool drop_new(const char *dir)
{
	struct dirent *e;
	char name[NAME_MAX + 1];
	bool ok = true;
	DIR *d = opendir(dir);

	if (!d) return errno == ENOENT;
	while ((e = readdir(d))) {
		if (!is_new(e->d_name)) continue;
		snprintf(name, sizeof name, "%.*s", (int)(strlen(e->d_name) - strlen(RECSUM_NEW)), e->d_name);
		if (leftover_drop_at(dirfd(d), e->d_name, dirfd(d), name) != 0) ok = false;
	}
	closedir(d);
	return ok;
}

/* What a cut left of the note's writing, before the note is written, or goes */
static bool note_clear(const char *note)
{
	char tmp[NAME_MAX + 1];
	const char *name;
	int  dir = safemove_folder(note, &name);
	bool ok;

	if (dir < 0) return errno == ENOENT;
	ok = (size_t)snprintf(tmp, sizeof tmp, "%s.tmp", name) < sizeof tmp && leftover_drop_at(dir, tmp, dir, name) == 0;
	close(dir);
	return ok;
}

/* `name` in the open folder `dir` goes: deleted, or aside where a kept file of
 * its own may be on its data */
static bool gone(int dir, const char *name)
{
	const int r = leftover_apart_at(dir, name);

	return r > 0 || (r == 0 && (unlinkat(dir, name, 0) == 0 || errno == ENOENT));
}

static bool note_drop(const char *note)
{
	const char *name;
	int  dir;
	bool ok;

	if (!note_clear(note)) return false;
	if ((dir = safemove_folder(note, &name)) < 0) return errno == ENOENT;
	ok = gone(dir, name);
	close(dir);
	return ok;
}

/* A card check gives the data that two names share to one of them and empties
 * the other. The note is whole from its writing on, so an empty one is that */
static void note_back(const char *note)
{
	struct stat st, t;
	const char *name;
	char tmp[2048];
	int  dir;

	if (stat(note, &st) || st.st_size || (size_t)snprintf(tmp, sizeof tmp, "%s.tmp", note) >= sizeof tmp) return;
	if (!stat(tmp, &t) && t.st_size) {
		safe_rename(tmp, note);
	/* or it is kept aside already. One of long ago speaks for files that
	 * are not so any more, and is given up */
	} else if ((dir = safemove_folder(note, &name)) >= 0) {
		leftover_return_at(dir, name);
		close(dir);
	}
}

/* The sums of `from`'s files whose names start with `prefix`, a line each:
 * `mark`, the sum, the name without the prefix */
static bool note_sums(FILE *f, const char *from, const char *prefix, const char *mark)
{
	const size_t k = strlen(prefix);
	struct dirent *e;
	struct stat st;
	uint64_t h;
	char a[2048];
	DIR *d = opendir(from);
	bool ok = true;

	if (!d) return errno == ENOENT;
	while (ok && (e = readdir(d))) {
		if (strncmp(e->d_name, prefix, k) || recsum_not_one(e->d_name)) continue;
		ok = (size_t)snprintf(a, sizeof a, "%s/%s", from, e->d_name) < sizeof a && stat(a, &st) == 0;
		if (!ok || !S_ISREG(st.st_mode)) continue;
		ok = !strchr(e->d_name, '\n') && recsum_file(a, e->d_name + k, &h) &&
		     fprintf(f, "%s%016llx %s\n", mark, (unsigned long long)h, e->d_name + k) > 0;
	}
	closedir(d);
	return ok;
}

/* The note's folder, a line, then its files, a line each; then what each
 * file was that is to go (WAS) and what each new one is (NEW); its last line
 * is a "/". No file's name has one: without it the note is not whole */
#define WAS "/o "
#define NEW "/n "
static bool note_write(const char *note, const char *work, const char *dir)
{
	char tmp[2048], up[2048], *cut;
	struct dirent *e;
	DIR  *d;
	FILE *f;
	bool ok;

	if (strchr(dir, '\n') || (size_t)snprintf(tmp, sizeof tmp, "%s.tmp", note) >= sizeof tmp) return false;
	if (!note_clear(note) || !(d = opendir(work))) return false;
	if (!(f = fopen(tmp, "we"))) { closedir(d); return false; }
	ok = fprintf(f, "%s\n", dir) > 0;
	while (ok && (e = readdir(d))) {
		if (strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX))) continue;
		ok = !strchr(e->d_name, '\n') && fprintf(f, "%s\n", e->d_name + strlen(PF_RECORD_PREFIX)) > 0;
	}
	closedir(d);
	ok = ok && note_sums(f, dir, "", WAS) && note_sums(f, work, PF_RECORD_PREFIX, NEW);
	ok = ok && fputs("/\n", f) >= 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	if (fclose(f) != 0) ok = false;
	if (!ok || safe_rename(tmp, note) == SAFEMOVE_NOT) { unlink(tmp); return false; }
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

/* The file `path`, `name` in the folder, is as the note says: with the state's
 * sum, or for `old` the one it had before the load. False with `*ok` false:
 * not read */
static bool as_noted(FILE *f, const char *path, const char *name, bool old, bool *ok)
{
	char s[1024], was[1024], new[1024];
	uint64_t h;

	if (!recsum_file(path, name, &h)) { *ok = false; return false; }
	snprintf(was, sizeof was, WAS "%016llx %s", (unsigned long long)h, name);
	snprintf(new, sizeof new, NEW "%016llx %s", (unsigned long long)h, name);
	rewind(f);
	while (line(f, s, sizeof s) && strcmp(s, "/"))
		if ((old && !strcmp(s, was)) || !strcmp(s, new)) return true;
	return false;
}

/* The game wrote its records since the note: the card was in a ZyperOS that
 * does not know the note, and was played there. What a cut leaves is each file
 * as it was, or the state's, or the state's still beside its place. A folder
 * that is gone is one too: the game is not there any more. False with `*ok`
 * false: something could not be read, and nothing is known */
static bool played_since(FILE *f, const char *dir, bool *ok)
{
	char  s[1024], a[2048], b[2048];
	struct dirent *e;
	struct stat st;
	bool  since = false;
	DIR  *d = opendir(dir);

	if (!d) {
		if (errno != ENOENT) { *ok = false; return false; }
		/* A state with no records has no folder to make either */
		rewind(f);
		line(f, s, sizeof s);
		return line(f, s, sizeof s) && s[0] != '/';
	}
	for (errno = 0; *ok && !since && (e = readdir(d)); errno = 0) {
		if (recsum_not_one(e->d_name)) continue;
		if ((size_t)snprintf(a, sizeof a, "%s/%s", dir, e->d_name) >= sizeof a || stat(a, &st)) *ok = false;
		/* Emptied by a card check, its data under the new name: not played */
		else if (S_ISREG(st.st_mode) && !st.st_size &&
		         (size_t)snprintf(b, sizeof b, "%s/%s" RECSUM_NEW, dir, e->d_name) < sizeof b &&
		         stat(b, &st) == 0 && st.st_size)
			continue;
		else if (S_ISREG(st.st_mode)) since = !as_noted(f, a, e->d_name, true, ok);
	}
	if (*ok && !since && errno) *ok = false;
	closedir(d);
	if (!*ok) return false;
	rewind(f);
	line(f, s, sizeof s);
	while (!since && line(f, s, sizeof s) && s[0] != '/')
		since = (size_t)snprintf(a, sizeof a, "%s/%s", dir, s) < sizeof a &&
		        (size_t)snprintf(b, sizeof b, "%s/%s" RECSUM_NEW, dir, s) < sizeof b &&
		        access(a, F_OK) != 0 && access(b, F_OK) != 0;
	return since;
}

/* The state's record `name`, in the open folder `at`, to its place in `dir`,
 * where it may be already, before the cut */
static bool put_record(FILE *f, int at, const char *dir, const char *name)
{
	char new[NAME_MAX + 1], path[2048];
	struct stat st;
	bool ok = true;

	if ((size_t)snprintf(new, sizeof new, "%s" RECSUM_NEW, name) >= sizeof new ||
	    (size_t)snprintf(path, sizeof path, "%s/%s", dir, name) >= sizeof path)
		return false;
	if (fstatat(at, new, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT && !fstatat(at, name, &st, 0);
	/* Both names, and the place holds it: they may be one data, and a rename
	 * over it would free that */
	if (!fstatat(at, name, &st, 0) && as_noted(f, path, name, false, &ok))
		return leftover_drop_at(at, new, at, name) == 0;
	/* The old one is not written over where a kept file may be on its data;
	 * for that moment the note has the new one */
	return ok && leftover_apart_at(at, name) >= 0 && safemove_synced_at(at, new, at, name) != SAFEMOVE_NOT;
}

/* A record that a card check emptied, its data kept aside earlier: it has it
 * back. A kept file stays for good, so it can be of any age: not where the
 * note has the record empty, nor where the new name has the data. False: not
 * known */
static bool give_back(FILE *f, int at, const char *dir, const char *name)
{
	char new[NAME_MAX + 1], path[2048];
	struct stat st;
	bool ok = true;

	if (fstatat(at, name, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT;
	if (!S_ISREG(st.st_mode) || st.st_size) return true;
	if ((size_t)snprintf(new, sizeof new, "%s" RECSUM_NEW, name) >= sizeof new ||
	    (size_t)snprintf(path, sizeof path, "%s/%s", dir, name) >= sizeof path)
		return false;
	if (!fstatat(at, new, &st, AT_SYMLINK_NOFOLLOW)) {
		if (st.st_size) return true;
	} else if (errno != ENOENT) {
		return false;
	}
	if (as_noted(f, path, name, true, &ok) || !ok) return ok;
	return leftover_return_at(at, name) >= 0;
}

/* `since`: the game's own records were left, for they are newer */
static bool finish(const char *note, bool *since)
{
	char  dir[1024], s[1024], a[2048];
	struct dirent *e;
	struct stat st;
	bool  whole = false, ok = true;
	long  next;
	DIR  *d;
	FILE *f;
	int   at;

	*since = false;
	note_back(note);
	f = fopen(note, "re");
	if (!f) return errno == ENOENT;
	if (line(f, dir, sizeof dir))
		while (line(f, s, sizeof s)) whole = !strcmp(s, "/");
	/* Never half a note: it was renamed to here whole */
	if (!whole) { fclose(f); return false; }
	at = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	rewind(f);
	line(f, s, sizeof s);
	while (at >= 0 && line(f, s, sizeof s) && s[0] != '/') {
		next = ftell(f);
		if (!give_back(f, at, dir, s)) ok = false;
		fseek(f, next, SEEK_SET);
	}
	if (at >= 0) close(at);
	if (ok) *since = played_since(f, dir, &ok);
	/* The note stays, for a start that can read them */
	if (!ok) { *since = false; fclose(f); return false; }
	if (*since) {
		fclose(f);
		drop_new(dir);
		return note_drop(note);
	}
	rewind(f);
	line(f, s, sizeof s);
	at = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	while (line(f, s, sizeof s) && s[0] != '/') {
		next = ftell(f);
		if (at < 0 || !put_record(f, at, dir, s)) ok = false;
		fseek(f, next, SEEK_SET);
	}
	if (at >= 0) close(at);
	/* All in their places: any other new one is no state's */
	ok = ok && drop_new(dir);
	/* What the state has not, after its own are there */
	if ((d = opendir(dir))) {
		while (ok && (e = readdir(d))) {
			if ((size_t)snprintf(a, sizeof a, "%s/%s", dir, e->d_name) >= sizeof a || stat(a, &st) ||
			    !S_ISREG(st.st_mode) || recsum_not_one(e->d_name) || in_note(f, e->d_name))
				continue;
			if (!gone(dirfd(d), e->d_name)) ok = false;
		}
		closedir(d);
		ok = pf_dir_sync(dir) && ok;
	} else if (errno != ENOENT) {
		ok = false;
	}
	fclose(f);
	return ok && note_drop(note);
}

bool pr_finish(const char *note)
{
	bool since;

	return finish(note, &since);
}

#define NOTES ".records"
bool pr_note(const char *key, const char *dir, char *out, size_t n)
{
	uint64_t h = 0xcbf29ce484222325ULL;

	for (; *dir; dir++) h = (h ^ (unsigned char)*dir) * 0x100000001b3ULL;
	return (size_t)snprintf(out, n, "%s" NOTES ".%016llx", key, (unsigned long long)h) < n;
}

int pr_finish_all(const char *key)
{
	char  up[2048], own[256], note[2048];
	struct dirent *e;
	char *cut;
	int   left = 0;
	DIR  *d;

	if ((size_t)snprintf(up, sizeof up, "%s", key) >= sizeof up || !(cut = strrchr(up, '/'))) return 0;
	if ((size_t)snprintf(own, sizeof own, "%s" NOTES, cut + 1) >= sizeof own) return 0;
	*cut = '\0';
	if (!(d = opendir(up))) return errno != ENOENT;
	while ((e = readdir(d))) {
		const size_t n = strlen(e->d_name);

		/* One cut off as it was written (.tmp) spoke for nothing yet */
		if (strncmp(e->d_name, own, strlen(own)) || (n > 4 && !strcmp(e->d_name + n - 4, ".tmp"))) continue;
		if ((size_t)snprintf(note, sizeof note, "%s/%s", up, e->d_name) >= sizeof note || !pr_finish(note)) left++;
	}
	closedir(d);
	return left;
}

bool pr_put(const char *work, const char *dir, const char *note)
{
	char a[2048], b[2048];
	struct dirent *e;
	DIR *d;
	bool ok = true;
	bool  since;

	/* One that was cut off is not this one's to forget */
	if (!pr_finish(note) || !(d = opendir(work))) return false;
	/* None is written over: it may be on a record's data */
	if (!drop_new(dir)) { closedir(d); return false; }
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
		note_drop(note);
		drop_new(dir);
		return false;
	}
	if (finish(note, &since) && !since) return true;
	/* The game that ran goes on and writes its own again: a later start must
	 * not put these over them */
	note_drop(note);
	return false;
}
