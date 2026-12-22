/* SPDX-License-Identifier: GPL-3.0-only */
/* See boardtest.h. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "atomic.h"
#include "boardtest.h"
#include "cableid.h"

#define STATUS_CAP  4096
#define ANSWERS_CAP (64u << 10)        /* far more presses than 900 seconds hold */
#define JOURNAL_CAP (ANSWERS_CAP + 1024)
#define LIST_LINE   1024               /* a path, a name, what it says and the numbers */
#define FILE_CAP    ((16u + 256u) << 10)   /* a test file's header and script at their most */
#define SCRIPT_LOG  (64u << 10)        /* the helper keeps no more */

btest_place btest_at = { .run = BTEST_RUN_DIR };

/* dir/name into out. False with no dir set, or for a path too long */
static bool path_in(const char *dir, const char *name, char out[PATH_MAX])
{
	if (dir && *dir && snprintf(out, PATH_MAX, "%s/%s", dir, name) < PATH_MAX) return true;
	errno = ENOENT;
	return false;
}

/* The first cap bytes of a file, or with end its last, and a NUL after them;
 * the caller's to free. *cut, when asked for: there is more before them. NULL
 * with errno set, and never waiting: what is no plain file is not read */
static char *read_file(const char *path, size_t cap, bool end, size_t *len, bool *cut)
{
	int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC), err;
	char *data = NULL;
	struct stat st;
	ssize_t n = 0;

	*len = 0;
	if (cut) *cut = false;
	if (fd < 0) return NULL;
	if (fstat(fd, &st)) goto failed;
	if (!S_ISREG(st.st_mode)) {
		errno = EINVAL;
		goto failed;
	}
	if (end && st.st_size > (off_t)cap) {
		if (lseek(fd, st.st_size - (off_t)cap, SEEK_SET) < 0) goto failed;
		if (cut) *cut = true;
	}
	if (!(data = malloc(cap + 1))) goto failed;
	while (*len < cap && (n = read(fd, data + *len, cap - *len)) != 0) {
		if (n < 0 && errno == EINTR) continue;
		if (n < 0) goto failed;
		*len += (size_t)n;
	}
	data[*len] = 0;
	close(fd);
	return data;
failed:
	err = errno;
	free(data);
	close(fd);
	errno = err;
	return NULL;
}

/* The next whole line from *at, ended where its newline was; NULL when no
 * whole one is left. One with a NUL in it is not one */
static char *next_line(char **at, const char *end)
{
	char *s, *nl;

	while ((nl = memchr(*at, '\n', (size_t)(end - *at)))) {
		s = *at;
		*at = nl + 1;
		*nl = 0;
		if (strlen(s) == (size_t)(nl - s)) return s;
	}
	return NULL;
}

/* What follows "key " in line, or NULL */
static char *value(char *line, const char *key)
{
	size_t n = strlen(key);

	return !strncmp(line, key, n) && line[n] == ' ' ? line + n + 1 : NULL;
}

/* s into to, when all of it fits */
static bool fits(char *to, size_t n, const char *s)
{
	size_t len = strlen(s);

	if (len >= n) return false;
	memcpy(to, s, len + 1);
	return true;
}

/* Plain digits, up to INT_MAX */
static bool number(const char *s, int *out)
{
	long long v = 0;

	if (!*s) return false;
	for (; *s; s++) {
		if (*s < '0' || *s > '9') return false;
		v = v * 10 + (*s - '0');
		if (v > INT_MAX) return false;
	}
	*out = (int)v;
	return true;
}

/* "N TOTAL" */
static bool step_of(char *s, int *step, int *total)
{
	char *sp = strchr(s, ' ');
	int n, of;

	if (!sp) return false;
	*sp = 0;
	if (!number(s, &n) || !number(sp + 1, &of)) return false;
	*step = n;
	*total = of;
	return true;
}

/* A folder's names on the card, not only its files' bytes */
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

/* ---- the list ---- */

/* 64 lowercase hex digits */
static bool is_sum(const char *s) { return strspn(s, "0123456789abcdef") == 64 && !s[64]; }

/* fit kind item id limit lines name says path sum, tabs between; kind, id and
 * says are empty for a damaged one, whose sum may be */
static bool list_line(char *s, btest_test *t)
{
	char *f[10];
	int n = 0;

	for (;;) {
		char *tab = strchr(s, '\t');

		if (n == 10) return false;
		f[n++] = s;
		if (!tab) break;
		*tab = 0;
		s = tab + 1;
	}
	memset(t, 0, sizeof *t);
	return n == 10 && *f[0] && fits(t->fit, sizeof t->fit, f[0]) && number(f[2], &t->item) &&
	       fits(t->id, sizeof t->id, f[3]) && number(f[4], &t->limit) && number(f[5], &t->lines) &&
	       *f[6] && fits(t->name, sizeof t->name, f[6]) && fits(t->says, sizeof t->says, f[7]) &&
	       *f[8] && fits(t->path, sizeof t->path, f[8]) &&
	       (is_sum(f[9]) || (!*f[9] && !strcmp(f[0], "damaged"))) && fits(t->sum, sizeof t->sum, f[9]);
}

int btest_list_read(const char *file, btest_test *out, int max)
{
	char *data, *at, *line;
	size_t len;
	int n = 0;

	if (max <= 0 || !(data = read_file(file, (size_t)max * LIST_LINE, false, &len, NULL))) return 0;
	at = data;
	while (n < max && (line = next_line(&at, data + len)))
		if (list_line(line, out + n)) n++;
	free(data);
	return n;
}

/* ---- the script ---- */

static bool has_sum(const char *data, size_t n, const char *sum)
{
	char hex[65];
	uint8_t d[32];
	int i;

	cableid_sha256(data, n, d);
	for (i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
	return !strcmp(hex, sum);
}

char *btest_script_read(const char *file, const char *sum, size_t *len)
{
	size_t n;
	/* A byte more than a test can have, so a longer file is not taken for
	 * its first part */
	char *data = read_file(file, FILE_CAP + 1, false, &n, NULL), *end;

	*len = 0;
	if (!data) return NULL;
	if (!has_sum(data, n, sum)) {
		free(data);
		return NULL;
	}
	/* The header ends with its end line and, right after it, the sign one */
	end = strstr(data, "\nend ");
	if (end) end = strchr(end + 1, '\n');
	if (end && !strncmp(end, "\nsign ", 6)) end = strchr(end + 1, '\n');
	else end = NULL;
	if (strncmp(data, "zyperos-script ", 15) || !end) {
		free(data);
		return NULL;
	}
	end++;
	*len = n - (size_t)(end - data);
	memmove(data, end, *len + 1);
	return data;
}

/* The question's key after an ask at s, into keys when it is a new one */
static int add_key(const char *s, char keys[][33], int n, int max)
{
	char quote = 0;
	size_t len;
	int i;

	s += strspn(s, " \t");
	if (*s == '"' || *s == '\'') quote = *s++;
	len = strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_-");
	if (!len || len >= sizeof keys[0] || (quote ? s[len] != quote : !strchr(" \t", s[len]) || !s[len])) return n;
	for (i = 0; i < n; i++)
		if (strlen(keys[i]) == len && !strncmp(keys[i], s, len)) return n;
	if (n == max) return n;
	memcpy(keys[n], s, len);
	keys[n][len] = 0;
	return n + 1;
}

int btest_script_asks(const char *script, char keys[][33], int max)
{
	/* The shell's words that a command comes after */
	static const char *const before[] = { "if", "then", "elif", "else", "while", "until", "do", "time", "!", "{" };
	const char *s = script;
	/* The next word is a command's name, not an argument */
	bool command = true;
	int n = 0;

	while (*s) {
		const char *word = s;
		size_t len, i;

		if (*s == '\n' || strchr(";&|()`", *s)) {
			command = true;
			s++;
			continue;
		}
		if (*s == ' ' || *s == '\t') {
			s++;
			continue;
		}
		if (*s == '#') {
			s += strcspn(s, "\n");
			continue;
		}
		/* To the word's end; what is quoted is not looked into, but for
		 * the command a "$(" starts */
		for (; *s && !strchr(" \t\n;&|()`", *s); s++) {
			if (*s == '\\' && s[1]) {
				s++;
			} else if (*s == '\'') {
				s += strcspn(s + 1, "'") + 1;
				if (!*s) break;
			} else if (*s == '"') {
				for (s++; *s && *s != '"' && strncmp(s, "$(", 2); s++)
					if (*s == '\\' && s[1]) s++;
				if (*s != '"') break;
			}
		}
		len = (size_t)(s - word);
		if (!command) continue;
		if (len == 3 && !strncmp(word, "ask", 3)) n = add_key(s, keys, n, max);
		for (i = 0, command = false; i < sizeof before / sizeof *before; i++)
			if (strlen(before[i]) == len && !strncmp(word, before[i], len)) command = true;
	}
	return n;
}

/* ---- the status ---- */

bool btest_status_read(const char *file, btest_status *out)
{
	static const char *const states[] = {
		[BTEST_STARTING] = "starting", [BTEST_STEP] = "step", [BTEST_ASK] = "ask", [BTEST_UNDO] = "undo",
		[BTEST_DONE] = "done", [BTEST_STOPPED] = "stopped", [BTEST_TIMEOUT] = "timeout",
		[BTEST_FAILED] = "failed", [BTEST_REFUSED] = "refused",
	};
	char *data, *at, *line, *v;
	bool seq = false, state = false;
	size_t len, i;

	memset(out, 0, sizeof *out);
	if (!(data = read_file(file, STATUS_CAP, false, &len, NULL))) return false;
	at = data;
	while ((line = next_line(&at, data + len))) {
		if ((v = value(line, "seq"))) {
			seq = number(v, &out->seq);
		} else if ((v = value(line, "state"))) {
			for (i = 0; i < sizeof states / sizeof *states; i++)
				if (!strcmp(v, states[i])) {
					out->state = (btest_state)i;
					state = true;
				}
		} else if ((v = value(line, "step"))) {
			step_of(v, &out->step, &out->total);
		} else if ((v = value(line, "words"))) {
			fits(out->words, sizeof out->words, v);
		} else if ((v = value(line, "answer"))) {
			if (out->nanswers < (int)(sizeof out->answer / sizeof *out->answer) &&
			    fits(out->answer[out->nanswers], sizeof *out->answer, v))
				out->nanswers++;
		} else if ((v = value(line, "error"))) {
			fits(out->error, sizeof out->error, v);
		}
	}
	free(data);
	if (seq && state) return true;
	memset(out, 0, sizeof *out);
	return false;
}

/* ---- the lines to the helper ---- */

static bool say(const char *line)
{
	char path[PATH_MAX];
	size_t n = strlen(line);
	struct stat st;
	int to, keep;
	bool ok;

	if (!path_in(btest_at.run, "say", path)) return false;
	/* Fails at once with nobody reading */
	to = open(path, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (to < 0) return false;
	/* A reading end of our own while we write: a helper that ends between
	 * the open and the write would make it a SIGPIPE, which ends the
	 * launcher. The line then goes nowhere, as the run has */
	keep = fstat(to, &st) || !S_ISFIFO(st.st_mode) ? -1 : open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	/* A line this short goes into a FIFO whole or not at all */
	ok = keep >= 0 && write(to, line, n) == (ssize_t)n;
	if (keep >= 0) close(keep);
	close(to);
	return ok;
}

bool btest_say_answer(int seq, int answer)
{
	char line[40];

	if (seq < 0 || answer < 0 || answer >= (int)(sizeof ((btest_status *)0)->answer / sizeof *((btest_status *)0)->answer))
		return false;
	snprintf(line, sizeof line, "answer %d %d\n", seq, answer);
	return say(line);
}

bool btest_say_again(int seq)
{
	char line[40];

	if (seq < 0) return false;
	snprintf(line, sizeof line, "again %d\n", seq);
	return say(line);
}

bool btest_say_stop(void) { return say("stop\n"); }

/* ---- the run's folder and lock ---- */

bool btest_running(void)
{
	struct flock whole = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	char path[PATH_MAX];
	int fd;
	bool held = true;

	if (!path_in(btest_at.run, "lock", path)) return false;
	fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	/* No lock was ever made: no run. One that cannot be looked at may be held */
	if (fd < 0) {
		if (errno == ENOENT) return false;
		perror("board tests: the run's lock");
		return true;
	}
	/* Whether a write lock could be taken, without taking one */
	if (fcntl(fd, F_GETLK, &whole)) perror("board tests: the run's lock");
	else held = whole.l_type != F_UNLCK;
	close(fd);
	return held;
}

bool btest_folder(void)
{
	struct stat st;

	if (!btest_at.run || !*btest_at.run) return false;
	if (mkdir(btest_at.run, 0700) && errno != EEXIST) goto failed;
	if (stat(btest_at.run, &st)) goto failed;
	if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid()) {
		fprintf(stderr, "board tests: %s is not a folder of this user\n", btest_at.run);
		return false;
	}
	/* The mode whatever the umask is, and one that was there */
	if (!chmod(btest_at.run, 0700)) return true;
failed:
	perror("board tests: the run's folder");
	return false;
}

bool btest_ready(void)
{
	char status[PATH_MAX];

	/* The status of a test that runs is the helper's */
	if (btest_running() || !btest_folder()) return false;
	/* The helper makes only its own folder in this one */
	if (!btest_at.state || !*btest_at.state || (mkdir(btest_at.state, 0755) && errno != EEXIST)) {
		perror("board tests: the state folder");
		return false;
	}
	if (!path_in(btest_at.run, "status", status) || (unlink(status) && errno != ENOENT)) {
		perror("board tests: the last run's status");
		return false;
	}
	return true;
}

/* ---- the answers and the journal ---- */

/* "KEY<tab>ANSWER" into out, over an earlier one of its key */
static void keep_answer(char *s, btest_answer *out, int max, int *n)
{
	char *tab = strchr(s, '\t');
	btest_answer a;
	int i;

	if (!tab) return;
	*tab = 0;
	if (!*s || !fits(a.key, sizeof a.key, s) || !fits(a.answer, sizeof a.answer, tab + 1)) return;
	for (i = 0; i < *n && strcmp(out[i].key, a.key); i++)
		;
	if (i == max) return;
	out[i] = a;
	if (i == *n) (*n)++;
}

int btest_answers_read(const char *file, btest_answer *out, int max)
{
	char *data, *at, *line;
	size_t len;
	int n = 0;

	if (!(data = read_file(file, ANSWERS_CAP, false, &len, NULL))) return 0;
	at = data;
	while ((line = next_line(&at, data + len))) keep_answer(line, out, max, &n);
	free(data);
	return n;
}

bool btest_journal_read(btest_journal *out)
{
	static const struct { const char *word; btest_state state; } ends[] = {
		{ "done", BTEST_DONE }, { "stopped", BTEST_STOPPED }, { "timeout", BTEST_TIMEOUT }, { "failed", BTEST_FAILED },
	};
	btest_test *t = &out->t;
	char path[PATH_MAX], *data, *at, *line, *v;
	bool item = false;
	size_t len, i;

	memset(out, 0, sizeof *out);
	if (!path_in(btest_at.state, "tests/running", path) ||
	    !(data = read_file(path, JOURNAL_CAP, false, &len, NULL)))
		return false;
	at = data;
	while ((line = next_line(&at, data + len))) {
		if ((v = value(line, "file"))) fits(t->path, sizeof t->path, v);
		else if ((v = value(line, "id"))) fits(t->id, sizeof t->id, v);
		else if ((v = value(line, "item"))) item = number(v, &t->item);
		else if ((v = value(line, "name"))) fits(t->name, sizeof t->name, v);
		else if ((v = value(line, "step"))) step_of(v, &out->end.step, &out->end.total);
		else if ((v = value(line, "answer"))) keep_answer(v, out->a, BTEST_KEYS_MAX, &out->n);
		else if ((v = value(line, "ended")))
			for (i = 0; i < sizeof ends / sizeof *ends; i++)
				if (!strcmp(v, ends[i].word)) {
					out->end.state = ends[i].state;
					out->ended = true;
				}
	}
	free(data);
	return *t->id && *t->name && item;
}

void btest_journal_drop(void)
{
	char path[PATH_MAX], dir[PATH_MAX];

	if (!path_in(btest_at.state, "tests/running", path) || !path_in(btest_at.state, "tests", dir)) return;
	if (unlink(path)) {
		if (errno != ENOENT) perror("board tests: the journal");
		return;
	}
	/* The folder too, or a power cut brings the question back */
	if (!flush_folder(dir)) perror("board tests: the journal's folder");
}

bool btest_put_back(void)
{
	char path[PATH_MAX];
	btest_status s;

	if (path_in(btest_at.run, "restart", path) && (!access(path, F_OK) || errno != ENOENT)) return false;
	/* A run that began and never ended, none running: the helper was killed */
	if (path_in(btest_at.run, "unended", path) && !access(path, F_OK) && !btest_running()) return false;
	return !path_in(btest_at.run, "status", path) || !btest_status_read(path, &s) || s.state >= BTEST_DONE;
}

/* ---- the result ---- */

/* The blocks that stay before a new one, from a block's first line: the last
 * BTEST_LOG_KEEP of them. NULL with errno set; no log yet is an empty one */
static char *old_blocks(const char *path, const char **from, size_t *len)
{
	size_t n;
	bool cut;
	char *data = read_file(path, BTEST_LOG_KEEP, true, &n, &cut), *s;

	*len = 0;
	if (!data) {
		if (errno != ENOENT) return NULL;
		data = calloc(1, 1);
		*from = data;
		return data;
	}
	*from = data;
	if (cut) {
		s = memmem(data, n, "\n=== ", 5);
		if (!s) s = memchr(data, '\n', n);
		if (s) *from = s + 1;
	}
	*len = n - (size_t)(*from - data);
	return data;
}

/* The script's log as the helper left it, when it is still there: it is in
 * RAM, so not after a restart */
static void put_script_log(FILE *f)
{
	char path[PATH_MAX], *data;
	size_t len, i;

	if (!path_in(btest_at.run, "log", path) || !(data = read_file(path, SCRIPT_LOG, false, &len, NULL))) return;
	if (len) {
		fputs("log:\n", f);
		/* Each line set in: whatever the script printed, only a block's
		 * first line starts with "=== ", for who reads it and for the
		 * cut. The log pack masks the lines it finds so (src/logpack.c) */
		for (i = 0; i < len; i++) {
			if (!i || data[i - 1] == '\n') fputs("  ", f);
			/* A NUL would end the line for whoever reads it */
			fputc(data[i] ? data[i] : '?', f);
		}
		if (data[len - 1] != '\n') fputc('\n', f);
	}
	free(data);
}

bool btest_save(const btest_test *t, const btest_status *end, const btest_answer *a, int n, bool restarted)
{
	static const char *const how[] = {
		[BTEST_STARTING] = "starting", [BTEST_STEP] = "step", [BTEST_ASK] = "ask", [BTEST_UNDO] = "undo",
		[BTEST_DONE] = "done", [BTEST_STOPPED] = "stopped", [BTEST_TIMEOUT] = "out of time",
		[BTEST_FAILED] = "failed", [BTEST_REFUSED] = "refused",
	};
	char path[PATH_MAX], *old;
	const char *from = "";
	size_t len;
	FILE *f;
	int i;

	if (!path_in(btest_at.logs, BTEST_LOG_NAME, path) || !(old = old_blocks(path, &from, &len))) {
		perror("board tests: " BTEST_LOG_NAME);
		return false;
	}
	f = atomic_open(path, 0644);
	if (!f) {
		perror("board tests: " BTEST_LOG_NAME);
		free(old);
		return false;
	}
	fwrite(from, 1, len, f);
	if (len && from[len - 1] != '\n') fputc('\n', f);
	free(old);
	fprintf(f, "=== Test %d: %s ===\nid %s\nhandheld %s\nboard %s\nZyperOS %s\n", t->item, t->name, t->id,
	        btest_at.handheld, btest_at.board, btest_at.version);
	fprintf(f, "ended %s", restarted ? "stopped early" : how[end->state]);
	if (end->step) fprintf(f, " at step %d of %d", end->step, end->total);
	fputc('\n', f);
	if (!restarted && *end->error) fprintf(f, "error %s\n", end->error);
	for (i = 0; i < n; i++) fprintf(f, "answer %s: %s\n", a[i].key, a[i].answer);
	put_script_log(f);
	fputc('\n', f);
	if (ferror(f)) {
		perror("board tests: " BTEST_LOG_NAME);
		atomic_abort(f, path);
		return false;
	}
	/* The folder too: the caller drops the journal on a true, and a power
	 * cut between the two must not lose the result */
	if (atomic_commit(f, path) && flush_folder(btest_at.logs)) return true;
	perror("board tests: " BTEST_LOG_NAME);
	return false;
}

/* ---- why not now ---- */

str_id btest_blocked(int battery, bool charging, bool game, bool updating)
{
	/* Below 0: not known */
	if (!charging && battery >= 0 && battery < 20) return S_BOARDTEST_BATTERY;
	if (game) return S_BOARDTEST_GAME;
	if (updating) return S_BOARDTEST_UPDATE;
	return S_COUNT;
}
