/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped.
 *
 * A TrimUI Brick on 1.1.2 froze twice in a game on the GPU's path
 * (2026-12-20, Board #225): the picture and the sound stood still while
 * plastron's hwdog petted the watchdog to the end, and POWER held until the
 * power chip's cut was the way out, which took the log's last lines with it
 * and left the card for its check to repair. The launcher's own watchdog
 * (src/wdog.h) and hwdog watch the launcher's loop, which came round all
 * along: a stuck Diatom was nobody's to see, and nothing said where it was
 * stuck.
 *
 * So while the launcher waits on a game (plat_resident_wait), it looks at
 * Diatom once a second. A game is stuck when for GAMESTALL_MS
 *   - Diatom's loop has not come round: the count it keeps in
 *     /tmp/diatom-now.turns (diatom/src/now.h);
 *   - no thread of it has used the CPU but the sound's own, which plays on
 *     by itself (SDL's, and Bluetooth's in alsa-lib). Until 1.1.3 its time
 *     counted too, and hid a game stuck with its sound going on. A hundredth
 *     of a core is allowed: a driver's wait wakes now and then to look again;
 *   - it has read nothing of the card and written nothing to it
 *     (/proc/<pid>/io, where the kernel has it).
 * A long build of shaders uses the CPU, a slow load reads, a still picture's
 * loop comes round, and a paused game is not waited on: none is stuck. Not
 * seen: a game that computes for ever, which looks like a long build.
 *
 * Then it says, in its log: each of Diatom's threads, its state, where in
 * the kernel it waits (wchan) and its kernel stack; it asks the kernel for
 * every blocked task's (sysrq w, into the kernel's log, which the log
 * follows); and it writes its log to the card (fsync), so a power cut after
 * it no longer takes it. A loop that comes round after that was not stuck,
 * and a line says so and after how long: how often that is true decides
 * whether anything may ever act on this. Nothing is done to the game: a
 * record of the fault, not a cure. A game the player stops, or POWER's own
 * way out, is not looked at (sent_stop).
 *
 * While the loop comes round, a look is the read of 8 bytes in memory; the
 * threads are looked at only once it stands. Plain C, no SDL:
 * tools/gamestall-check.c holds it against a /proc of its own. */
#ifndef ZYPEROS_GAMESTALL_H
#define ZYPEROS_GAMESTALL_H

#include <stdbool.h>

#define GAMESTALL_MS   10000u
#define GAMESTALL_LOOK 1000u     /* between two looks */
#define GAMESTALL_IDLE 10u       /* CPU time still taken for none in GAMESTALL_MS:
                                  * the clock's hundredths, a hundredth of a core */
#define GAMESTALL_MOST 3u        /* records a wait */

typedef struct {
	bool     counted;            /* the loop's count was read at the last look */
	unsigned turns;              /* ...and what it was */
	bool     based;              /* `ticks` and `bytes` are known */
	unsigned long long ticks, bytes;
	unsigned since;              /* nothing of it has worked since (ms) */
	unsigned turned;             /* its loop last came round (ms) */
	unsigned looked;             /* the last look, 0 none yet */
	bool     said;               /* said to be stuck, and not gone on since */
	unsigned records;            /* how often in this wait */
	unsigned stood;              /* how long the loop stood before it went on */
} gamestall;

typedef enum { GAMESTALL_NOTHING, GAMESTALL_STUCK, GAMESTALL_WENT_ON } gamestall_word;

/* A new wait on a game: nothing known */
void gamestall_begin(gamestall *g);

/* A look at `now` (ms) at process `pid` in `proc` ("/proc"), its loop's count
 * in `turns`: stuck at the first look that finds it so, went on at the first
 * that finds its loop round again after that. With no count to read, CPU
 * time and the card's reads stand in for it; with neither to read, the watch
 * starts again */
gamestall_word gamestall_look(gamestall *g, const char *proc, const char *turns, int pid, unsigned now);

/* How often the loop of process `pid` has come round, from `path` */
bool gamestall_turns(const char *path, int pid, unsigned *turns);

/* What process `pid` has done: the CPU time of its threads but the sound's
 * (utime and stime), and the bytes read from the card and written to it, 0
 * where the kernel does not say */
bool gamestall_work(const char *proc, int pid, unsigned long long *ticks, unsigned long long *bytes);

/* The record into `fd`: each thread of `pid`, its state, wchan and kernel
 * stack, then sysrq w (`proc`/sysrq-trigger) and an fsync of `fd` */
void gamestall_record(const char *proc, int pid, int fd);

/* plat_resident_wait's look, a second apart: true when it recorded */
bool gamestall_watch(gamestall *g, int pid, unsigned now);

#endif
