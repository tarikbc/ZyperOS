/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LID_H
#define ZYPEROS_LID_H

#include <stdbool.h>
#include <stddef.h>

/* A clamshell's lid: what closing it does, and the sleep behind it.
 *
 * WHAT A SHUT LID DOES, wherever it is shut:
 *
 *   at once       the screen goes dark. A game is paused, its save written to
 *                 the card and its state beside it, the one it would write as
 *                 it ends, so a sleep that never wakes loses nothing.
 *   then          the handheld sleeps, unless something still has to run:
 *                 music plays on (a song, a book, a video's sound) under the
 *                 one lock, and a download or an update ends first. It sleeps
 *                 as soon as that is over.
 *   opened        the screen is lit and the game goes on; the lock that the
 *                 lid locked is open too.
 *
 * WHILE IT IS SHUT no button does anything but the volume keys and POWER. A
 * click of POWER only lights the screen, for LID_LIT_MS; held for its second,
 * it turns the handheld off (src/powerhold.h), whatever MENU > Power Button
 * says, since a press in a bag is nobody's.
 *
 * WHAT WAKES IT is not only the lid: a charger, POWER and the clock set for
 * the battery do too, and the handheld must never stay awake in a closed bag.
 * So after each wake the lid is asked, and shut it sleeps again
 * (lid_sleep_run). Nothing watches the battery in a sleep, so the clock wakes
 * it, dark, every LID_LOOK_S.
 *
 * THE SLEEP IS SHORT: a look away, and opened it is back at once. Once the
 * profile's `lid_off_s` has gone by with nothing left to do, it is turned off
 * as POWER does, and the next start opens the game where it was. The time
 * runs from the lid, or from the end of the last thing that held the handheld
 * awake, dark or asleep. Three things put it off:
 *
 *   a game not proven saved  its save and its state were not both answered
 *                 for. It is asked once more, and if that fails too it is
 *                 kept asleep, until LID_OFF_UNSAVED_S.
 *   the charger   a power-off with one in is a restart into the charging
 *                 screen, which is no rest, and nothing holds a Charge Limit
 *                 once the kernel is gone. The time starts as it comes out.
 *   the battery   at LID_LOW_PCT it is turned off whatever else.
 *
 * THE LID OPENED ON THE WAY DOWN wakes nothing by itself: its edge has gone
 * by before the kernel listens for it. The kernel's own count of wakeups
 * closes that gap (lid_suspend): read it, look at the lid, write it back, and
 * a wakeup in between makes the write fail, or the sleep after it. The clock
 * is set in between too, at each try.
 *
 * The switch's bounce is the device tree's (`debounce-interval`). The rules
 * here have no SDL and no device, so tools/lid-check.c holds them; the
 * launcher's half is src/lidrun.c, the switch and the clock the handheld's
 * (plat_lid_event and plat_lid_suspend, src/platform.h), and whether a
 * handheld has a lid, and whether it sleeps, its profile's (`lid`). */

/* plat_lid_event's answers: 1 closed, 0 open, -1 no switch (this handheld has
 * none, or its kernel has not made one yet) */
enum { LID_NO_LID = -1, LID_OPEN = 0, LID_CLOSED = 1 };

/* ---- the numbers, all of them ----------------------------------------------- */

/* Asleep this long on the battery over a game that could not be saved, the
 * handheld turns itself off all the same: a flat battery would lose it too. A
 * first value, until a sleep's cost has been measured on a unit. */
#define LID_OFF_UNSAVED_S (8 * 3600)
/* Between two looks at the battery while asleep, and the level that turns it
 * off there: above the launcher's own 2% (src/battempty.h), as the next look
 * is this far away */
#define LID_LOOK_S     (30 * 60)
/* The same on a charger with a Charge Limit set. The kernel's own watch over
 * the limit sleeps too, so the charge goes past it until the next look; a wake
 * costs nothing there. */
#define LID_LOOK_LIMIT_S (5 * 60)
#define LID_LOW_PCT    5
/* The screen lit by POWER with the lid shut */
#define LID_LIT_MS     10000u
/* A kernel that would not sleep is asked again after this */
#define LID_RETRY_MS   60000u
/* Wakeups that come between the look at the lid and the sleep, in a row */
#define LID_RACES      20
/* Sleeps in a row that end by themselves in under LID_SHORT_MS: something
 * keeps waking it, and it waits LID_RETRY_MS, awake and dark */
#define LID_SHORTS     10
#define LID_SHORT_MS   2000u
/* Keys a shut lid covers, pressed for this long, this many at least and none
 * more than LID_LIT_MS after the last: somebody has it open, and the switch is
 * wrong. Then it is an open lid until the switch reads open again. */
#define LID_WRONG_MS   60000u
#define LID_WRONG_KEYS 10
/* A wakeup somewhere that is not over in this long: no sleep now. The kernel's
 * own wait for it has no end. */
#define LID_HOLD_MS    5000u

/* ---- one frame -------------------------------------------------------------- */

typedef struct {
	bool     shut;         /* the lid is shut, and was seen to be */
	bool     lit;          /* ...and POWER has lit the screen */
	unsigned lit_at;
	bool     refused;      /* the last sleep did not take */
	unsigned refused_at;
	int      keys;         /* covered keys pressed, one after another */
	unsigned keys_from, key_at;
	bool     wrong;        /* the switch says shut and is not believed */
} lid_state;

/* What a frame sees */
typedef struct {
	int      lid;          /* plat_lid_event */
	unsigned now;          /* ms */
	bool     stay;         /* music, a download, an update: awake, dark */
	bool     power;        /* POWER clicked since the last frame */
	bool     key;          /* a key the shut lid covers, pressed in it */
} lid_now;

typedef enum {
	LID_ACT_NONE,
	LID_ACT_SHUT,          /* just shut: save, the screen out */
	LID_ACT_SLEEP,         /* nothing left to do: lid_sleep_run */
	LID_ACT_LIGHT,         /* POWER: the screen on */
	LID_ACT_DARK,          /* ...its time over: out again */
	LID_ACT_OPEN,          /* opened: the screen on, all as it was */
	LID_ACT_WRONG,         /* the same, the switch found wrong */
} lid_act;

/* Each asks once. SHUT always comes before the first SLEEP, a frame earlier. */
lid_act lid_frame(lid_state *s, const lid_now *n);

/* ---- one sleep, however many times it wakes ---------------------------------- */

typedef struct {
	bool     slept;        /* the kernel took it and came back */
	bool     opened;       /* the lid was open before the kernel was asked */
	bool     power;        /* POWER is what woke it, or came on the way down */
	bool     due;          /* the clock's time was over before the kernel took it */
	int      err;          /* why it was not taken, an errno; 0 when it was */
	int      races;        /* wakeups on the way down, before it took */
	char     holder[48];   /* the wakeup source that never ended; "" none */
	unsigned ms;           /* asleep, on the clock that counts a sleep */
	int      count_before, count_after;  /* the kernel's own count; -1 unknown */
} lid_slept;

typedef enum {
	LID_END_OPENED,
	LID_END_POWER,         /* POWER woke it, the lid still shut: the screen */
	LID_END_REFUSED,       /* no sleep to be had now: dark and awake */
	LID_END_LOW,           /* the battery: turn off */
	LID_END_LONG,          /* off_s gone by: turn off */
} lid_end;

typedef struct {
	int      (*lid)(void *ctx);                       /* plat_lid_event */
	void     (*sleep)(void *ctx, unsigned s, lid_slept *r);  /* at most s seconds */
	/* The battery's level and whether a charger is in; false: not readable */
	bool     (*battery)(void *ctx, int *pct, bool *charging);
	bool     (*limited)(void *ctx);                   /* a Charge Limit is in force */
	unsigned (*off_s)(void *ctx);                     /* turned off after this long */
	unsigned (*clock_s)(void *ctx);                   /* counts a sleep too */
	void     (*woke)(void *ctx, const lid_slept *r);  /* after each: said, fed; or NULL */
} lid_ops;

/* *since: clock_s as the last thing to do ended, moved on by a charger */
lid_end lid_sleep_run(const lid_ops *o, void *ctx, unsigned *since);

/* What `end` makes of the state, at `now` */
void lid_ended(lid_state *s, lid_end end, unsigned now);

/* ---- the kernel's half, under a directory a test can stand in for ------------ */

#define LID_POWER_DIR   "/sys/power"

/* `mem` into <dir>/state, with the wakeup count's handshake around `lid`. A
 * wakeup source that stays active (<dir>/../class/wakeup) is refused, EBUSY,
 * and named, after LID_HOLD_MS.
 * What `mem` comes to is the kernel's mem_sleep: on the RG35XX SP
 * suspend-to-idle, the only one its firmware leaves. True when it slept. */
typedef struct {
	int  (*lid)(void *ctx);
	/* The clock set for what is left, before every try: one that went off on
	 * the way down is a wakeup like any other, and the next try would sleep
	 * with none ahead. False: the time is over (r->due). NULL: no clock */
	bool (*arm)(void *ctx);
	/* POWER has come since this sleep was asked for; NULL: not known */
	bool (*power)(void *ctx);
} lid_way;

bool lid_suspend(const char *dir, const lid_way *way, void *ctx, lid_slept *r);

/* Wake in `s` seconds, by the clock whose sysfs directory is `rtc`; 0 takes a
 * set one back. False when the clock would not take it. */
bool lid_alarm(const char *rtc, unsigned s);
/* The alarm for `until`, on lid_boot_ms's clock, never before it: the RTC
 * counts from its own last whole second, up to one early. False when `until`
 * has gone by, with nothing set; *set: the clock took it */
bool lid_alarm_until(const char *rtc, unsigned until, bool *set);
/* The clock whose `name` starts with `name`, under `dir` ("/sys/class/rtc") */
bool lid_alarm_find(const char *dir, const char *name, char *out, size_t n);

/* How often the interrupt named `name` has come, all processors together,
 * from /proc/interrupts (`path`); -1 when it is not there */
long lid_irqs(const char *path, const char *name);

/* Seconds and milliseconds of the clock that goes on through a sleep */
unsigned lid_boot_ms(void);

#endif
