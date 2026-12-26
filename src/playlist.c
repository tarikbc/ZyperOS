/* SPDX-License-Identifier: GPL-3.0-only */
/* See playlist.h. */
#include "playlist.h"

#include "atomic.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <strings.h>
#include <sys/stat.h>

#define PL_PATH 2048
/* No playlist comes near this; a file past it is read this far, and is not
 * written */
#define PL_MAX  (8L << 20)

/* `path` with its "." and ".." taken out; false when it climbs out */
static bool tidy(char *path)
{
	char *part[128], *p = path, *w;
	int n = 0, i;

	while (*p) {
		char *s = p;

		while (*p && *p != '/') p++;
		if (*p) *p++ = '\0';
		if (!*s || !strcmp(s, ".")) continue;
		if (!strcmp(s, "..")) { if (n == 0) return false; n--; continue; }
		if (n == 128) return false;
		part[n++] = s;
	}
	for (i = 0, w = path; i < n; i++) {
		size_t len = strlen(part[i]);

		if (i) *w++ = '/';
		memmove(w, part[i], len);
		w += len;
	}
	*w = '\0';
	return n > 0;
}

/* Whether the line begins as an address does: a scheme's letters, then "://" */
static bool scheme(const char *line)
{
	const char *p = line;

	if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) return false;
	while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '+' || *p == '-' || *p == '.') p++;
	return !strncmp(p, "://", 3);
}

bool pl_line(const char *dir, const char *line, char *out, size_t n)
{
	char buf[PL_PATH];
	size_t len;
	char *p;

	while (*line == ' ' || *line == '\t') line++;
	/* A byte order mark before the first line: a Windows editor's */
	if (!strncmp(line, "\xef\xbb\xbf", 3)) line += 3;
	if (!*line || *line == '#') return false;
	len = strlen(line);
	while (len && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) len--;
	if (!len || len >= sizeof buf / 2) return false;
	/* A path from the top ("/Music/..."), or with a drive, is not from the
	 * card as it is mounted here: only one from the file's folder is read */
	if (line[0] == '/' || line[0] == '\\' || (len > 1 && line[1] == ':')) return false;
	/* An address ("http://...", "file:///...") is no file of the card. Read
	 * as a path it lost a slash, and was written back so */
	if (scheme(line)) return false;
	snprintf(buf, sizeof buf, "%s/%.*s", dir, (int)len, line);
	for (p = buf; *p; p++)
		if (*p == '\\') *p = '/';
	if (!tidy(buf)) return false;
	return snprintf(out, n, "%s", buf) < (int)n;
}

bool pl_path_from(const char *dir, const char *song, char *out, size_t n)
{
	const char *d = dir, *s = song;
	size_t k = 0;

	/* What the two share, folder by folder */
	for (;;) {
		const char *de = strchr(d, '/'), *se = strchr(s, '/');
		size_t dl = de ? (size_t)(de - d) : strlen(d);

		if (!se || (size_t)(se - s) != dl || strncmp(d, s, dl)) break;
		s = se + 1;
		if (!de) { d += dl; break; }
		d = de + 1;
	}
	/* Up out of what is left of the file's folder, then down to the song */
	while (*d) {
		const char *de = strchr(d, '/');

		if (k + 3 >= n) return false;
		memcpy(out + k, "../", 3);
		k += 3;
		if (!de) break;
		d = de + 1;
	}
	return snprintf(out + k, n - k, "%s", s) < (int)(n - k);
}

void pl_free(pl_list *l)
{
	int i;

	for (i = 0; i < l->n; i++) { free(l->songs[i]); free(l->note[i]); }
	/* One more than the songs: the lines after the last */
	for (i = 0; l->kept && i <= l->n; i++) free(l->kept[i]);
	free(l->songs);
	free(l->note);
	free(l->kept);
	memset(l, 0, sizeof *l);
}

int pl_find(const pl_list *l, const char *song)
{
	int i;

	for (i = 0; i < l->n; i++)
		if (!strcmp(l->songs[i], song)) return i;
	return -1;
}

/* A block of the file's lines as it grows while the file is read, its length
 * with it: a block measured again for each line it gets made a computer's
 * playlist of ten thousand lines seconds of reading, on the thread that
 * draws */
typedef struct { char *s; size_t len, cap; } blk;

static bool blk_room(blk *b, size_t more)
{
	size_t cap = b->cap ? b->cap : 256;
	char *bigger;

	if (b->len + more + 1 <= b->cap) return true;
	while (cap < b->len + more + 1) cap *= 2;
	if (!(bigger = realloc(b->s, cap))) return false;
	b->s = bigger;
	b->cap = cap;
	return true;
}

/* A line more at its end */
static bool blk_add(blk *b, const char *line, size_t len)
{
	if (!blk_room(b, len + 1)) return false;
	memcpy(b->s + b->len, line, len);
	b->len += len;
	b->s[b->len++] = '\n';
	b->s[b->len] = '\0';
	return true;
}

/* `more` at the end of `b`, and `more` empty from here; false with no
 * memory, and then nothing has changed */
static bool blk_join(blk *b, blk *more)
{
	if (more->len) {
		if (!blk_room(b, more->len)) return false;
		memcpy(b->s + b->len, more->s, more->len + 1);
		b->len += more->len;
	}
	free(more->s);
	*more = (blk){ 0 };
	return true;
}

/* The block's text for the list to keep (NULL for none), the block empty after */
static char *blk_take(blk *b)
{
	char *s = b->len ? b->s : NULL;

	if (!s) free(b->s);
	*b = (blk){ 0 };
	return s;
}

/* `more` at the end of `*block`, and `more` is the block's from here; false
 * with no memory, and then nothing has changed */
static bool block_join(char **block, char *more)
{
	size_t have, len;
	char *bigger;

	if (!more || !more[0]) { free(more); return true; }
	if (!*block) { *block = more; return true; }
	have = strlen(*block);
	len = strlen(more);
	if (!(bigger = realloc(*block, have + len + 1))) return false;
	memcpy(bigger + have, more, len + 1);
	*block = bigger;
	free(more);
	return true;
}

/* Room for a song more, and for the lines after the last song */
static bool room(pl_list *l)
{
	char **songs, **note, **kept;
	int more, i;

	if (l->n < l->cap) return true;
	more = l->cap ? l->cap * 2 : 64;
	if (!(songs = realloc(l->songs, (size_t)more * sizeof *songs))) return false;
	l->songs = songs;
	if (!(note = realloc(l->note, (size_t)more * sizeof *note))) return false;
	l->note = note;
	if (!(kept = realloc(l->kept, ((size_t)more + 1) * sizeof *kept))) return false;
	l->kept = kept;
	for (i = l->cap; i < more; i++) l->note[i] = NULL;
	for (i = l->cap ? l->cap + 1 : 0; i <= more; i++) l->kept[i] = NULL;
	l->cap = more;
	return true;
}

/* At the end: what was kept after the last song is before this one now */
static bool push(pl_list *l, const char *song)
{
	if (!room(l)) return false;
	if (!(l->songs[l->n] = strdup(song))) return false;
	l->note[l->n] = NULL;
	l->n++;
	l->kept[l->n] = NULL;
	return true;
}

bool pl_add(pl_list *l, const char *song)
{
	if (!song || !song[0] || pl_find(l, song) >= 0) return false;
	return push(l, song);
}

/* The song at `i` out of the arrays, not freed. The lines kept before it
 * stay in the file where they are: they go before the song after it. */
static bool take(pl_list *l, int i, char **song, char **note)
{
	char *before = l->kept[i];

	l->kept[i] = NULL;
	if (!block_join(&before, l->kept[i + 1])) { l->kept[i] = before; return false; }
	*song = l->songs[i];
	*note = l->note[i];
	memmove(&l->songs[i], &l->songs[i + 1], (size_t)(l->n - 1 - i) * sizeof *l->songs);
	memmove(&l->note[i], &l->note[i + 1], (size_t)(l->n - 1 - i) * sizeof *l->note);
	memmove(&l->kept[i], &l->kept[i + 1], (size_t)(l->n - i) * sizeof *l->kept);
	l->kept[i] = before;
	l->n--;
	return true;
}

bool pl_remove(pl_list *l, int i)
{
	char *song, *note;

	if (i < 0 || i >= l->n || !take(l, i, &song, &note)) return false;
	/* Its own notes go with it */
	free(song);
	free(note);
	return true;
}

bool pl_move(pl_list *l, int from, int to)
{
	char *song, *note;

	if (from < 0 || to < 0 || from >= l->n || to >= l->n || from == to) return false;
	if (!take(l, from, &song, &note)) return false;
	/* Back in at `to`, its notes with it, after the lines kept at that
	 * place: the file's own notes stay at its top, as a song put at the end
	 * (push) is the file's last line */
	memmove(&l->songs[to + 1], &l->songs[to], (size_t)(l->n - to) * sizeof *l->songs);
	memmove(&l->note[to + 1], &l->note[to], (size_t)(l->n - to) * sizeof *l->note);
	memmove(&l->kept[to + 2], &l->kept[to + 1], (size_t)(l->n - to) * sizeof *l->kept);
	l->songs[to] = song;
	l->note[to] = note;
	l->kept[to + 1] = NULL;
	l->n++;
	return true;
}

bool pl_exists(const char *card, const char *name)
{
	char path[PL_PATH];

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	if (access(path, F_OK) == 0) return true;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	return access(path, F_OK) == 0;
}

bool pl_delete(const char *card, const char *name)
{
	char path[PL_PATH];
	bool any;

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	any = unlink(path) == 0;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	if (unlink(path) == 0) any = true;
	return any;
}

/* Whether the two names are one file of the card. A card that does not tell
 * capitals apart (exFAT, FAT32) has "mix" under the name "Mix" too. */
static bool same_file(const char *card, const char *a, const char *b)
{
	static const char *const ext[] = { PL_EXT, ".m3u" };
	char pa[PL_PATH], pb[PL_PATH];
	struct stat sa, sb;
	size_t i;

	for (i = 0; i < sizeof ext / sizeof *ext; i++) {
		snprintf(pa, sizeof pa, "%s/" PL_DIR "/%s%s", card, a, ext[i]);
		snprintf(pb, sizeof pb, "%s/" PL_DIR "/%s%s", card, b, ext[i]);
		if (stat(pa, &sa) == 0 && stat(pb, &sb) == 0 && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino) return true;
	}
	return false;
}

/* `from` under a name that is the same file to the card: other capitals.
 * Such a card keeps a name's letters as they were first written, and a file
 * written over it keeps them too, so the list goes by way of a third name
 * (`to` with a ~). The card has the whole playlist at every step. */
/* The name a list has between its old name and its new one in other
 * capitals: on a card that does not tell them apart the two are one file,
 * so the list is written under this name, the old file taken away, and the
 * list written under the new name. A power cut between the last two leaves
 * the list whole under this name, and unfinished() gives it its own. */
#define PL_MID ".renaming"
#define PL_UNFINISHED 8          /* the names between that one listing finishes */

/* A rename by capitals that a power cut stopped: a list under a name
 * between, with none under its own. It gets its own name; one whose own
 * name is there already was cut a step later, and only the name between
 * goes. Before the card's lists are named (pl_names). */
static void unfinished(const char *card)
{
	char path[PL_PATH], file[PL_PATH + 300], name[PL_NAME], own[PL_NAME];
	struct dirent *e;
	struct stat st;
	bool again = true;
	int passes;
	DIR *d;

	snprintf(path, sizeof path, "%s/" PL_DIR, card);
	/* One at a time, the folder read anew after each: a file is written
	 * and one taken away in it. Another pass only after a name between is
	 * really gone, and PL_UNFINISHED of them at the most: a card that
	 * refuses the delete, or has more such files than any rename leaves,
	 * does not hold the page that lists the playlists. */
	for (passes = 0; again && passes < PL_UNFINISHED; passes++) {
		again = false;
		if (!(d = opendir(path))) return;
		while ((e = readdir(d)) && !again) {
			const char *dot = strrchr(e->d_name, '.');
			size_t len = dot ? (size_t)(dot - e->d_name) : 0;
			pl_list l = { 0 };

			/* The file as pl_write names it and pl_delete finds it */
			if (!dot || strcmp(dot, PL_EXT) || len <= sizeof PL_MID - 1 || len >= PL_NAME ||
			    strncmp(e->d_name + len - (sizeof PL_MID - 1), PL_MID, sizeof PL_MID - 1))
				continue;
			if (snprintf(file, sizeof file, "%s/%s", path, e->d_name) >= (int)sizeof file || lstat(file, &st) != 0 ||
			    !S_ISREG(st.st_mode))
				continue;
			snprintf(name, sizeof name, "%.*s", (int)len, e->d_name);
			snprintf(own, sizeof own, "%.*s", (int)(len - (sizeof PL_MID - 1)), e->d_name);
			if (!pl_name_ok(own)) continue;
			if (pl_exists(card, own) || (pl_read(card, name, &l) && !l.part && pl_write(card, own, &l)))
				again = pl_delete(card, name) && lstat(file, &st) != 0;
			pl_free(&l);
		}
		closedir(d);
	}
}

static bool recase(const char *card, const char *from, const char *to)
{
	char mid[PL_NAME];
	size_t len = strlen(to);
	pl_list l;
	bool ok;

	/* A name at its longest gives whole characters up for the name between */
	if (len + sizeof PL_MID - 1 + sizeof PL_EXT > PL_NAME) {
		len = PL_NAME - sizeof PL_EXT - (sizeof PL_MID - 1);
		while (len && ((unsigned char)to[len] & 0xc0) == 0x80) len--;
	}
	snprintf(mid, sizeof mid, "%.*s" PL_MID, (int)len, to);
	if (!pl_name_ok(mid) || pl_exists(card, mid) || !pl_read(card, from, &l)) return false;
	if ((ok = pl_write(card, mid, &l))) {
		pl_delete(card, from);
		if ((ok = pl_write(card, to, &l))) pl_delete(card, mid);
	}
	pl_free(&l);
	return ok;
}

bool pl_rename(const char *card, const char *from, const char *to)
{
	pl_list l;
	bool ok;

	if (!pl_name_ok(to)) return false;
	if (pl_exists(card, to)) return strcmp(from, to) && same_file(card, from, to) && recase(card, from, to);
	if (!pl_read(card, from, &l)) return false;
	ok = pl_write(card, to, &l);
	pl_free(&l);
	if (ok) pl_delete(card, from);
	return ok;
}

bool pl_name_ok(const char *name)
{
	const char *p;

	if (!name || !name[0] || name[0] == '.' || name[0] == ' ' || strlen(name) + sizeof PL_EXT > PL_NAME) return false;
	if (!strcasecmp(name, PL_FAVORITES)) return false;
	for (p = name; *p; p++)
		if (strchr("/\\:*?\"<>|", *p) || (unsigned char)*p < 0x20) return false;
	return p[-1] != ' ' && p[-1] != '.';
}

/* The playlist's file, open. NULL with `*there` set: the card has the file
 * and would not open it, which is not the same as no playlist. */
static FILE *open_list(const char *card, const char *name, bool *there)
{
	char path[PL_PATH];
	FILE *f;

	*there = false;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	errno = 0;
	if ((f = fopen(path, "rb"))) return f;
	if (errno != ENOENT && errno != ENOTDIR) *there = true;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	errno = 0;
	if ((f = fopen(path, "rb"))) { *there = false; return f; }
	if (errno != ENOENT && errno != ENOTDIR) *there = true;
	return NULL;
}

/* The file's first line, which every file written here begins with */
static bool is_head(const char *line)
{
	if (strncmp(line, "#EXTM3U", 7)) return false;
	for (line += 7; *line == ' ' || *line == '\t'; line++) {}
	return !*line;
}

bool pl_read(const char *card, const char *name, pl_list *out)
{
	bool there;
	FILE *f = open_list(card, name, &there);
	char song[PL_PATH], *text, *p, *end;
	blk before = { 0 };      /* the lines since the last song that are no song's own */
	blk run = { 0 };         /* the notes since the last line that was not a note */
	size_t own = 0, got;     /* where in `run` the next song's own notes begin */
	bool has_own = false, first = true, cut = false;
	long size;

	memset(out, 0, sizeof *out);
	/* No file: no playlist. A file the card would not open is a list not
	 * read at all, and a list begun in its place is never written over it */
	if (!f) { out->part = there; return false; }
	/* A file that cannot be read whole is shown as far as it goes, and is
	 * never written (pl_write): a change would lose the rest of it */
	if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) size = 0, out->part = true;
	if (size > PL_MAX) size = PL_MAX, cut = true;
	if (!(text = malloc((size_t)size + 1))) { fclose(f); out->part = true; return true; }
	got = fread(text, 1, (size_t)size, f);
	if (cut || ferror(f) || memchr(text, '\0', got)) out->part = true;
	if (!ferror(f) && (cut || memchr(text, '\0', got))) out->bad = true;
	fclose(f);
	/* Half a line at the cut is no line */
	while (cut && got && text[got - 1] != '\n') got--;
	text[got] = '\0';
	for (p = text, end = text + got; p < end; ) {
		char *nl = memchr(p, '\n', (size_t)(end - p)), *line = p, *t, *mine = NULL;
		size_t len = nl ? (size_t)(nl - p) : (size_t)(end - p);

		p = nl ? nl + 1 : end;
		while (len && line[len - 1] == '\r') len--;
		line[len] = '\0';
		/* A byte order mark before the first line: a Windows editor's */
		if (line == text && !strncmp(line, "\xef\xbb\xbf", 3)) line += 3, len -= 3;
		for (t = line; *t == ' ' || *t == '\t'; t++) {}
		if (!*t) continue;
		if (first && is_head(t)) { first = false; continue; }
		first = false;
		if (*t == '#') {
			/* A song's own notes begin at its #EXTINF; notes before that
			 * are the file's (#PLAYLIST) and stay where they are */
			if (!has_own && !strncmp(t, "#EXTINF", 7)) { own = run.len; has_own = true; }
			if (!blk_add(&run, line, len)) { out->part = true; break; }
			continue;
		}
		if (pl_line(PL_DIR, line, song, sizeof song)) {
			if (has_own) {
				if (!(mine = strdup(run.s + own))) { out->part = true; break; }
				run.len = own;
				run.s[own] = '\0';
			}
			if (!blk_join(&before, &run)) { free(mine); out->part = true; break; }
			/* The same song twice in a file is in the list once */
			if (pl_find(out, song) >= 0) {
				free(mine);
			} else if (!push(out, song)) {
				free(mine);
				out->part = true;
				break;
			} else {
				out->kept[out->n - 1] = blk_take(&before);
				out->note[out->n - 1] = mine;
			}
		} else {
			/* No song of the card (a path from a computer's own disk, one
			 * too long): kept as it is, its notes before it */
			if (!blk_join(&before, &run) || !blk_add(&before, line, len)) { out->part = true; break; }
		}
		has_own = false;
		own = 0;
	}
	/* What is after the last song */
	if (!out->part && !blk_join(&before, &run)) out->part = true;
	if (!out->part && before.len) {
		if (out->kept || room(out)) out->kept[out->n] = blk_take(&before);
		else out->part = true;
	}
	free(before.s);
	free(run.s);
	free(text);
	return true;
}

bool pl_write(const char *card, const char *name, const pl_list *l)
{
	char path[PL_PATH], rel[PL_PATH];
	FILE *f;
	int i;

	if (l->part) return false;
	snprintf(path, sizeof path, "%s/" PL_DIR, card);
	mkdir(path, 0755);
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	if (!(f = atomic_open(path, 0644))) return false;
	fputs("#EXTM3U\n", f);
	for (i = 0; i < l->n; i++) {
		if (l->kept[i]) fputs(l->kept[i], f);
		if (!pl_path_from(PL_DIR, l->songs[i], rel, sizeof rel)) continue;
		if (l->note[i]) fputs(l->note[i], f);
		fprintf(f, "%s\n", rel);
	}
	if (l->kept && l->kept[l->n]) fputs(l->kept[l->n], f);
	if (ferror(f)) { atomic_abort(f, path); return false; }
	return atomic_commit(f, path);
}

static int by_name(const void *a, const void *b)
{
	const int c = strcasecmp(a, b);

	/* The same name in other capitals: one order every time */
	return c ? c : strcmp(a, b);
}

int pl_names(const char *card, char names[][PL_NAME], int max)
{
	char path[PL_PATH], (*all)[PL_NAME] = NULL;
	struct dirent *e;
	DIR *d;
	int n = 0, cap = 0, i, k;

	unfinished(card);
	snprintf(path, sizeof path, "%s/" PL_DIR, card);
	if (!(d = opendir(path))) return 0;
	/* Every name first, then their order, then the cut: the first `max` as
	 * the folder gave them were kept before, which are any `max` of them,
	 * and a playlist just made could be one of those left out */
	while ((e = readdir(d))) {
		const char *dot = strrchr(e->d_name, '.');
		size_t len;

		if (e->d_name[0] == '.' || !dot || (strcasecmp(dot, PL_EXT) && strcasecmp(dot, ".m3u"))) continue;
		len = (size_t)(dot - e->d_name);
		if (!len || len >= PL_NAME) continue;
		if (len == sizeof PL_FAVORITES - 1 && !strncasecmp(e->d_name, PL_FAVORITES, len)) continue;
		if (n == cap) {
			int more = cap ? cap * 2 : 64;
			char (*bigger)[PL_NAME] = realloc(all, (size_t)more * sizeof *bigger);

			if (!bigger) break;
			all = bigger;
			cap = more;
		}
		memset(all[n], 0, PL_NAME);
		memcpy(all[n++], e->d_name, len);
	}
	closedir(d);
	qsort(all, (size_t)n, PL_NAME, by_name);
	/* One name with both ends is one playlist: the two are neighbors now */
	for (i = k = 0; i < n && k < max; i++)
		if (!k || strcmp(names[k - 1], all[i])) memcpy(names[k++], all[i], PL_NAME);
	free(all);
	return k;
}
