/* SPDX-License-Identifier: GPL-3.0-only */
/* zyperos-tests: runs a signed test (zytest.h). The launcher starts it, reads
 * its status file and writes the player's answers to its FIFO; the script
 * asks for things with commands that are this same program under other names.
 *
 * In the run's folder (--run, in RAM, root's alone):
 *
 *   status    for the launcher, replaced whole on each change:
 *               seq N              one higher each time
 *               state <word>       starting step ask undo done stopped timeout
 *                                  failed refused
 *               step N TOTAL       the last step, when there was one
 *               words <text>       the step's, or the question's
 *               key <key>          state ask: the question's key
 *               answer <text>      state ask: one line each, Not Sure last
 *               error <text>       what went wrong
 *   say       a FIFO, from the launcher, a line each: "answer SEQ N" (N from
 *             0), "again SEQ", "stop". SEQ is the question's: a press meant
 *             for an earlier one is dropped
 *   answers   KEY<tab>ANSWER, the last line of a key counts
 *   log       what the script printed and noted, its first 64 KB
 *   lock      held (a POSIX record lock on all of it) while a test runs
 *   held      the LEDs and lines that are held, or could not be let go, a
 *             line each: the next run tries (lines.c)
 *   restart   empty, there when a run of this boot did not put all back: an
 *             undo that failed or was ended, a program that would not end, a
 *             line, brightness or trigger that was not let go, or a helper
 *             that was killed. Only a restart puts all back, and takes this
 *             away with the RAM: no run removes it
 *   unended   empty, there from before a script's first line to its run's end:
 *             one the next run finds is of a helper that was killed
 *   script    the script, from the bytes that were checked
 *   sock      where the script's commands reach the helper
 *   bin/      the script's commands
 *
 * On the card (--state), STATE/tests/running, the journal: there while a test
 * runs, replaced whole and flushed to the disk on each change, from before the
 * script's first line, and there after it: the helper never takes away the
 * journal of a run that began. The launcher does, once the answers are kept or
 * not wanted. One that is there with no run (lock) has answers nobody has
 * decided about yet, and the launcher asks.
 *
 *   file PATH          the test's file
 *   id ID, item N, name TEXT    from its header
 *   step N TOTAL       the last step, when there was one
 *   answer KEY<tab>ANSWER       one line each, the last of a key counts
 *   ended STATE        the end, as the status has it: done stopped timeout
 *                      failed. None for a run that was cut short: by a
 *                      restart, or by a kill of this program */
#ifndef BOARDTEST_H
#define BOARDTEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/un.h>

#include "bounds.h"
#include "zytest.h"

#define BT_CARDS       4
#define BT_KEY_MAX     32
#define BT_ANSWER_MAX  48
#define BT_WORDS_MAX   200
#define BT_ERROR_MAX   160
#define BT_ANSWERS     6             /* a script's; Not Sure is one more */
#define BT_REQUEST_MAX 4096          /* one command's words, over any that pass */

/* A path in the run's folder: a Unix socket's is the shortest there is */
#define BT_PATH_MAX    (sizeof ((struct sockaddr_un *)0)->sun_path)
#define BT_LONGEST     "/status.new"

/* How a run ended, which is the exit status too */
typedef enum { BT_RUNNING = -1, BT_DONE = 0, BT_STOPPED = 10, BT_TIMEOUT = 11, BT_FAILED = 12, BT_REFUSED = 13, BT_CHANGED = BT_CHANGED_EXIT } bt_end;

/* A command's exit status. 1 is the shell's own for many things */
enum { BT_WORD_OK = 0, BT_WORD_REFUSED = 2, BT_WORD_AGAIN = 3, BT_WORD_NO_LINE = 4 };

typedef struct {
	const char *file, *sum, *keys, *run, *state;   /* sum: the SHA-256 the file must have */
	const char *card[BT_CARDS]; int ncard;
	zt_here here;
	const char *self;                  /* this program's own path */
} bt_opts;

/* The command being served, one at a time: another waits in the socket's
 * queue, so a second question comes after the first one's answer */
typedef enum {
	BT_READING,                        /* its words are not all here yet */
	BT_ASKING,                         /* the player has its question */
	BT_HELD                            /* no answer comes: the script is being ended */
} bt_serving;

typedef struct {
	const bt_opts *o;
	const zt_header *h;                /* the test's, once it has passed */
	char dir[BT_PATH_MAX - sizeof BT_LONGEST + 1];
	int say, sock, log, log_in, log_out;   /* log_in is the script's output */
	size_t log_len;

	bt_end end;
	char error[BT_ERROR_MAX + 1];
	bool undoing;                      /* the test part is over, or being ended */
	bool putting_back;                 /* the undo runs, or the lines are let go */
	bool restart_lost;                 /* the file restart could not be made */

	int seq;
	const char *state;
	int step, total;
	char words[BT_WORDS_MAX + 1];
	char key[BT_KEY_MAX + 1], question[BT_WORDS_MAX + 1];
	char answer[BT_ANSWERS + 1][BT_ANSWER_MAX + 1]; int nanswers;

	int conn;                          /* -1: none */
	bt_serving serving;
	size_t got;
	char request[sizeof(uint32_t) + BT_REQUEST_MAX];

	bool journaled;                    /* the journal on the card is this run's */
	const char *ended;                 /* its last line, NULL until the end */

	char line[64]; size_t line_len; bool line_long;   /* what say holds so far */
} bt_run;

/* run.c */
int bt_run_test(const bt_opts *o);
void bt_state(bt_run *r, const char *state);
/* The test part ends for this reason; the first one counts */
void bt_finish(bt_run *r, bt_end end);
/* Something went wrong: a line in the log, and the run's error when it is the
 * first. A test that goes on is ended by it; one that is stopped or out of
 * time stays that */
void bt_fail(bt_run *r, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Something was not put back: the run folder's file restart */
void bt_need_restart(bt_run *r);
void bt_log(bt_run *r, const char *text);
bool bt_write(int fd, const void *data, size_t n);
/* The path of one of the run folder's names above, none longer than BT_LONGEST */
void bt_path(const bt_run *r, const char *name, char out[BT_PATH_MAX]);

/* run.c: a test's file in memory, the caller's to free: no more than a test
 * can be, and never waiting on a FIFO. NULL with err set */
char *bt_read_test(const char *file, size_t *len, char *err, size_t errn);

/* list.c: the tests in dir, held to here, into out, one line each:
 *
 *   fit kind item id limit lines name says path sum      (tabs between)
 *
 * fit: fits other old new ended fix damaged. kind: test fix. limit is in
 * seconds, lines the script's. A damaged one has its file's name as name,
 * 0 for the numbers and nothing for kind, id and says. sum is the SHA-256 of
 * the whole file, for --sum, and nothing for one that was not read. The
 * highest item first, then by name; one line an id. A folder that is not there
 * is an empty list. False when the folder cannot be read or out written, and
 * stderr says why */
bool bt_list(const char *dir, const char *out, const char *keys, const zt_here *here);

/* ask.c: the script's commands, in the script's process and in the helper */
extern const char *const bt_words[];       /* NULL last */
int bt_word_main(int argc, char **argv);   /* argv[0] is one of them */
void bt_serve(bt_run *r);                  /* the command being served, or the socket, can be read */
void bt_serve_drop(bt_run *r);             /* its process has gone, or is let go without an answer */
void bt_serve_hold(bt_run *r);             /* the test part is being ended: no question waits any more */
void bt_hear(bt_run *r);                   /* the FIFO can be read */

/* jail.c: what a script cannot do by mistake */
/* In the script's process, before its first line: mounts of its own, with
 * the cards read-only and no debugfs. False with err when a card is not a
 * mounted one, or for any step that fails: the script does not start */
bool jail_enter(const char *const *cards, int n, char *err, size_t errn);
/* In the helper: programs that leave the script's group become its children,
 * and it has debugfs, read-only, in mounts of its own */
bool jail_start(bt_run *r, char *err, size_t errn);
/* Ends every child; the script itself was waited for before. False when one
 * does not end */
bool jail_reap(void);
/* Ends what a run that was killed left: every process with mark in its
 * environment. False with err when one cannot be seen to its end */
bool jail_sweep(const char *mark, char *err, size_t errn);

/* journal.c: STATE/tests/running. False with errno set: when it is the run's
 * first, none of this run's is there then */
bool journal_write(bt_run *r);

/* lines.c: the LEDs and GPIO lines, which the helper holds */
void lines_start(bt_run *r);               /* whose log and error theirs are */
/* Lets go what an earlier run did not, one that was killed or that could not.
 * What still cannot be is said by lines_say_stuck, once there is a log, and is
 * refused to the script. False with err when the note of them is not read */
bool lines_recover(char *err, size_t errn);
void lines_say_stuck(void);
/* LED:<name> or GPIO:<bank>:<line> on or off, taken at its first word; false
 * when it is not free or not there, and the log says which */
bool lines_set(const char *name, bool on);
void lines_release(void);                  /* each as it was before */
/* Writes the held LEDs again when that is due at now (ms); when it is next
 * due, -1 with none on */
long long lines_tick(long long now);

#endif
