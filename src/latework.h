/* Work that can wait: when it may run.
 *
 * The start is the card's: everything up to the home's first frame reads from
 * it, and whatever else reads or writes it then makes that frame later. So
 * work that nothing on the home waits for (a file moved to its new place, a
 * recording mended, a report written, a daemon started) runs only once the
 * home has drawn its first frame and ten seconds have passed with no game
 * running. A game that starts stops it at once: latework_may is false from
 * the moment a game is opened until ten seconds after it is closed, when the
 * home has the card again for its own pictures. The whole span counts, not
 * the passes of the game's loop: the in-game menu over a paused game makes no
 * pass, and a game run the slow way (Diatom not resident) has another loop.
 *
 * Two questions (src/panel.h has both for the launcher's files):
 * late_work_may(), for work that stands back for every game and asks again
 * between its steps; late_work_start_over(), true once and for good, for what
 * begins once the start is over and then stays.
 *
 * A device's own late work is a hook (latework_hook_start, below): the
 * card's launch.sh runs device_late, once a boot, when the launcher says so,
 * or when a launcher ends with no home ever drawn (latework_home_mark).
 *
 * The rule has no clock and no state of its own: the launcher keeps one
 * latework (src/main.c). tools/latework-check.c walks it. */
#ifndef ZYPEROS_LATEWORK_H
#define ZYPEROS_LATEWORK_H

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <unistd.h>

#define LATEWORK_AFTER_MS 10000u

typedef struct {
	bool     drawn;   /* the home's first frame is up */
	bool     over;    /* the start is over (latework_start_over), for good */
	bool     game;    /* a game is open, from its start to its end */
	unsigned since;   /* when it came up, or a game's end or last pass, in ms */
} latework;

/* The home's first frame, at `now`: the ten seconds begin. Once */
static inline void latework_first_frame(latework *l, unsigned now)
{
	if (l->drawn) return;
	l->drawn = true;
	l->since = now;
}

/* A pass of a game's loop, at `now`: nothing that can wait runs, and the ten
 * seconds begin again when the passes stop. Before the first frame a game
 * changes nothing: there is nothing to hold back yet */
static inline void latework_game(latework *l, unsigned now)
{
	if (l->drawn) l->since = now;
}

/* A game is opened: nothing that can wait runs until latework_game_close,
 * whatever its loop does meanwhile (the in-game menu, a loading screen, the
 * launcher's own reads before the first pass) */
static inline void latework_game_open(latework *l)
{
	l->game = true;
}

/* ...and closed, at `now`: the ten seconds begin again */
static inline void latework_game_close(latework *l, unsigned now)
{
	l->game = false;
	if (l->drawn) l->since = now;
}

/* May work that can wait run at `now`, where the wait is `after` ms? The
 * clock may wrap. The launcher's wait is LATEWORK_AFTER_MS; a check on the
 * host may name a shorter one (latework_after_env), so that it need not stand
 * ten real seconds, and everything else of the rule holds for it as well */
static inline bool latework_may_after(const latework *l, unsigned now, unsigned after)
{
	return l->drawn && !l->game && now - l->since >= after;
}

/* May work that can wait run at `now`? */
static inline bool latework_may(const latework *l, unsigned now)
{
	return latework_may_after(l, now, LATEWORK_AFTER_MS);
}

/* The wait a check asked for in `said` (the environment's
 * ZYPEROS_LATE_WORK_MS): a whole number of ms, never longer than the
 * launcher's own. Nothing said, or not a number: the launcher's own. So the
 * name can only shorten the wait, and only for whoever sets it on purpose */
static inline unsigned latework_after_env(const char *said)
{
	unsigned v = 0;
	const char *p = said;

	if (!p || !*p) return LATEWORK_AFTER_MS;
	for (; *p; p++) {
		if (*p < '0' || *p > '9') return LATEWORK_AFTER_MS;
		if (v > LATEWORK_AFTER_MS) continue;
		v = v * 10 + (unsigned)(*p - '0');
	}
	return v < LATEWORK_AFTER_MS ? v : LATEWORK_AFTER_MS;
}

/* Is the start over? True once work that can wait may run for the first
 * time, and then for as long as the launcher lives: a game does not take it
 * back. For what begins once and stays (a daemon the player turned on), where
 * latework_may is for work that must stand back for every game. A player who
 * never lets the home rest gets it too: only time counts, not the buttons. A
 * launcher that starts again after a port is a start again */
static inline bool latework_start_over_after(latework *l, unsigned now, unsigned after)
{
	if (!l->over && latework_may_after(l, now, after)) l->over = true;
	return l->over;
}
static inline bool latework_start_over(latework *l, unsigned now)
{
	return latework_start_over_after(l, now, LATEWORK_AFTER_MS);
}

/* A device's own work that can wait (the card's launch.sh, device_late):
 * a job of the script waits on the FIFO `fifo` and runs device_late when a
 * line comes. The launcher writes that line once, the first time
 * latework_may is true, so the job starts by the launcher's word and not by a
 * clock. 1 a job took the word; 0 none waits (no FIFO, or nobody reads it: a
 * device with nothing to do, or a launcher that started again); -1 it failed.
 * It never waits: with no reader the open comes back at once. A job that
 * dies between the open and the write is a failed write and no SIGPIPE: the
 * signal is ignored for the one write (the launcher's thread, which is the
 * only one that sets it) */
static inline int latework_hook_start(const char *fifo)
{
	struct sigaction ign, old;
	int fd = open(fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC), ok;

	if (fd < 0) return errno == ENXIO || errno == ENOENT ? 0 : -1;
	sigemptyset(&ign.sa_mask);
	ign.sa_flags = 0;
	ign.sa_handler = SIG_IGN;
	sigaction(SIGPIPE, &ign, &old);
	ok = write(fd, "1\n", 2) == 2;
	sigaction(SIGPIPE, &old, NULL);
	close(fd);
	return ok ? 1 : -1;
}

/* The home's first frame, said to launch.sh as a file (`mark`, in /run): a
 * launcher that ends with the file not there drew no home, and the script
 * then gives the hook its word itself, since no launcher may ever do it.
 * Nothing where the folder is not there (a desk build) */
static inline void latework_home_mark(const char *mark)
{
	int fd = open(mark, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);

	if (fd >= 0) close(fd);
}

#endif
