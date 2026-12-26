/* SPDX-License-Identifier: GPL-3.0-only */
/* Board Tests, the launcher's side of zyperos-tests (boardtest/boardtest.h has
 * the helper's files), with no screen: it reads the list, the status, the
 * answers and the journal, writes the player's lines to the FIFO, keeps a
 * test's result in board-tests.log and says why a test cannot start.
 *
 * The screens call it from their one loop, so nothing here waits on another
 * process: not on a FIFO, not on the run's lock, and no file is read past a
 * size set for it. btest_save and btest_journal_drop do wait on the card,
 * which they flush to: a screen draws its frame first. A reader takes whole
 * lines only and passes over what it does not know.
 *
 * No SDL: tools/boardtest-model-check.c links it with src/atomic.c and
 * src/cableid.c (its SHA-256) alone. */
#ifndef ZYPEROS_BOARDTEST_H
#define ZYPEROS_BOARDTEST_H

#include <stdbool.h>
#include <stddef.h>

#include "../boardtest/bounds.h"
#include "i18n_ids.h"

#define BTEST_RUN_DIR  "/run/zyperos-tests"
#define BTEST_LOG_NAME "board-tests.log"
#define BTEST_LOG_KEEP (256L * 1024)     /* of the blocks before the new one */
#define BTEST_KEYS_MAX 32                /* a test's questions */
#define BTEST_END_S    BT_END_S          /* the most a helper told to stop takes to end */
#define BTEST_CHANGED  BT_CHANGED_EXIT   /* the exit status of a run whose file is not btest_test's sum any more */

/* Where things are and what this handheld is, set by the caller before the
 * first call that needs them (and by the check, to folders of its own) */
typedef struct {
	const char *run;                   /* the helper's --run: BTEST_RUN_DIR */
	const char *state;                 /* its --state: P_USERDATA */
	const char *logs;                  /* the logs folder, BTEST_LOG_NAME in it */
	const char *handheld, *board, *version;   /* its --handheld, --board, --version */
} btest_place;
extern btest_place btest_at;

/* sum: the SHA-256 of the file as it was listed, lowercase hex; "" for a
 * damaged one that was not read */
typedef struct { char fit[8], id[41], name[65], says[201], path[256], sum[65]; int item, limit, lines; } btest_test;
/* The list zyperos-tests wrote: how many of its tests, max at most, are in
 * out. None when the file is not there */
int btest_list_read(const char *file, btest_test *out, int max);

/* A test file's script, for The Script: its bytes after the header, ended
 * with a NUL that *len does not count; the caller's to free. NULL for a file
 * that is not there, that is not the one of this sum (the list's) or that has
 * no header. To be read by a person: the helper reads the file again, and
 * holds it to the same sum */
char *btest_script_read(const char *file, const char *sum, size_t *len);
/* The keys of the questions a script asks, each once, in its order, as far as
 * its text names them (a key the shell makes is not one); how many, max at
 * most, are in keys */
int btest_script_asks(const char *script, char keys[][33], int max);

typedef enum { BTEST_STARTING, BTEST_STEP, BTEST_ASK, BTEST_UNDO, BTEST_DONE, BTEST_STOPPED, BTEST_TIMEOUT, BTEST_FAILED, BTEST_REFUSED } btest_state;
typedef struct { btest_state state; int seq, step, total, nanswers; char words[201], answer[7][49], error[161]; } btest_status;
/* The helper's status file. False, with
 * out empty, until it says a seq and a state */
bool btest_status_read(const char *file, btest_status *out);
/* A line to the helper's FIFO. False at once when nobody reads it */
bool btest_say_answer(int seq, int answer);
bool btest_say_again(int seq);
bool btest_say_stop(void);

/* A test runs: the helper's lock is held. Asked without taking it, so at any
 * moment, also while a helper starts */
bool btest_running(void);
/* The run's folder, shut to others as the helper has it. Before `list`, which
 * does not make the folder of --out */
bool btest_folder(void);
/* Before a run is started: the folders are there and the last run's status is
 * gone, so that an old end is never read as the new one. False when a test
 * runs, or any of that fails: start none */
bool btest_ready(void);

typedef struct { char key[33], answer[49]; } btest_answer;
/* The answers, one a key, the last of a key counting, in the order the keys
 * came; how many of them, max at most, are in out */
int btest_answers_read(const char *file, btest_answer *out, int max);
/* The journal: a test whose answers were neither kept nor given up. Of t its
 * path, id, item and name; of end its step (0 0 before the first) and, when it
 * says how it ended (`ended`), its state. One that does not was cut short */
typedef struct { btest_test t; btest_status end; bool ended; btest_answer a[BTEST_KEYS_MAX]; int n; } btest_journal;
/* False when there is none */
bool btest_journal_read(btest_journal *out);
/* Taken away, and that flushed to the card */
void btest_journal_drop(void);
/* With no test running: whether what this boot's tests changed is back as it
 * was. All that say so are in RAM, gone with a restart, which puts all back:
 * the helper's file restart, there once a run did not put all back; its file
 * unended, left by a run that never ended; and a status with no end, a helper
 * killed with no run since, so its undo never ran */
bool btest_put_back(void);
/* One block in board-tests.log: item, id, handheld, board, version, how it ended, the answers, the script's log.
 * restarted: the test was found in the journal, and of end only step and total
 * are read. The script's lines are set in two spaces. True once it is flushed
 * to the card; false when the card does not take it, with the log as it was
 * unless only the flush of its folder failed */
bool btest_save(const btest_test *t, const btest_status *end, const btest_answer *a, int n, bool restarted);
/* Why a test cannot start now: S_COUNT for none (battery under 20% off the charger, a game open, an update downloading) */
str_id btest_blocked(int battery, bool charging, bool game, bool updating);

#endif
