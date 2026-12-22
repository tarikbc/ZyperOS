/* SPDX-License-Identifier: GPL-3.0-only */
/* The words a script has: step, ask, note, line_on, line_off and
 * lines_release. Each is this program under another name (bin/ in the run's
 * folder, first in the script's PATH). It sends its words over the helper's
 * socket and waits for the answer, so an ask blocks the script until the
 * player has answered.
 *
 * On the socket: a request is the length of what follows (uint32_t, both
 * ends are this program) and the command's name and words, a NUL after each.
 * A reply is the exit status in one byte, then what to print, to the end.
 *
 * The status file is lines, and the launcher draws what is in it: every word
 * from the script is checked here before it goes there. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "boardtest.h"

#define NOT_SURE "Not Sure"
#define KEY_CHARS "abcdefghijklmnopqrstuvwxyz0123456789_-"

/* ---- in the script's process ---- */

#ifdef ZT_HOST
/* The check's build has the leak checker, which traces its own process as it
 * ends. The sweep of a killed run's programs (jail.c) has to trace a word that
 * is just then ending, and a process has one tracer: a word goes without */
int __lsan_is_turned_off(void);
int __lsan_is_turned_off(void)
{
	return getenv("ZT_SOCK") != NULL;
}
#endif

int bt_word_main(int argc, char **argv)
{
	const char *path = getenv("ZT_SOCK");
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char reply[256];
	uint32_t len = 0;
	size_t got = 0;
	ssize_t n;
	int fd, i;
	bool sent;

	if (!path || strlen(path) >= sizeof a.sun_path) {
		fprintf(stderr, "%s: only a Board Tests script has this\n", argv[0]);
		return BT_WORD_REFUSED;
	}
	strcpy(a.sun_path, path);
	/* A helper that has gone is said below, not a signal */
	signal(SIGPIPE, SIG_IGN);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a)) {
		fprintf(stderr, "%s: %s: %s\n", argv[0], path, strerror(errno));
		if (fd >= 0) close(fd);
		return BT_WORD_REFUSED;
	}
	for (i = 0; i < argc; i++) len += (uint32_t)strlen(argv[i]) + 1;
	sent = bt_write(fd, &len, sizeof len);
	for (i = 0; sent && i < argc; i++) sent = bt_write(fd, argv[i], strlen(argv[i]) + 1);
	while (got < sizeof reply) {
		n = read(fd, reply + got, sizeof reply - got);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		got += (size_t)n;
	}
	close(fd);
	if (!got) {
		fprintf(stderr, "%s: the test is ending\n", argv[0]);
		return BT_WORD_REFUSED;
	}
	if (got > 1) {
		reply[got - 1 + (got < sizeof reply)] = '\n';
		if (!bt_write(STDOUT_FILENO, reply + 1, got - 1 + (got < sizeof reply))) return BT_WORD_REFUSED;
	}
	return (unsigned char)reply[0];
}

/* ---- in the helper: the commands ---- */

static void reply(bt_run *r, int status, const char *text)
{
	char out[1 + BT_ANSWER_MAX];
	size_t n = strlen(text);

	out[0] = (char)status;
	memcpy(out + 1, text, n);
	/* It fails only when the command's process has gone: nobody to tell */
	(void)!write(r->conn, out, n + 1);
	close(r->conn);
	r->conn = -1;
}

/* Words from the script, for a line of the status file */
static bool words_ok(bt_run *r, const char *what, const char *s, size_t max)
{
	size_t n = strlen(s);

	if (!n) bt_fail(r, "%s is empty", what);
	else if (n > max) bt_fail(r, "%s is over %zu bytes", what, max);
	else if (!zt_text_ok(s, n)) bt_fail(r, "%s has a control character, or is not UTF-8", what);
	else return true;
	return false;
}

/* Each command: true when it has replied or its reply comes later, false
 * when it was used wrongly and bt_fail said how */

static bool do_step(bt_run *r, int argc, char **argv)
{
	size_t n, total;
	bool moved;

	if (argc != 4 || !zt_number(argv[2], 999, &total) || !zt_number(argv[1], total, &n)) {
		bt_fail(r, "step wants N, TOTAL and its words, with N up to TOTAL");
		return false;
	}
	if (!words_ok(r, "the step", argv[3], BT_WORDS_MAX)) return false;
	moved = r->step != (int)n || r->total != (int)total;
	r->step = (int)n;
	r->total = (int)total;
	strcpy(r->words, argv[3]);
	bt_state(r, "step");
	/* On the card before the script goes on, as this step may be the one
	 * that stops the handheld */
	if (moved && !journal_write(r)) bt_fail(r, "the journal on the card: %s", strerror(errno));
	reply(r, BT_WORD_OK, "");
	return true;
}

static bool do_ask(bt_run *r, int argc, char **argv)
{
	int i, n = argc - 3;

	if (argc < 3) {
		bt_fail(r, "ask wants a key, a question and its answers");
		return false;
	}
	if (!*argv[1] || strlen(argv[1]) > BT_KEY_MAX || argv[1][strspn(argv[1], KEY_CHARS)]) {
		bt_fail(r, "a question's key is 1 to %d of a-z 0-9 _ -", BT_KEY_MAX);
		return false;
	}
	if (!words_ok(r, "the question", argv[2], BT_WORDS_MAX)) return false;
	if (n < 1) {
		bt_fail(r, "a question with no answer to choose");
		return false;
	}
	if (n > BT_ANSWERS) {
		bt_fail(r, "a question with %d answers: %d is the most", n, BT_ANSWERS);
		return false;
	}
	for (i = 0; i < n; i++)
		if (!words_ok(r, "an answer", argv[3 + i], BT_ANSWER_MAX)) return false;
	for (i = 0; i < n; i++)
		if (!strcmp(argv[3 + i], NOT_SURE)) {
			bt_fail(r, NOT_SURE " is added to every question: not one of the script's answers");
			return false;
		}
	strcpy(r->key, argv[1]);
	strcpy(r->question, argv[2]);
	for (i = 0; i < n; i++) strcpy(r->answer[i], argv[3 + i]);
	strcpy(r->answer[n], NOT_SURE);
	r->nanswers = n + 1;
	r->serving = BT_ASKING;
	bt_state(r, "ask");
	return true;
}

static bool do_note(bt_run *r, int argc, char **argv)
{
	char line[BT_WORDS_MAX + 2];

	if (argc != 2) {
		bt_fail(r, "note wants its words, in quotes");
		return false;
	}
	if (!words_ok(r, "the note", argv[1], BT_WORDS_MAX)) return false;
	snprintf(line, sizeof line, "%s\n", argv[1]);
	bt_log(r, line);
	reply(r, BT_WORD_OK, "");
	return true;
}

static bool do_line(bt_run *r, int argc, char **argv)
{
	if (argc != 2) {
		bt_fail(r, "%s wants a line's name", argv[0]);
		return false;
	}
	reply(r, lines_set(argv[1], !strcmp(argv[0], "line_on")) ? BT_WORD_OK : BT_WORD_NO_LINE, "");
	return true;
}

static bool do_release(bt_run *r, int argc, char **argv)
{
	(void)argv;
	if (argc != 1) {
		bt_fail(r, "lines_release wants no words");
		return false;
	}
	lines_release();
	reply(r, BT_WORD_OK, "");
	return true;
}

/* bt_words has the same names in the same order */
static const struct {
	bool (*run)(bt_run *r, int argc, char **argv);
	bool in_undo;                      /* the undo has it too: it draws nothing */
} commands[] = { { do_step, false }, { do_ask, false }, { do_note, true },
                 { do_line, true }, { do_line, true }, { do_release, true } };
const char *const bt_words[] = { "step", "ask", "note", "line_on", "line_off", "lines_release", NULL };
_Static_assert(sizeof bt_words / sizeof *bt_words == sizeof commands / sizeof *commands + 1, "a name for each command");

static void request(bt_run *r, char *s, size_t len)
{
	char *argv[3 + BT_ANSWERS + 2], *end = s + len;
	int argc = 0, k;

	/* Every word has its NUL: the last byte is one. More words than any
	 * command takes are counted, not kept */
	for (; s < end; s += strlen(s) + 1, argc++)
		if (argc < (int)(sizeof argv / sizeof *argv)) argv[argc] = s;
	for (k = 0; bt_words[k] && strcmp(argv[0], bt_words[k]); k++)
		;
	if (bt_words[k] && (!r->undoing || commands[k].in_undo)) {
		if (commands[k].run(r, argc, argv)) return;
	} else if (bt_words[k]) {
		bt_log(r, "step and ask are not for a test that is ending\n");
	} else {
		bt_fail(r, "a command this ZyperOS does not know");
	}
	/* Wrong in the test part: no reply, so that the script does not go on
	 * before it is ended */
	if (r->undoing) reply(r, BT_WORD_REFUSED, "");
	else r->serving = BT_HELD;
}

/* ---- in the helper: the socket ---- */

void bt_serve_drop(bt_run *r)
{
	if (r->conn < 0) return;
	close(r->conn);
	r->conn = -1;
	if (r->serving == BT_ASKING) bt_state(r, r->step ? "step" : "starting");
}

void bt_serve_hold(bt_run *r)
{
	if (r->conn >= 0 && r->serving == BT_ASKING) r->serving = BT_HELD;
}

void bt_serve(bt_run *r)
{
	uint32_t len;
	size_t want;
	ssize_t n;

	if (r->conn < 0) {
		r->conn = accept(r->sock, NULL, NULL);
		if (r->conn < 0) {
			/* The one that knocked has gone again */
			if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR && errno != ECONNABORTED)
				bt_fail(r, "the script's commands: %s", strerror(errno));
			return;
		}
		if (fcntl(r->conn, F_SETFD, FD_CLOEXEC) || fcntl(r->conn, F_SETFL, O_NONBLOCK))
			bt_fail(r, "the script's commands: %s", strerror(errno));
		r->serving = BT_READING;
		r->got = 0;
		return;
	}
	if (r->serving != BT_READING) {
		/* It has sent all it had: this is its end */
		bt_serve_drop(r);
		return;
	}
	want = sizeof len;
	if (r->got >= sizeof len) {
		memcpy(&len, r->request, sizeof len);
		want += len;
	}
	n = read(r->conn, r->request + r->got, want - r->got);
	if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
	if (n <= 0) {
		bt_serve_drop(r);
		return;
	}
	r->got += (size_t)n;
	if (r->got < sizeof len) return;
	memcpy(&len, r->request, sizeof len);
	if (r->got == sizeof len) {
		if (len && len <= BT_REQUEST_MAX) return;
		bt_fail(r, "a command's words are too long");
		if (r->undoing) reply(r, BT_WORD_REFUSED, "");
		else r->serving = BT_HELD;
		return;
	}
	if (r->got < sizeof len + len) return;
	r->request[r->got - 1] = 0;
	request(r, r->request + sizeof len, len);
}

/* ---- in the helper: the launcher's lines ---- */

static bool keep_answer(bt_run *r, const char *answer)
{
	char path[BT_PATH_MAX], line[BT_KEY_MAX + BT_ANSWER_MAX + 3];
	int fd, n = snprintf(line, sizeof line, "%s\t%s\n", r->key, answer);
	bool ok;

	bt_path(r, "answers", path);
	fd = open(path, O_WRONLY | O_APPEND | O_CLOEXEC);
	ok = fd >= 0 && bt_write(fd, line, (size_t)n);
	if (!ok) bt_fail(r, "the answers file: %s", strerror(errno));
	if (fd >= 0) close(fd);
	if (ok && !journal_write(r)) {
		bt_fail(r, "the journal on the card: %s", strerror(errno));
		ok = false;
	}
	return ok;
}

static void heard(bt_run *r, char *s)
{
	char *seq = strchr(s, ' '), *which;
	const char *answer = "";
	size_t n;
	bool again;

	if (!strcmp(s, "stop")) {
		bt_finish(r, BT_STOPPED);
		return;
	}
	if (!seq) return;
	*seq++ = 0;
	which = strchr(seq, ' ');
	if (which) *which++ = 0;
	again = !strcmp(s, "again") && !which;
	if (!again && (strcmp(s, "answer") || !which)) return;
	if (r->conn < 0 || r->serving != BT_ASKING || !zt_number(seq, INT32_MAX, &n) || n != (size_t)r->seq) return;
	if (!again) {
		if (which[0] < '0' || which[0] >= '0' + r->nanswers || which[1]) return;
		answer = r->answer[which[0] - '0'];
		if (!keep_answer(r, answer)) return;
	}
	/* The question is over before the script goes on, so a second press
	 * finds it gone */
	r->serving = BT_HELD;
	bt_state(r, r->step ? "step" : "starting");
	reply(r, again ? BT_WORD_AGAIN : BT_WORD_OK, answer);
}

void bt_hear(bt_run *r)
{
	char buf[256];
	ssize_t n = read(r->say, buf, sizeof buf), i;

	if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
		bt_fail(r, "the launcher's answers: %s", strerror(errno));
	for (i = 0; i < n; i++) {
		if (buf[i] != '\n') {
			if (r->line_len < sizeof r->line - 1) r->line[r->line_len++] = buf[i];
			else r->line_long = true;
			continue;
		}
		r->line[r->line_len] = 0;
		if (!r->line_long) heard(r, r->line);
		r->line_len = 0;
		r->line_long = false;
	}
}
