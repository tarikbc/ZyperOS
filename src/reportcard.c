/* SPDX-License-Identifier: GPL-3.0-only */
/* See reportcard.h. */
#include "reportcard.h"

#include "atomic.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* A pack being saved and an old one being moved, one after the other */
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

void reportcard_path(const char *card, char *out, size_t n)
{
	snprintf(out, n, "%s/%s/%s", card, REPORT_CARD_DIR, REPORT_CARD_PACK);
}

static void link_path(const char *user, char *out, size_t n)
{
	snprintf(out, n, "%s/%s", user, REPORT_CARD_LINK);
}

/* The pack's folder there, made where it is not: that one alone, never
 * ZyperOS's own above it, so with no card in nothing is made in its place */
static bool folder(const char *card)
{
	char dir[512];

	snprintf(dir, sizeof dir, "%s/%s", card, REPORT_CARD_DIR);
	return mkdir(dir, 0755) == 0 || errno == EEXIST;
}

/* A plain file there, and what it is */
static bool plain(const char *path, struct stat *st)
{
	return lstat(path, st) == 0 && S_ISREG(st->st_mode);
}

/* The folder that holds `path`, on the card: a name made, moved or removed in
 * it is there after a power cut. Not sync(), which waits for all that every
 * filesystem has to write, a game's copy to the card too, and the screen
 * removes a pack with somebody looking. A filesystem that cannot do it for a
 * folder alone gets the whole one */
static void settle(const char *path)
{
	const char *slash = strrchr(path, '/');
	char dir[512];
	int fd;

	snprintf(dir, sizeof dir, "%.*s", slash ? (int)(slash - path) : 0, path);
	if ((fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return;   /* no such folder: nothing in it */
	if (fsync(fd) != 0) sync();
	close(fd);
}

/* `from` copied to `to`, a temporary renamed into place (src/atomic.h) */
static bool copy(const char *from, const char *to)
{
	char buf[1 << 15];
	FILE *in, *out;
	size_t n;
	bool ok = true;

	if (!(in = fopen(from, "rb"))) return false;
	if (!(out = atomic_open(to, 0644))) {
		fclose(in);
		return false;
	}
	while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
	if (ferror(in)) ok = false;
	fclose(in);
	if (!ok) {
		atomic_abort(out, to);
		return false;
	}
	return atomic_commit(out, to);
}

bool reportcard_keep(const char *card, const char *user, const char *from, const char *link)
{
	char to[512], side[512], dir[512];
	FILE *f;
	bool ok;

	reportcard_path(card, to, sizeof to);
	link_path(user, side, sizeof side);
	pthread_mutex_lock(&g_mu);
	ok = folder(card) && copy(from, to);
	if (ok) {
		if ((f = atomic_open(side, 0644))) {
			fprintf(f, "%s\n", link);
			if (!atomic_commit(f, side)) unlink(side);
		}
		snprintf(dir, sizeof dir, "%s/%s", card, REPORT_CARD_DIR);
		settle(dir);     /* the pack's folder in ZyperOS's, when it is new */
		settle(to);
		settle(side);
	}
	pthread_mutex_unlock(&g_mu);
	return ok;
}

bool reportcard_info(const char *card, const char *user, char *link, size_t ln, long *bytes, long long *when)
{
	char p[512];
	struct stat st;
	FILE *f;

	reportcard_path(card, p, sizeof p);
	if (!plain(p, &st) || st.st_size <= 0) return false;
	if (bytes) *bytes = (long)st.st_size;
	if (when) *when = (long long)st.st_mtime;
	if (link && ln) {
		link[0] = '\0';
		link_path(user, p, sizeof p);
		if ((f = fopen(p, "r"))) {
			if (fgets(link, (int)ln, f)) link[strcspn(link, "\r\n")] = '\0';
			else link[0] = '\0';
			fclose(f);
		}
	}
	return true;
}

bool reportcard_remove(const char *card, const char *user)
{
	char p[512];
	bool had;

	reportcard_path(card, p, sizeof p);
	if ((had = unlink(p) == 0)) settle(p);
	link_path(user, p, sizeof p);
	if (unlink(p) == 0) settle(p);
	return had;
}

/* A step back waits for the next start (zyperos-update's note, which
 * update/apply.sh takes away): the folder that runs is about to be set aside */
static bool goes_back(const char *user)
{
	char p[512];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", user, REPORT_CARD_GOES_BACK);
	return plain(p, &st);
}

int reportcard_tidy(const char *card, const char *user)
{
	/* The card's top, until 1.1.3; and this folder as an update left it */
	static const char *const OLD[] = { REPORT_CARD_PACK, "ZyperOS.prev/logs/" REPORT_CARD_PACK };
	static const char *const HALF[] = { REPORT_CARD_PACK ".new", REPORT_CARD_DIR "/" REPORT_CARD_PACK ".new" };
	char to[512], from[512], dir[512];
	struct stat half;
	int found = 0;

	reportcard_path(card, to, sizeof to);
	pthread_mutex_lock(&g_mu);
	for (size_t i = 0; i < sizeof OLD / sizeof OLD[0]; i++) {
		struct stat old, now;
		bool ok;

		snprintf(from, sizeof from, "%s/%s", card, OLD[i]);
		if (!plain(from, &old)) continue;
		/* Roll Back put it at the top for the version before, and a launcher
		 * that comes up again before the restart, after a port, looks here
		 * once more: each pack stays where it is, the older ones too */
		if (goes_back(user)) continue;
		found++;
		/* An empty one is no pack: a save the power was cut in */
		if (old.st_size <= 0 || (plain(to, &now) && now.st_size > 0 && now.st_mtime >= old.st_mtime)) {
			ok = unlink(from) == 0;
			fprintf(stderr, "report: older logs at %s %s\n", OLD[i], ok ? "removed" : "could not be removed");
		} else {
			ok = folder(card) && rename(from, to) == 0;
			if (ok) {
				snprintf(dir, sizeof dir, "%s/%s", card, REPORT_CARD_DIR);
				settle(dir);
				settle(to);
			}
			fprintf(stderr, "report: the logs at %s %s %s\n", OLD[i], ok ? "are now in" : "could not move to",
			        REPORT_CARD_DIR);
		}
		/* Nothing written where nothing changed: a read-only or a full
		 * card finds the same pack at every start */
		if (ok) settle(from);
	}
	/* Half a pack, from a save the power was cut in (atomic_open's
	 * temporary), at the top or in the folder: of use to nobody, and logs
	 * all the same. A save under way holds g_mu, so it is never its own */
	for (size_t i = 0; i < sizeof HALF / sizeof HALF[0]; i++) {
		bool ok;

		snprintf(from, sizeof from, "%s/%s", card, HALF[i]);
		if (!plain(from, &half)) continue;
		found++;
		ok = unlink(from) == 0;
		fprintf(stderr, "report: half a pack at %s %s\n", HALF[i], ok ? "removed" : "could not be removed");
		if (ok) settle(from);
	}
	pthread_mutex_unlock(&g_mu);
	return found;
}
