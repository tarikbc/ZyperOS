/* SPDX-License-Identifier: GPL-3.0-only */
/* The lid (src/lid.h), with no device and no SDL: what each frame asks for, one
 * sleep however many times it wakes, and the kernel's half against a
 * /sys/power and a /sys/class/rtc of files.
 *
 * Among them the ways a closed handheld was left awake or asleep for good: a
 * wake with the lid still shut (a charger, the clock), the lid opened on the
 * way down, a kernel that will not sleep, a battery found low at a look, and
 * something that wakes it again and again. That a sleep is no stuck launcher
 * is check-usbhang's and check-hwdog's, and that the chip's watchdog stops for
 * it check-rg35xxsp-features'. A real sleep is a unit's to prove
 * (docs/devices/rg35xxsp.md). */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* lid.c's writes to a sysfs file, answered as the kernel would where a plain
 * file cannot: `mem` to state is EBUSY this many times */
static int g_busy;
static ssize_t put_write(int fd, const void *v, size_t n)
{
	if (g_busy > 0 && n == 3 && !memcmp(v, "mem", 3)) {
		g_busy--;
		errno = EBUSY;
		return -1;
	}
	return write(fd, v, n);
}
/* ...and its wait for a wakeup source, which takes no time here */
static int g_naps, g_ends_at;
static void put_nap(unsigned us);
#define write put_write
#define usleep put_nap
#include "../src/lid.c"
#undef write
#undef usleep

static int checks, failures;

#define CK(cond, ...) do { \
	checks++; \
	if (!(cond)) { failures++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } \
} while (0)

/* ---- the frame ---------------------------------------------------------------- */

static lid_state S;
static unsigned  T;

static lid_act frame(int lid, bool stay, bool power)
{
	return lid_frame(&S, &(lid_now){ lid, T, stay, power, false });
}

static lid_act key(void)
{
	return lid_frame(&S, &(lid_now){ LID_CLOSED, T, false, false, true });
}

/* A switch that says shut for good, with somebody at the keys */
static void check_wrong(void)
{
	lid_act a = LID_ACT_NONE;
	int i;

	printf("  a switch that fails shut\n");
	S = (lid_state){ 0 };
	T = 0xffffff00u;             /* the clock's wrap on the way */
	frame(LID_CLOSED, false, false);
	CK(frame(LID_CLOSED, false, true) == LID_ACT_LIGHT, "POWER: no light");
	/* A key every 5 s keeps the light POWER put on, and at a minute wins */
	for (i = 0; i < 12; i++, T += 5000) {
		a = key();
		CK(a == LID_ACT_NONE && S.lit, "key %d, %d s in: act %d", i + 1, i * 5, a);
	}
	a = key();
	CK(a == LID_ACT_WRONG && S.wrong && !S.shut, "a minute of keys: act %d", a);
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE && frame(LID_CLOSED, false, true) == LID_ACT_NONE,
	   "found wrong: still listened to");
	/* Reads open once: a switch again */
	CK(frame(LID_OPEN, false, false) == LID_ACT_NONE && !S.wrong, "reads open: still taken as wrong");
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SHUT, "shut after that: not dark");

	/* Few presses, or with long gaps, are a bag's */
	S = (lid_state){ 0 };
	T = 5000;
	frame(LID_CLOSED, false, false);
	for (i = 0; i < 40; i++, T += LID_LIT_MS + 1)
		CK(key() != LID_ACT_WRONG, "a key now and then: the switch taken as wrong at the %dth", i + 1);
	S = (lid_state){ 0 };
	frame(LID_CLOSED, false, false);
	for (i = 0; i < 8; i++, T += 9000) CK(key() != LID_ACT_WRONG, "%d keys in %d s: wrong", i + 1, i * 9);
	S = (lid_state){ 0 };
	frame(LID_CLOSED, false, false);
	for (i = 0; i < 200; i++, T += 100) CK(key() != LID_ACT_WRONG, "200 keys in 20 s: wrong after %d", i + 1);
}

static void check_frames(void)
{
	printf("  what each frame asks for\n");
	S = (lid_state){ 0 };
	T = 1000;
	CK(frame(LID_NO_LID, false, false) == LID_ACT_NONE && !S.shut, "no switch: something asked for");
	CK(frame(LID_OPEN, false, true) == LID_ACT_NONE, "an open lid: POWER taken");
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SHUT && S.shut, "shut: the screen not dark first");
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SLEEP, "nothing to do: no sleep");
	CK(frame(LID_CLOSED, true, false) == LID_ACT_NONE, "music or a download: a sleep all the same");
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SLEEP, "the music over: no sleep");
	CK(frame(LID_OPEN, false, false) == LID_ACT_OPEN && !S.shut, "opened: not lit");
	CK(frame(LID_OPEN, false, false) == LID_ACT_NONE, "opened twice");
	CK(frame(LID_CLOSED, true, false) == LID_ACT_SHUT, "shut again with music: not dark");
	CK(frame(LID_NO_LID, false, false) == LID_ACT_OPEN, "a switch that went away: left dark");

	/* POWER, the lid shut: the screen for its time, no more */
	S = (lid_state){ 0 };
	frame(LID_CLOSED, false, false);
	CK(frame(LID_CLOSED, false, true) == LID_ACT_LIGHT, "POWER: no light");
	T += LID_LIT_MS - 1;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE, "lit: asleep before its time is over");
	T += 1;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_DARK, "its time over: still lit");
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SLEEP, "dark again: no sleep");
	/* ...POWER as what woke it: lit without a second press */
	lid_ended(&S, LID_END_POWER, T);
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE && S.lit, "woken by POWER: not lit");
	T += LID_LIT_MS;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_DARK, "woken by POWER: lit for good");
	/* A new press starts the time again */
	frame(LID_CLOSED, false, true);
	T += LID_LIT_MS / 2;
	CK(frame(LID_CLOSED, false, true) == LID_ACT_LIGHT, "a second press: nothing");
	T += LID_LIT_MS / 2;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE, "a second press: its time not started again");

	/* A kernel that would not: asked again after a while, never at each frame */
	S = (lid_state){ 0 };
	frame(LID_CLOSED, false, false);
	lid_ended(&S, LID_END_REFUSED, T);
	T += LID_RETRY_MS - 1;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE, "refused: asked again at once");
	T += 1;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SLEEP, "refused: never asked again");
	lid_ended(&S, LID_END_REFUSED, T);
	CK(frame(LID_OPEN, false, false) == LID_ACT_OPEN, "refused, then opened: not lit");
	frame(LID_CLOSED, false, false);
	CK(frame(LID_CLOSED, false, false) == LID_ACT_SLEEP, "the refusal kept over an opening");
	/* The clock's wrap */
	S = (lid_state){ 0 };
	T = 0xffffff00u;
	frame(LID_CLOSED, false, false);
	frame(LID_CLOSED, false, true);
	T += 0x200;
	CK(frame(LID_CLOSED, false, false) == LID_ACT_NONE, "lit across the clock's wrap: dark");
}

/* ---- one sleep ------------------------------------------------------------------ */

/* A long time to be turned off after, with looks at the battery in it */
#define W_LONG_S (8 * 3600)

/* A handheld of numbers: each sleep takes `each` seconds or what it was
 * given, and at the nth something else happens */
static struct {
	unsigned clock, each, off, rested, asked[64];
	int      sleeps, lid_open_at, open_before_at, refuse_at, due_at, power_at, pct, drain, charge_from, charge_to;
	bool     no_battery, limit;
} W;

static int w_lid(void *c)
{
	(void)c;
	return W.lid_open_at && W.sleeps >= W.lid_open_at ? LID_OPEN : LID_CLOSED;
}

static void w_sleep(void *c, unsigned s, lid_slept *r)
{
	unsigned took = W.each && W.each < s ? W.each : s;

	(void)c;
	if (W.sleeps < 64) W.asked[W.sleeps] = s;
	W.sleeps++;
	if (W.sleeps == W.open_before_at) { r->opened = true; return; }
	if (W.sleeps == W.refuse_at) { r->err = EIO; return; }
	if (W.sleeps == W.due_at) { W.clock += s; r->due = true; return; }
	W.clock += took;
	W.pct -= W.drain;
	r->slept = true;
	r->ms = took * 1000u;
	r->power = W.sleeps == W.power_at;
}

static bool w_battery(void *c, int *pct, bool *charging)
{
	(void)c;
	*pct = W.pct;
	*charging = W.charge_to && W.sleeps >= W.charge_from && W.sleeps < W.charge_to;
	return !W.no_battery;
}

static bool w_limited(void *c) { (void)c; return W.limit; }
static unsigned w_off(void *c) { (void)c; return W.off; }
static unsigned w_clock(void *c) { (void)c; return W.clock; }

static lid_end run(void)
{
	unsigned since;
	static const lid_ops o = { w_lid, w_sleep, w_battery, w_limited, w_off, w_clock, NULL };

	W.clock = 0xfffff000u;       /* wraps on the way */
	if (!W.pct) W.pct = 80;
	if (!W.off) W.off = W_LONG_S;
	since = W.clock - W.rested;
	return lid_sleep_run(&o, NULL, &since);
}

static void check_sleep(void)
{
	lid_end e;

	printf("  one sleep, however many times it wakes\n");
	W = (typeof(W)){ .lid_open_at = 1, .each = 60 };
	CK(run() == LID_END_OPENED && W.sleeps == 1, "opened: %d sleeps", W.sleeps);
	/* A charger put in, the clock: awake with the lid still shut */
	W = (typeof(W)){ .lid_open_at = 4, .each = 60 };
	CK(run() == LID_END_OPENED && W.sleeps == 4, "woken with the lid shut: not asleep again (%d sleeps)", W.sleeps);
	W = (typeof(W)){ .open_before_at = 1 };
	CK(run() == LID_END_OPENED && W.sleeps == 1, "opened on the way down: asleep");
	W = (typeof(W)){ .power_at = 3, .each = 60 };
	CK(run() == LID_END_POWER && W.sleeps == 3, "POWER: %d sleeps", W.sleeps);
	W = (typeof(W)){ .power_at = 2, .lid_open_at = 2, .each = 60 };
	CK(run() == LID_END_OPENED, "opened as POWER is pressed: only lit");
	W = (typeof(W)){ .refuse_at = 1 };
	CK(run() == LID_END_REFUSED, "a refusal: asleep");

	/* The battery, looked at every LID_LOOK_S */
	W = (typeof(W)){ .pct = 20, .drain = 5 };
	e = run();
	CK(e == LID_END_LOW && W.sleeps == 3 && W.pct == LID_LOW_PCT, "20%%, 5 a look: end %d after %d looks at %d%%", e,
	   W.sleeps, W.pct);
	CK(W.asked[0] == LID_LOOK_S, "the first look after %u s", W.asked[0]);
	W = (typeof(W)){ .pct = LID_LOW_PCT };
	CK(run() == LID_END_LOW && W.sleeps == 0, "shut at %d%%: a sleep first", LID_LOW_PCT);
	/* A look answered early (a charger's wake) is no whole look's time */
	W = (typeof(W)){ .each = 100 };
	CK(run() == LID_END_LONG && W.sleeps == W_LONG_S / 100, "%d s in sleeps of 100 s: off after %d", W_LONG_S,
	   W.sleeps);
	W = (typeof(W)){ .each = 0 };
	CK(run() == LID_END_LONG && W.sleeps == W_LONG_S / LID_LOOK_S, "off after %d looks", W.sleeps);
	/* On the charger neither counts, and the hours start when it goes */
	W = (typeof(W)){ .pct = 3, .charge_from = 0, .charge_to = 50, .lid_open_at = 40 };
	CK(run() == LID_END_OPENED && W.sleeps == 40, "on the charger: turned off after %d looks", W.sleeps);
	W = (typeof(W)){ .charge_from = 0, .charge_to = 5 };
	CK(run() == LID_END_LONG && W.sleeps == 5 + W_LONG_S / LID_LOOK_S, "the charger out at the fifth look: off after %d",
	   W.sleeps);
	/* A Charge Limit: a shorter look, on the charger only */
	W = (typeof(W)){ .limit = true, .charge_from = 0, .charge_to = 3 };
	run();
	CK(W.asked[0] == LID_LOOK_LIMIT_S && W.asked[2] == LID_LOOK_LIMIT_S && W.asked[3] == LID_LOOK_S,
	   "a limit: looks of %u, %u and, the charger out, %u s", W.asked[0], W.asked[2], W.asked[3]);
	W = (typeof(W)){ .charge_from = 0, .charge_to = 3 };
	run();
	CK(W.asked[0] == LID_LOOK_S, "the charger, no limit: a look after %u s", W.asked[0]);
	/* The short sleep: off after it, from the last thing that ended, and
	 * from the charger coming out, not from the look before that */
	W = (typeof(W)){ .off = 300 };
	CK(run() == LID_END_LONG && W.sleeps == 1 && W.asked[0] == 300, "off after 300 s: %d sleeps, %u s", W.sleeps,
	   W.asked[0]);
	/* Its last second gone by before the kernel took it: off, not refused */
	W = (typeof(W)){ .off = 300, .each = 299, .due_at = 2 };
	CK(run() == LID_END_LONG && W.sleeps == 2 && W.asked[1] == 1, "the time over on the way down: %d sleeps", W.sleeps);
	W = (typeof(W)){ .off = 300, .rested = 200 };
	CK(run() == LID_END_LONG && W.asked[0] == 100, "200 s at rest already: %u s more", W.asked[0]);
	W = (typeof(W)){ .off = 300, .rested = 300 };
	CK(run() == LID_END_LONG && W.sleeps == 0, "its time over: a sleep first");
	W = (typeof(W)){ .off = 300, .charge_from = 0, .charge_to = 5 };
	CK(run() == LID_END_LONG && W.sleeps == 6 && W.asked[5] == 300,
	   "the charger out: off after %d sleeps, the last of %u s", W.sleeps, W.asked[5]);
	W = (typeof(W)){ .off = 300, .lid_open_at = 1, .each = 60 };
	CK(run() == LID_END_OPENED, "a quick look: not opened");
	W = (typeof(W)){ .no_battery = true, .pct = 1 };
	CK(run() == LID_END_LONG, "a battery that cannot be read: taken as empty");

	/* Something that wakes it at once, for ever */
	W = (typeof(W)){ .each = 1 };
	CK(run() == LID_END_REFUSED && W.sleeps == LID_SHORTS, "sleeps of 1 s: %d in a row", W.sleeps);
}

/* ---- the kernel's half ------------------------------------------------------------ */

static char g_dir[200];

static const char *at(const char *name)
{
	static char p[2][320];
	static int k;

	k = !k;
	snprintf(p[k], sizeof p[k], "%s/%s", g_dir, name);
	return p[k];
}

static void put_text(const char *name, const char *text)
{
	FILE *f = fopen(at(name), "w");

	if (f) { fputs(text, f); fclose(f); }
}

static const char *text(const char *name)
{
	static char v[256];
	FILE *f = fopen(at(name), "r");
	size_t n = f ? fread(v, 1, sizeof v - 1, f) : 0;

	v[n] = '\0';
	if (f) fclose(f);
	return v;
}

static int g_looks, g_open_at;       /* opened at the nth look */
static bool g_wake_at_look;          /* a wakeup right after the first look: the count's write fails */

static int k_lid(void *c)
{
	(void)c;
	g_looks++;
	if (g_wake_at_look && g_looks == 1) {
		/* The kernel answers EINVAL; a folder in its place, EISDIR */
		unlink(at("wakeup_count"));
		mkdir(at("wakeup_count"), 0755);
	} else if (g_wake_at_look && g_looks == 2) {
		rmdir(at("wakeup_count"));
		put_text("wakeup_count", "8\n");
	}
	return g_open_at && g_looks >= g_open_at ? LID_OPEN : LID_CLOSED;
}

static int g_arms, g_due_at;         /* the clock set; the nth time, its time is over */
static int g_arm_races;              /* that alarm goes off on the way down, this many times */
static int g_asks, g_press_at;       /* POWER has come at the nth question */

static bool k_arm(void *c)
{
	(void)c;
	if (++g_arms == g_due_at) return false;
	/* It goes off before the kernel is down: the write to state is EBUSY */
	if (g_arms <= g_arm_races) g_busy = 1;
	return true;
}

static bool k_power(void *c)
{
	(void)c;
	return g_press_at && ++g_asks >= g_press_at;
}

static const lid_way K_WAY = { k_lid, NULL, NULL }, K_CLOCK = { k_lid, k_arm, k_power };

static bool ask(lid_slept *r)
{
	g_looks = 0;
	return lid_suspend(g_dir, &K_WAY, NULL, r);
}

static bool ask_clock(lid_slept *r)
{
	g_looks = g_arms = g_asks = 0;
	return lid_suspend(g_dir, &K_CLOCK, NULL, r);
}

static void put_nap(unsigned us)
{
	(void)us;
	if (++g_naps == g_ends_at) put_text("class/wakeup/wakeup3/active_time_ms", "0\n");
}

/* A wakeup source that is active: waited for, and named when it never ends */
static void check_holder(void)
{
	char power[300];
	lid_slept r;

	mkdir(at("class"), 0755);
	mkdir(at("class/wakeup"), 0755);
	mkdir(at("class/wakeup/wakeup3"), 0755);
	put_text("class/wakeup/wakeup3/name", "axp20x-usb\n");
	put_text("class/wakeup/wakeup3/active_time_ms", "1200\n");
	mkdir(at("power"), 0755);
	put_text("power/wakeup_count", "42\n");
	put_text("power/state", "");
	snprintf(power, sizeof power, "%s", at("power"));
	g_open_at = g_looks = g_naps = 0;
	g_ends_at = 5;
	CK(lid_suspend(power, &K_WAY, NULL, &r) && r.slept && !r.holder[0] && g_naps == 5,
	   "a source that ends: slept %d, after %d naps, held by \"%s\"", r.slept, g_naps, r.holder);
	put_text("class/wakeup/wakeup3/active_time_ms", "1200\n");
	put_text("power/state", "");
	g_ends_at = 0;
	CK(!lid_suspend(power, &K_WAY, NULL, &r) && !r.opened && r.err == EBUSY && !strcmp(r.holder, "axp20x-usb") &&
	   !text("power/state")[0], "one that never ends: errno %d, held by \"%s\"", r.err, r.holder);
	g_looks = 0;
	g_open_at = 3;
	CK(!lid_suspend(power, &K_WAY, NULL, &r) && r.opened && !r.holder[0], "opened in the wait: opened %d", r.opened);
	g_open_at = 0;
	unlink(at("class/wakeup/wakeup3/name"));
	unlink(at("class/wakeup/wakeup3/active_time_ms"));
	rmdir(at("class/wakeup/wakeup3"));
	rmdir(at("class/wakeup"));
	rmdir(at("class"));
	unlink(at("power/wakeup_count"));
	unlink(at("power/state"));
	rmdir(at("power"));
}

static void check_kernel(void)
{
	lid_slept r;
	char found[256];

	printf("  the kernel's half\n");
	snprintf(g_dir, sizeof g_dir, "/tmp/lid-check-XXXXXX");
	if (!mkdtemp(g_dir)) { CK(false, "no folder: %s", strerror(errno)); return; }
	mkdir(at("suspend_stats"), 0755);
	put_text("suspend_stats/success", "7\n");
	put_text("mem_sleep", "[s2idle]\n");
	put_text("wakeup_count", "42\n");
	put_text("state", "");
	CK(ask(&r) && r.slept && !r.err && r.races == 0, "asked: not taken (errno %d)", r.err);
	CK(!strcmp(text("state"), "mem"), "state got \"%s\", not mem", text("state"));
	CK(!strncmp(text("wakeup_count"), "42", 2), "the wakeup count not handed back: \"%s\"", text("wakeup_count"));
	CK(!strcmp(text("mem_sleep"), "[s2idle]\n"), "mem_sleep written: \"%s\"", text("mem_sleep"));
	CK(r.count_before == 7 && r.count_after == 7, "the kernel's count %d to %d", r.count_before, r.count_after);

	/* The lid opened before the kernel was asked */
	put_text("state", "");
	g_open_at = 1;
	CK(!ask(&r) && r.opened && !r.slept && !text("state")[0], "already open: \"%s\" to state", text("state"));
	/* ...between the look and the sleep: the count's write fails, the lid is
	 * looked at again and is open */
	g_open_at = 2;
	g_wake_at_look = true;
	CK(!ask(&r) && r.opened && r.races == 1 && !text("state")[0], "opened on the way down: opened %d, races %d, \"%s\" to state",
	   r.opened, r.races, text("state"));
	/* ...something else woke it: asked again, and asleep */
	g_open_at = 0;
	CK(ask(&r) && r.races == 1 && g_looks == 2, "a wakeup that was not the lid: %d looks, races %d", g_looks, r.races);
	g_wake_at_look = false;
	/* ...later, while the kernel was on its way: EBUSY */
	put_text("state", "");
	g_busy = 1;
	g_open_at = 2;
	CK(!ask(&r) && r.opened && !text("state")[0], "EBUSY, the lid open: \"%s\" to state", text("state"));
	g_busy = 2;
	g_open_at = 0;
	CK(ask(&r) && r.races == 2 && g_looks == 3, "EBUSY twice: %d looks, races %d", g_looks, r.races);
	g_busy = 1000;
	CK(!ask(&r) && !r.opened && r.err == EBUSY && r.races == LID_RACES, "EBUSY for good: errno %d after %d", r.err, r.races);
	g_busy = 0;

	/* The clock set for this sleep goes off on the way down, twice: set again
	 * each time, so the sleep that takes has one ahead of it */
	put_text("state", "");
	g_arm_races = 2;
	CK(ask_clock(&r) && r.races == 2 && g_arms == 3, "the alarm on the way down: %d races, set %d times", r.races, g_arms);
	/* ...and the time is over by then: no sleep, and no refusal */
	put_text("state", "");
	g_due_at = 3;
	CK(!ask_clock(&r) && r.due && !r.slept && !r.err && !r.opened && !text("state")[0],
	   "its time over on the way down: due %d, \"%s\" to state", r.due, text("state"));
	g_arm_races = g_due_at = 0;
	/* POWER on the way down is answered there; as the sleep's end, after it */
	g_busy = 1;
	g_press_at = 2;
	CK(!ask_clock(&r) && r.power && !r.slept && r.races == 1, "POWER on the way down: power %d, slept %d", r.power, r.slept);
	g_press_at = 2;
	put_text("state", "");
	CK(ask_clock(&r) && r.power && r.slept, "POWER ends the sleep: power %d, slept %d", r.power, r.slept);
	g_press_at = 0;
	CK(ask_clock(&r) && !r.power, "no POWER, and said to be");
	g_busy = 0;

	/* A kernel with no such state */
	unlink(at("state"));
	mkdir(at("state"), 0755);
	CK(!ask(&r) && !r.slept && !r.opened && r.err == EISDIR && r.races == 0, "refused: errno %d, races %d", r.err, r.races);
	rmdir(at("state"));
	/* ...and one with no wakeup count: asleep all the same */
	unlink(at("wakeup_count"));
	put_text("state", "");
	CK(ask(&r) && !strcmp(text("state"), "mem"), "no wakeup_count: no sleep");

	check_holder();

	/* The clock: found by its name, past one that cannot wake it */
	mkdir(at("rtc0"), 0755);
	put_text("rtc0/name", "rtc-pcf8563 2-0051\n");
	mkdir(at("rtc1"), 0755);
	put_text("rtc1/name", "sun6i-rtc 7000000.rtc\n");
	put_text("rtc1/wakealarm", "");
	CK(lid_alarm_find(g_dir, "sun6i-rtc", found, sizeof found) && !strcmp(found, at("rtc1")), "the clock found: \"%s\"", found);
	CK(lid_alarm(found, 1800) && !strcmp(text("rtc1/wakealarm"), "+1800"), "the alarm: \"%s\"", text("rtc1/wakealarm"));
	/* ...for a time of the clock that counts a sleep: never early, and none
	 * for one gone by */
	{
		bool set = false;

		put_text("rtc1/wakealarm", "");
		CK(lid_alarm_until(found, lid_boot_ms() + 300000u, &set) && set && !strcmp(text("rtc1/wakealarm"), "+301"),
		   "300 s on: \"%s\"", text("rtc1/wakealarm"));
		put_text("rtc1/wakealarm", "");
		CK(!lid_alarm_until(found, lid_boot_ms() - 1000u, &set) && !set && !text("rtc1/wakealarm")[0],
		   "a time gone by: \"%s\"", text("rtc1/wakealarm"));
		CK(lid_alarm_until(at("rtc0"), lid_boot_ms() + 9000u, &set) && !set, "a clock with no alarm: said to be set");
	}
	put_text("rtc1/wakealarm", "");
	CK(lid_alarm(found, 0) && !strcmp(text("rtc1/wakealarm"), "0"), "the alarm taken back: \"%s\"", text("rtc1/wakealarm"));
	CK(!lid_alarm(at("rtc0"), 1800), "a clock with no alarm: taken as set");
	CK(!lid_alarm_find(g_dir, "rk808-rtc", found, sizeof found) && !found[0], "a clock that is not there: \"%s\"", found);

	/* POWER's own interrupt, counted */
	put_text("interrupts", "           CPU0       CPU1       CPU2       CPU3\n"
	                       " 57:          3          0          1          0  axp20x_irq_chip  38 Edge      axp20x-pek-dbf\n"
	                       " 58:          9          0          0          0  axp20x_irq_chip  37 Edge      axp20x-pek-dbr\n"
	                       "IPI0:       120        130        140        150       Rescheduling interrupts\n");
	CK(lid_irqs(at("interrupts"), "axp20x-pek-dbf") == 4, "POWER's presses: %ld", lid_irqs(at("interrupts"), "axp20x-pek-dbf"));
	CK(lid_irqs(at("interrupts"), "axp20x-pek-dbr") == 9, "its releases: %ld", lid_irqs(at("interrupts"), "axp20x-pek-dbr"));
	CK(lid_irqs(at("interrupts"), "pek-dbf") == -1 && lid_irqs(at("none"), "axp20x-pek-dbf") == -1, "an interrupt that is not there counted");

	{
		static const char *const all[] = { "suspend_stats/success", "mem_sleep", "state", "rtc0/name", "rtc1/name",
		                                   "rtc1/wakealarm", "interrupts" };
		static const char *const dirs[] = { "suspend_stats", "rtc0", "rtc1" };
		size_t i;

		for (i = 0; i < sizeof all / sizeof all[0]; i++) unlink(at(all[i]));
		for (i = 0; i < sizeof dirs / sizeof dirs[0]; i++) rmdir(at(dirs[i]));
		CK(rmdir(g_dir) == 0, "%s left behind", g_dir);
	}
}

int main(void)
{
	printf("lid-check:\n");
	check_frames();
	check_wrong();
	check_sleep();
	check_kernel();
	/* The numbers agree with each other: a look before the hours are over, and
	 * a level the launcher's own rule has not turned it off at already */
	CK(LID_OFF_UNSAVED_S >= 300 && LID_LOW_PCT > 2 && LID_SHORT_MS < LID_LOOK_S * 1000u, "the times");
	if (failures) printf("lid-check: %d of %d failed\n", failures, checks);
	else printf("lid-check: ok (%d checks)\n", checks);
	return failures != 0;
}
