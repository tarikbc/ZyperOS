/* SPDX-License-Identifier: GPL-3.0-only */
/* The Cover and Video page's files on the card: where the cover, Before's
 * and the video are, Use as Cover and Put Back, and a video's length. Apart
 * from src/mediafetch.c, which talks to the sources, so tools/media-check.c
 * can hold them to a card of small files with no network, no SDL. The
 * declarations are in src/mediafetch.h. */
#include "mediafetch.h"
#include "card2io.h"
#include "monoclock.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MF_FILE_PATH 1600

bool mf_media_path(const char *roms, const char *folder, const char *stem,
                   const char *suffix, char *out, int n)
{
	int len = snprintf(out, (size_t)n, "%s/%s/.media/%s%s", roms, folder, stem, suffix);

	return len > 0 && len < n;
}

bool mf_before_path(const char *roms, const char *folder, const char *stem, char *out, int n)
{
	int len = snprintf(out, (size_t)n, "%s/%s/.media/.before/%s.png", roms, folder, stem);

	return len > 0 && len < n;
}

/* `to` is a file made new: what has the name is never written into */
static bool copy_file(const char *from, const char *to)
{
	FILE *in = card2io_fopen(from, "rb"), *out;
	char buf[16384];
	size_t n;
	bool ok = true;

	if (!in) return false;
	if (!(out = card2io_fopen_new(to))) { fclose(in); return false; }
	while ((n = fread(buf, 1, sizeof buf, in)) > 0)
		if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
	if (ferror(in)) ok = false;
	fclose(in);
	/* Whole on the card before it has a cover's name */
	if (fflush(out) != 0 || fsync(fileno(out)) != 0) ok = false;
	if (fclose(out) != 0) ok = false;
	if (!ok) card2io_unlink(to);
	return ok;
}

/* .media and .media/.before, made where they are not */
static void media_dirs(const char *roms, const char *folder)
{
	char p[MF_FILE_PATH];

	if (snprintf(p, sizeof p, "%s/%s/.media", roms, folder) < (int)sizeof p) card2io_mkdir(p, 0777);
	if (snprintf(p, sizeof p, "%s/%s/.media/.before", roms, folder) < (int)sizeof p) card2io_mkdir(p, 0777);
}

/* A cover and its record change together: held by whoever renames one, the
 * page on the main thread and art_shrink on its own */
static pthread_mutex_t g_files = PTHREAD_MUTEX_INITIALIZER;
/* mf_card_full's and mf_in_place's answers: the runs land on their own thread */
static _Atomic bool g_full, g_in_place;

bool mf_card_full(void) { return g_full; }
bool mf_in_place(void) { return g_in_place; }
void mf_notes_clear(void) { g_full = g_in_place = false; }

/* Where this thread's last rename was refused for want of room */
static void note_full(void)
{
	if (card2io_list_full()) g_full = true;
}

/* card2io_rename, with note_full */
static int renamed(const char *from, const char *to)
{
	int r = card2io_rename(from, to);

	if (r < 0) note_full();
	return r;
}

/* A file, 0 for none */
static long long size_of(const char *path)
{
	struct stat st;

	return card2io_stat(path, &st) == 0 && S_ISREG(st.st_mode) ? (long long)st.st_size : 0;
}

/* What was renamed into the folder `path` is in, on the card */
static void keep_folder_of(const char *path)
{
	char p[MF_FILE_PATH];
	char *slash;
	DIR *d;

	snprintf(p, sizeof p, "%s", path);
	if (!(slash = strrchr(p, '/'))) return;
	*slash = '\0';
	if (!(d = card2io_opendir(p))) return;
	(void)!fsync(dirfd(d));          /* a file system that syncs none is no failure */
	closedir(d);
}

/* The names a cover has while Put Back turns the two round, and still has when
 * the power went then. The second is for a game whose first is taken, by one
 * that has no place yet. */
static const char *const BETWEEN[] = { ".png.swap", ".png.swap2" };
#define BETWEENS (int)(sizeof BETWEEN / sizeof BETWEEN[0])

/* And the names of one that would go for good and may be the player's own */
static const char *const KEPT[] = { ".png.kept", ".png.kept2" };
#define KEPTS (int)(sizeof KEPT / sizeof KEPT[0])

/* The first of `names` that no file has */
static bool free_name(const char *roms, const char *folder, const char *stem, const char *const *names, int n,
                      char *out, int outn)
{
	struct stat st;

	for (int i = 0; i < n; i++)
		if (mf_media_path(roms, folder, stem, names[i], out, outn) && card2io_stat(out, &st) != 0 && errno == ENOENT)
			return true;
	return false;
}

/* A record that says a size, and not this one's */
static bool astray(const art_source *as, long long size)
{
	return as->src != AS_NONE && as->size > 0 && !artsrc_of(as, size);
}

/* How sure it is that a cover can be had again: 2, a source's by a record of
 * this very file; 1, by one from before records had sizes; 0, no source has
 * it as far as is known, the player's own */
static int again(const art_source *as, long long size)
{
	return artsrc_of(as, size) ? 2 : as->src != AS_NONE && !as->size;
}

static void settle(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH], before[MF_FILE_PATH], swap[MF_FILE_PATH];
	bool turned = false;
	const art_source none = { .src = AS_NONE };
	art_source now, was, a, b;
	long long n, w;

	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	if (!mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before))
		return;
	/* The power gone as Put Back turned the two round: one has no name but the
	 * one between. With no cover on the shelf it is the shelf's, not yet
	 * replaced; with none in .before the other is on the shelf already, and
	 * the records had not followed. With both there it stays as it is. */
	for (int i = BETWEENS - 1; i >= 0; i--) {      /* the second is the newer one */
		if (!mf_media_path(roms, folder, stem, BETWEEN[i], swap, sizeof swap) || !size_of(swap)) continue;
		if (!size_of(dest)) {
			card2io_rename(swap, dest);
		} else if (!size_of(before)) {
			media_dirs(roms, folder);
			if (card2io_rename(swap, before) < 0) continue;
			a = now;
			now = was;
			was = a;
			turned = true;
		}
	}
	n = size_of(dest);
	w = size_of(before);
	if (!turned && !astray(&now, n) && !astray(&was, w)) return;
	/* Each to the cover it is of, or to none. One that is not of its own file
	 * and is of the other's says more than no record there does. */
	a = astray(&was, w) && artsrc_of(&was, n) ? was : !astray(&now, n) ? now : none;
	b = astray(&now, n) && artsrc_of(&now, w) ? now : !astray(&was, w) ? was : none;
	artsrc_records(folder, stem, &a, &b);
}

void mf_file_settle(const char *roms, const char *folder, const char *stem)
{
	pthread_mutex_lock(&g_files);
	settle(roms, folder, stem);
	pthread_mutex_unlock(&g_files);
}

/* THE PICTURE IS COPIED IN BESIDE THE COVER, THEN RENAMED OVER IT, as a
 * fetch is (net.c's .part): the files it comes from are in RAM, another
 * filesystem, and a power cut during the copy leaves the cover there was.
 *
 * WHAT A POWER CUT LEAVES. The cover there was may be nowhere else, and it is
 * lost if what takes its place on the shelf is taken for one like it: the next
 * pick moves that to .before, over it. So the new picture's record is on the
 * card before the picture is, then the old cover is in .before, and only then
 * does the new one get its name. Between them the record is of a size that the
 * cover on the shelf has not, which makes that one the player's own. Where the
 * cover on the shelf goes for good, as one that can be had again, the record
 * has its size too, so it is not taken for the player's either.
 *
 * ONE OF THREE HAS NO PLACE: the cover on the shelf, or Before's. It goes for
 * good where its record is of that very file, as its source has it still. One
 * with no record is the player's own, and one whose record is from before they
 * had sizes may be, put there by hand over the source's: that is kept beside
 * the two, and with no name left for it nothing changes. */
bool mf_file_use(const char *roms, const char *folder, const char *stem, const char *from,
                 const art_source *as, char *dest, int destn)
{
	char pick[MF_FILE_PATH], before[MF_FILE_PATH], kept[MF_FILE_PATH];
	art_source rec = { .src = AS_NONE }, now, was;
	long long there, old;
	const char *gone;
	bool moved, sure;
	int r, unsynced = 0;

	mf_notes_clear();
	if (!from || !mf_media_path(roms, folder, stem, ".png", dest, destn) ||
	    !mf_media_path(roms, folder, stem, ".png.pick", pick, sizeof pick) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before))
		return false;
	media_dirs(roms, folder);
	/* A pick cut off can have left the cover's own data there (src/leftover.h) */
	if (card2io_drop(pick, dest) || !copy_file(from, pick)) return false;
	pthread_mutex_lock(&g_files);
	settle(roms, folder, stem);
	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	there = size_of(dest);
	old = size_of(before);
	/* The one that is the surer to be had again goes. The player's own is in
	 * .before after the first pick, and the second would put the first over
	 * it. */
	moved = there > 0 && (!old || again(&now, there) <= again(&was, old));
	gone = moved ? (old ? before : NULL) : there ? dest : NULL;
	sure = !gone || (moved ? again(&was, old) : again(&now, there)) == 2;
	if (!sure && !free_name(roms, folder, stem, KEPT, KEPTS, kept, sizeof kept)) goto no;
	if (as) {
		rec = *as;
		/* An artist's name with a "|" is one all the same: a record that
		 * cannot be written would refuse the cover */
		for (char *c = rec.by; *c; c++)
			if (*c == '|' || *c == '\n') *c = ' ';
		rec.size = size_of(pick);
		rec.small = moved || !sure ? 0 : there;
	}
	/* The records go as the files will: the shelf's to Before's */
	if (!artsrc_records(folder, stem, &rec, moved ? &now : &was)) goto no;
	if (!sure) {
		if ((r = renamed(gone, kept)) < 0) goto no;
		unsynced |= r;
		keep_folder_of(kept);
	} else if (gone && card2io_spare(gone, moved ? dest : before) < 0) {
		/* nor is one that goes the other's, after a rename cut off */
		goto no;
	}
	/* The two can be on one data after a cut rename: the one about to be
	 * written over goes to a kept name first */
	if (moved) {
		if (card2io_spare(before, dest) < 0 || (r = renamed(dest, before)) < 0) goto unkeep;
		unsynced |= r;
		keep_folder_of(before);
	} else if (card2io_spare(dest, before) < 0) {
		goto unkeep;
	}
	if ((r = renamed(pick, dest)) < 0) {
		if (moved && card2io_rename(before, dest) < 0) goto as_is;
		goto unkeep;
	}
	unsynced |= r;
	pthread_mutex_unlock(&g_files);
	/* In place; not said done before the card has it */
	g_in_place = unsynced;
	return !unsynced;
unkeep:
	if (!sure) card2io_rename(kept, gone);
no:
	artsrc_records(folder, stem, &now, &was);
as_is:                                 /* a card that takes nothing back: the records are of what is there */
	pthread_mutex_unlock(&g_files);
	card2io_unlink(pick);
	return false;
}

/* The folder and the name of the game whose cover is at `path`,
 * <roms>/<folder>/.media/<name>.png */
static bool cover_of(const char *path, char *folder, size_t fn, char *stem, size_t sn)
{
	const char *media = strstr(path, "/.media/"), *name, *from;
	size_t len;

	if (!media) return false;
	name = media + strlen("/.media/");
	len = strlen(name);
	if (strchr(name, '/') || len <= 4 || strcmp(name + len - 4, ".png") || len - 4 >= sn) return false;
	for (from = media; from > path && from[-1] != '/'; from--) ;
	if (from == media || (size_t)(media - from) >= fn) return false;
	snprintf(folder, fn, "%.*s", (int)(media - from), from);
	snprintf(stem, sn, "%.*s", (int)(len - 4), name);
	return true;
}

static bool same_file(const char *path, const struct stat *was)
{
	struct stat st;

	return card2io_stat(path, &st) == 0 && st.st_size == was->st_size && st.st_mtime == was->st_mtime;
}

bool mf_file_shrunk(const char *path, const char *tmp, const struct stat *was)
{
	char folder[256], stem[512];
	art_source as, before;
	struct stat st;
	bool ok;
	FILE *f;

	/* Its bytes, before the lock a run's own landing waits for */
	if ((f = card2io_fopen(tmp, "rb"))) {
		(void)!fsync(fileno(f));
		fclose(f);
	}

	pthread_mutex_lock(&g_files);
	ok = same_file(path, was) && card2io_stat(tmp, &st) == 0;
	/* First the record, with both sizes: a power cut between the two leaves
	 * one that knows the file either way */
	if (ok && cover_of(path, folder, sizeof folder, stem, sizeof stem) &&
	    artsrc_get(folder, stem, &as) && as.size == (long long)was->st_size) {
		as.small = (long long)st.st_size;
		artsrc_get_before(folder, stem, &before);
		ok = artsrc_records(folder, stem, &as, &before);
	}
	/* Looked at again: File Transfer knows no lock of ours, and can have put
	 * the player's own there while the record was written. Renamed over it
	 * and not with it moved aside, so a power cut always finds a cover; but
	 * for one that may share its data with a kept name, which it moves */
	ok = ok && same_file(path, was) && card2io_rename_out(tmp, path) >= 0;
	pthread_mutex_unlock(&g_files);
	return ok;
}

bool mf_link_target(const char *path, char *out, size_t n)
{
	char buf[256];
	FILE *f = card2io_fopen(path, "rb");
	size_t got;

	if (!f) return false;
	got = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[got] = '\0';
	if (strlen(buf) != got) return false;          /* a picture's bytes */
	buf[strcspn(buf, "\r\n")] = '\0';
	got = strlen(buf);
	if (got < 5 || got - 4 >= n || strcmp(buf + got - 4, ".png") || strchr(buf, '/')) return false;
	snprintf(out, n, "%.*s", (int)(got - 4), buf);
	return true;
}

bool mf_file_there(const char *path)
{
	long long size = size_of(path);
	char name[256];

	/* No link's text is longer than a name: only a file that small is read */
	return size > 0 && !(size < (long long)sizeof name && mf_link_target(path, name, sizeof name));
}

bool mf_is_picture(const char *path)
{
	unsigned char head[4];
	/* on the second card never through a link or a FIFO (src/card2io.h) */
	FILE *f = card2io_fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(head, 1, sizeof head, f);
	fclose(f);
	return n == 4 && (!memcmp(head, "\x89PNG", 4) || !memcmp(head, "\xFF\xD8", 2));
}

/* An MP4 says "ftyp" at its fifth byte */
bool mf_is_mp4(const char *path)
{
	unsigned char head[8];
	FILE *f = card2io_fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(head, 1, sizeof head, f);
	fclose(f);
	return n == 8 && !memcmp(head + 4, "ftyp", 4);
}

bool mf_file_landing(const char *dest, const char *suffix, const char *ram, char *out, size_t n)
{
	char part[MF_FILE_PATH], aside[MF_FILE_PATH + 32];
	bool over = card2io_rel(dest) != NULL;
	int len = over ? snprintf(out, n, "%s", ram) : snprintf(out, n, "%s%s", dest, suffix), r;

	if (len <= 0 || (size_t)len >= n) return false;
	/* What a cut-off run left there: curl's part, and the file it becomes.
	 * curl opens its part by the name alone, so a link left at one goes
	 * first: in RAM the names are known ahead, in a folder of every user's */
	if (snprintf(part, sizeof part, "%s.part", out) >= (int)sizeof part) return false;
	if (over) return (!unlink(part) || errno == ENOENT) && (!unlink(out) || errno == ENOENT);
	/* Two names of one data are both kept aside, as removing either would
	 * free the other's (src/leftover.h) */
	if ((r = card2io_spare(part, out)) < 0) return false;
	if (r) return !card2io_aside(out, aside, sizeof aside);
	return !card2io_drop(part, out) && !card2io_drop(out, dest);
}

static bool video_there(const char *path)
{
	return size_of(path) > 0;
}

/* `got` at `dest`, where a file that is nobody's has the name: an empty one,
 * a link's text, or a link that leads to no cover here (an ext4 card's; none
 * is followed on the second card). It is moved aside, not written over, and
 * looked at again there: File Transfer can have put the player's own in its
 * place since. One that may share its data with a kept name stays kept
 * (src/leftover.h). */
static int land_instead(const char *got, const char *part, const char *dest, bool (*there)(const char *))
{
	char aside[MF_FILE_PATH + 32];
	struct stat st;
	int r;

	if (card2io_lstat(dest, &st) || (!S_ISREG(st.st_mode) && !S_ISLNK(st.st_mode)) ||
	    (r = card2io_apart(dest)) < 0)
		return -1;
	if (r) return card2io_place_new(got, part, dest);
	if (card2io_aside(dest, aside, sizeof aside)) return -1;
	if (there(aside)) {
		card2io_rename_new(aside, dest);   /* or hidden beside a third one */
		return 0;
	}
	r = card2io_place_new(got, part, dest);
	if (r == 1 || card2io_rename_new(aside, dest) < 0) card2io_drop(aside, part);
	return r;
}

static int land(const char *got, const char *dest, bool (*is)(const char *), bool (*there)(const char *))
{
	char part[MF_FILE_PATH];
	long t0 = now_ms();
	int r = -1;

	if (is(got) && snprintf(part, sizeof part, "%s.part", dest) < (int)sizeof part) {
		pthread_mutex_lock(&g_files);
		r = there(dest) ? 0 : card2io_place_new(got, part, dest);
		if (!r && !there(dest)) r = land_instead(got, part, dest, there);
		pthread_mutex_unlock(&g_files);
	}
	if (r < 0) note_full();
	/* Its writes wait for the card in the run's own step: the log has how long */
	if (r == 1) fprintf(stderr, "cover or video: on the card in %ld ms\n", now_ms() - t0);
	else card2io_unlink(got);
	return r;
}

int mf_file_landed(const char *got, const char *dest)
{
	return land(got, dest, mf_is_picture, mf_file_there);
}

int mf_video_landed(const char *got, const char *dest)
{
	return land(got, dest, mf_is_mp4, video_there);
}

/* The two change places, by the name `swap`: 0 done, 1 done and not written
 * out, -1 as they were, but for a card that takes nothing back, which settle()
 * puts right */
static int turn(const char *dest, const char *before, const char *swap)
{
	int aside, back, kept;

	if ((aside = renamed(dest, swap)) < 0) return -1;
	if ((back = renamed(before, dest)) >= 0) {
		if ((kept = card2io_rename(swap, before)) >= 0) return aside || back || kept;
		if (card2io_rename(dest, before) < 0) return -1;
	}
	card2io_rename(swap, dest);
	return -1;
}

static bool put_back(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH], before[MF_FILE_PATH], swap[MF_FILE_PATH];
	art_source now, was;
	bool two;
	int r;

	settle(roms, folder, stem);
	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	if (!mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before) || !size_of(before))
		return false;
	two = size_of(dest) > 0;
	/* Never over a cover that has a name between already */
	if (two && !free_name(roms, folder, stem, BETWEEN, BETWEENS, swap, sizeof swap)) return false;
	if ((r = two ? turn(dest, before, swap) : renamed(before, dest)) < 0) return false;
	keep_folder_of(before);
	keep_folder_of(dest);
	/* After a power cut before this one, settle() puts them right */
	if (artsrc_records(folder, stem, &was, &now)) {
		g_in_place = r;
		return !r;
	}
	if (two) turn(dest, before, swap);
	else card2io_rename(dest, before);
	return false;
}

bool mf_file_put_back(const char *roms, const char *folder, const char *stem)
{
	bool ok;

	mf_notes_clear();
	pthread_mutex_lock(&g_files);
	ok = put_back(roms, folder, stem);
	pthread_mutex_unlock(&g_files);
	return ok;
}

/* ---- no way out ------------------------------------------------------------ */

bool mf_unreachable(const mf_state *st)
{
	int i, asked = 0;

	if (!st) return false;
	if (st->offline) return true;
	if (st->n > 0 || st->video_offer) return false;
	for (i = 0; i < AS_SOURCES; i++) {
		if (st->q[i] == MFQ_WAIT || st->q[i] == MFQ_ASKING) return false;
		if (st->q[i] == MFQ_OFF || st->q[i] == MFQ_NOT_HERE) continue;
		if (st->q[i] != MFQ_NO_ANSWER) return false;
		asked++;
	}
	return asked > 0;
}

/* ---- an MP4's length ------------------------------------------------------- */

static uint32_t be32(const unsigned char *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* The most boxes walked at one level: a real file has a handful */
#define MF_MAX_BOXES 4096

/* The box of `type` among those from `at` to `end`: its body's offset and
 * length; false when there is none.
 *
 * THE FILE IS NOT TRUSTED. A video snap is whatever a server sent, so every
 * size it states is held to the room there is: a box past LONG_MAX, shorter
 * than its own header, or running past `end` (the parent's end, or the
 * file's) ends the walk, as does one that would not move it forward, and no
 * more than MF_MAX_BOXES are looked at. */
static bool find_box(FILE *f, long at, long end, const char *type, long *body, long *len)
{
	unsigned char h[16];
	int walked;

	for (walked = 0; walked < MF_MAX_BOXES && at >= 0 && end - at >= 8; walked++) {
		uint64_t size;
		long hl = 8, next;

		if (fseek(f, at, SEEK_SET) != 0 || fread(h, 1, 8, f) != 8) return false;
		size = be32(h);
		if (size == 1) {
			if (end - at < 16 || fread(h + 8, 1, 8, f) != 8) return false;
			size = (uint64_t)be32(h + 8) << 32 | be32(h + 12);
			hl = 16;
		} else if (size == 0) {
			size = (uint64_t)(end - at);       /* to the end of its parent */
		}
		if (size > (uint64_t)LONG_MAX || size < (uint64_t)hl) return false;
		if ((long)size > end - at) return false;
		next = at + (long)size;
		if (next <= at) return false;
		if (!memcmp(h + 4, type, 4)) {
			*body = at + hl;
			*len = (long)size - hl;
			return true;
		}
		at = next;
	}
	return false;
}

int mf_mp4_seconds(const char *path)
{
	FILE *f = path ? card2io_fopen(path, "rb") : NULL;
	unsigned char m[32];
	long end, moov, moov_len, mvhd, mvhd_len;
	uint64_t scale, dur, secs;
	size_t want, got;
	int out = -1;

	if (!f) return -1;
	if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0) { fclose(f); return -1; }
	if (!find_box(f, 0, end, "moov", &moov, &moov_len) ||
	    !find_box(f, moov, moov + moov_len, "mvhd", &mvhd, &mvhd_len) ||
	    mvhd_len <= 0 || fseek(f, mvhd, SEEK_SET) != 0) {
		fclose(f);
		return -1;
	}
	/* The header's version says how much of it there must be: 20 bytes to
	 * the duration in version 0, 32 in version 1 */
	want = (unsigned long)mvhd_len < sizeof m ? (size_t)mvhd_len : sizeof m;
	got = fread(m, 1, want, f);
	fclose(f);
	if (got < 1) return -1;
	if (m[0] == 1) {
		if (mvhd_len < 32 || got < 32) return -1;
		scale = be32(m + 20);
		dur = (uint64_t)be32(m + 24) << 32 | be32(m + 28);
	} else {
		if (mvhd_len < 20 || got < 20) return -1;
		scale = be32(m + 12);
		dur = be32(m + 16);
	}
	if (!scale) return -1;
	secs = dur / scale + (dur % scale >= (scale + 1) / 2 ? 1 : 0);
	if (secs <= (uint64_t)INT_MAX) out = (int)secs;
	return out;
}
