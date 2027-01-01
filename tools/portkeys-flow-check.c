/* SPDX-License-Identifier: GPL-3.0-only */
/* The real reader and loop, extracted at build time, not a model of them.
 * Only OS calls, the clock, and hardware/bar output are replaced. On Linux
 * this uses the real evdev ABI; the host fallback lets make check run on macOS.
 * Each regression observes levels, holds, repeat deadlines or bounded work. */
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "battempty.h"
#include "btvol.h"
#include "device/pixel2_levels.h"
#include "device/profile.h"
#include "eqdsp.h"
#include "idle.h"
#include "osdbar.h"
#include "pkcopy.h"
#include "pkdrew.h"
#include "pkusb.h"
#include "pkhot.h"
#include "pkkeys.h"
#include "pkrumble.h"
#include "pkline.h"
#include "portmenu.h"
#include "portpad.h"
#include "portstates.h"
#include "portwhy.h"
#include "powerhold.h"
#include "status.h"
#include "zyrun.h"
#include "thermal.h"
#include "throttle.h"
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#else
#define EV_SYN 0
#define EV_KEY 1
#define EV_ABS 3
#define EV_SW 5
#define SYN_REPORT 0
#define SYN_DROPPED 3
#define SW_HEADPHONE_INSERT 2
#define KEY_VOLUMEUP PK_KEY_VOLUMEUP
#define KEY_POWER 116
#define KEY_VOLUMEDOWN PK_KEY_VOLUMEDOWN
#define BTN_TRIGGER_HAPPY1 PK_BTN_MENU
#define KEY_MAX 0x2ff
#define EVIOCGKEY(n) (n)
#define EVIOCSCLOCKID 0x706b
#define EVIOCGRAB 0x4590
struct input_event { struct timeval time; uint16_t type, code; int32_t value; };
#endif
#ifndef input_event_sec
#define input_event_sec time.tv_sec
#define input_event_usec time.tv_usec
#endif
#define BITS_PER_LONG (sizeof(long) * 8)
#define NLONGS(n) (((n) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#define HAS(bits,b) ((bits[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1)
static int jack = -1;
static bool pkdev_unknown_headphone_gain;
/* The handheld's MENU and battery's empty voltage (portkeys.c's, from its
 * profile): the Pixel 2's */
static int menu_code = PK_BTN_MENU, batt_empty_mv = PX2_BATT_EMPTY_MV;
static struct { int fd, pidfd; uint32_t crtc; } G = { -1, -1, 0 };
static int64_t wall_us, mono_ms, clocks[8], times[8];
static int calls, limit, steps, repeats, reads[3], queries, closes, waits[8];
static int ready, fail_read, fail_key_query, fail_clock_reset, fail_clock_read;
static int eof_device, short_device, interrupts, noisy, inject_menu;
static bool menu_down[2], sel_down[2];
static pk_levels levels;
static pk_kind first_kind;
static struct input_event queued[3][4096];
static int qlen[3], qpos[3];
/* The power key's device is id 2 (fd 12); what portkeys signals, and to whom */
static int kills, kill_sig;
static pid_t kill_pid, parent_pid;
static int checks, failures;
static void ck(bool ok, const char *name)
{
	checks++;
	if (!ok) { failures++; fprintf(stderr, "FAIL: %s\n", name); }
}
static void put(int id, int64_t us, int type, int code, int value)
{
	assert(qlen[id] < 4096);
	struct input_event *e = &queued[id][qlen[id]++];
	memset(e, 0, sizeof *e);
	e->input_event_sec = us / 1000000;
	e->input_event_usec = us % 1000000;
	e->type = (uint16_t)type;
	e->code = (uint16_t)code;
	e->value = value;
}
/* One event that reaches its device only from the pass after poll `call`
 * (put_at), as a key let go a while after the press is read at a later pass */
static struct { int call, id, code, value; int64_t us; bool on; } later[4];
static void put_at(int call, int id, int64_t us, int code, int value)
{
	for (int i = 0; i < 4; i++)
		if (!later[i].on) {
			later[i] = (typeof(later[i])){ call, id, code, value, us, true };
			return;
		}
	assert(0);
}
static long now_ms(void) { return (long)mono_ms; }
static int bar_tick(void) { return -1; }
/* Night Mode's hour (night_tick): no clock here, so never due */
static void night_tick(void) {}
static int night_wait(void) { return -1; }
/* The bar's POWER kind while a hold fills it (pw_bar): how often, the last
 * level, and how often it was let go to fade at once; and its MENU kind
 * over SELECT's hold as the MENU Button (sel_bar) the same */
static int bar_shows, bar_level, bar_fades, sel_shows, sel_level, sel_fades, sel_dones;
/* ...and a hold done, the check and the motor's tap (bar_hold_done), as the
 * real bar_show gives it, by the one rule (osdbar_hold_tap): SELECT's as
 * MENU counted in sel_dones; POWER's in pw_dones, with the USR1s sent
 * before its first (a tap must go out before the port is ended) */
static int bar_tapped, pw_dones, pw_tap_kills = -1;
static void bar_hold_done(int kind)
{
	if (kind == OSDBAR_POWER) {
		if (!pw_dones++) pw_tap_kills = kills;
	} else {
		sel_dones++;
	}
}
static void bar_show(int kind, int level, int max)
{
	if (osdbar_hold_tap(kind, level, max, &bar_tapped)) bar_hold_done(kind);
	if (kind == OSDBAR_POWER) { bar_shows++; bar_level = level; }
	if (kind == OSDBAR_MENU) { sel_shows++; sel_level = level; }
}
static void bar_fade(void) { bar_fades++; }
static void bar_fade_kind(int kind) { if (kind == OSDBAR_MENU) sel_fades++; else bar_fade(); }
static void release(bool unused) { (void)unused; }
/* The overlay's layer closed as portkeys ends (overlay_end, outside the
 * extracted code): how often, at each way out of the loop */
static int overlay_ends;
static void overlay_end(void) { overlay_ends++; }
/* A plug in or out (plug_changed, outside the extracted code: the output's
 * window and the volume boost), and the boost's clock after each pass's
 * steps (boost_clock): how often each was asked for */
static int plugs, boost_clocks;
static void plug_changed(void) { plugs++; }
static int tune_unread;   /* the tuning told of the jack while it has no answer (tune_jack) */
static void tune_jack(void) { tune_unread += jack < 0; }
/* No TV plays the sound here (tools/speakerquiet-check.c has the rule) */
static int tv_quiet_wait(void) { return -1; }
static void tv_quiet_tick(void) {}
static void level_back(void) {}
/* And no share runs (tools/shareidle-check.c has the rule) */
static int screenshare_alone_wait(void) { return -1; }
static void screenshare_alone_tick(long now) { (void)now; }
static int screenshare_hold_tick(long now) { (void)now; return -1; }
static int share_stops;
static void sharesign_stop(void) { share_stops++; }
static void boost_clock(const pkkeys *k) { (void)k; boost_clocks++; }
static int mock_close(int fd) { (void)fd; closes++; return 0; }
static void press(const pk_step *s)
{
	char line[96];
	if (!steps) first_kind = s->kind;
	steps++;
	repeats += s->held;
	pk_apply(NULL, &levels, s, line, sizeof line);
}
/* The battery's readings, one per call, the last one repeated: the level,
 * and the voltage (3800 mV, a battery far from empty, unless a test says),
 * on the charger throughout (batt_charging) or at the readings whose bit
 * batt_chg_bits has */
static int batt_seq[8], batt_mv_seq[8], batt_len, batt_i;
static unsigned batt_chg_bits;
static bool batt_charging;
static bool batt_now(int *pct, bool *charging, int *mv)
{
	int i = batt_i < batt_len ? batt_i : batt_len - 1;

	if (!batt_len) return false;
	*pct = batt_seq[i];
	*mv = batt_mv_seq[i] ? batt_mv_seq[i] : 3800;
	batt_i++;
	*charging = batt_charging || ((batt_chg_bits >> i) & 1);
	return true;
}
/* "Battery almost empty" (batt_save_show, batt_save_drop, outside the
 * extracted code: the notice due up over the program, and one not up yet let
 * go of on the charger): how often each, the level it was said at, the
 * reading it was said at, and whether a USR1 had gone before it */
static int save_shows, save_pct, save_at, save_drops;
static bool save_after_kill;
static void batt_save_show(int pct)
{
	save_shows++;
	save_pct = pct;
	save_at = batt_i;
	save_after_kill = save_after_kill || kills > 0;
}
static void batt_save_drop(void) { save_drops++; }
/* The in-game menu (menu_show, outside the extracted code): how often it was
 * asked for, what it answers, and the power key's file read after it */
static int menu_shows, menu_answer;
/* What the menu is told and finds: when its MENU was let go, and what is still
 * in the joypad's queue, which it reads on in (pads_give; the files themselves
 * are tools/padgift-check.c's) */
static int64_t menu_up_us, menu_since, menu_told;
static int menu_finds, menu_pad;
static char buzz_node[300];
static int menu_show(void)
{
	menu_shows++;
	menu_told = menu_up_us;
	menu_finds = qlen[menu_pad] - qpos[menu_pad];
	return menu_answer;
}
/* Over your PICO-8 (outside the extracted code): SELECT's hotkeys, judged
 * by the real tools/pkhot.c as the reader reads the joypad, and what they
 * ask for, here only counted; and Auto Off's clock, the real src/idle.c */
static pkhot HOT;
static unsigned hot_pending, hot_done;
static int hot_dos;
static int hot_do(unsigned acts) { hot_dos++; hot_done |= acts; return 0; }
static idle_clock idle_c;
static bool idle_input, idle_charging, idle_fired;
/* The pill of a recording of the screen (outside the extracted code): up as long as one is made */
static struct { bool on; } P;
/* MENU's chords over a port (outside the extracted code): the screenshot,
 * here only counted, and the lock, the launcher's over the port stopped
 * (lock_show: menu_show_as with PORT_MENU_LOCK_ARG, whose stop and go is
 * menu_show_fb's, below): how often, and what it answers, 1 when the
 * launcher locked over the port */
static int shots_taken, lock_shows, lock_answer;
static void shot_pressed(void) { shots_taken++; }
/* The recording (rec_tick, outside the extracted code): asked at every pass,
 * with the clock the buttons are on, and told as the handheld turns off */
static int rec_wait = -1, rec_ticks, rec_offs;
static int64_t rec_keys_ms;
static int rec_tick(long now, int64_t keys_ms) { (void)now; rec_ticks++; rec_keys_ms = keys_ms; return -1; }
static void rec_off(void) { rec_offs++; }
static int lock_show(void) { lock_shows++; return lock_answer; }
/* The pad PICO-8 reads while portkeys holds the joypad (vpad_*, outside the
 * extracted code): the joypad's events handed to it, in order, and the
 * loop's asks */
static bool vpad_held, vpad_home;
static int vpad_wait = -1, vpad_polls, vpad_resyncs, vpad_gone, vpad_events;
static uint16_t vpad_codes[16];
static void vpad_event(uint16_t code, int32_t value, int64_t ms)
{
	(void)value; (void)ms;
	if (vpad_events < 16) vpad_codes[vpad_events] = code;
	vpad_events++;
}
static int vpad_poll(long now, int64_t chord_ms, int pad, clockid_t clk)
{
	(void)now; (void)chord_ms; (void)pad; (void)clk;
	vpad_polls++;
	return -1;
}
static void vpad_resync(void) { vpad_resyncs++; }
static void vpad_pad_gone(void) { vpad_gone++; }
/* ...and the joypad's axes, the left stick's (Left Stick as D-pad) */
static int vpad_axes, vpad_axis_code, vpad_axis_value;
static void vpad_axis(uint16_t code, int32_t value)
{
	vpad_axes++;
	vpad_axis_code = code;
	vpad_axis_value = value;
}
/* The port's pad, portkeys's copy of the joypad (pc_*, outside the
 * extracted code): every event of the joypad handed to it, in order, its
 * types and codes; the loop's asks, resyncs and the joypad gone */
static int pc_wait = -1, pc_polls, pc_resyncs, pc_gone, pc_events, pc_ffs;
static uint16_t pc_types[16], pc_codes[16];
static void pc_event(uint16_t type, uint16_t code, int32_t value)
{
	(void)value;
	if (pc_events < 16) { pc_types[pc_events] = type; pc_codes[pc_events] = code; }
	pc_events++;
}
static void pc_resync(int pad, const unsigned long *down) { (void)pad; (void)down; pc_resyncs++; }
static void pc_pad_gone(void) { pc_gone++; }
static int pc_poll(long now, int pad) { (void)now; (void)pad; pc_polls++; return -1; }
static int pc_fd = -1;
static int pc_poll_fd(void) { return pc_fd; }
static void pc_ff(void) { pc_ffs++; }
/* What is plugged in (usb_*, src/device/outread.c, outside the extracted
 * code: tools/ownkeys-check.py runs that): asked once a pass, and an event of
 * the joypad it covers goes nowhere */
#define OUTDEV_FDS 9
static int usb_reads, usb_drains, usb_holds, usb_covers = -1;
static bool outdev_down(void) { return false; }
static void usb_resync(void) { }
static void usb_hold(void) { usb_holds++; }
/* The keys pressed in the launcher's menu, thrown away as it ends */
static void usb_drain(void) { usb_drains++; }
static pkusb USB;
static nfds_t outdev_fds(struct pollfd *p) { (void)p; return 0; }
static bool usb_own(const struct input_event *e) { return e->type != EV_KEY || e->code != usb_covers; }
static void usb_read(pk_key *keys, int *nk, bool *unreliable, int64_t us)
{
	(void)keys; (void)nk; (void)unreliable; (void)us;
	usb_reads++;
}
/* Developer SSH over the port (tools/pkssh.c, outside the extracted code):
 * nothing to look at. The TERM flag is set by the menu over a port still
 * starting's TERM case alone (menu_waiting_checks), and cleared after it. */
static volatile sig_atomic_t g_term;
static int pkssh_tick(long now) { (void)now; return -1; }
static void pkssh_stop(void) {}
static pid_t mock_getppid(void) { return parent_pid; }
/* What the menu's and the lock's stop and go did, in order, one step a
 * "|" (menu_show_fb, below): its signals and the steps around them */
static char trail[512];
static void note(const char *fmt, ...)
{
	size_t at = strlen(trail);
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(trail + at, sizeof trail - at, fmt, ap);
	va_end(ap);
	at = strlen(trail);
	snprintf(trail + at, sizeof trail - at, "|");
}
/* An app's send to another handheld (send_ended, which menu_show_fb calls
 * once the app goes on): the request whose pages are up, and the end's
 * place among the steps, with what it was given. The loop's part has no
 * pipe here. */
static unsigned send_n;
static int send_fd = -1;
static void send_tick(int revents) { (void)revents; }
static void send_ended(bool shown, int status)
{
	if (!send_n) return;
	note("send %u ended, %s, status %d", send_n, shown ? "a page" : "no page", status);
	send_n = 0;
}
/* An app's pause (app_pause, below): when its process was sent USR1 */
static int64_t app_asked_ms = -1;
static int mock_kill(pid_t pid, int sig)
{
	kills++; kill_pid = pid; kill_sig = sig;
	if (pid == 900 && sig == SIGUSR1) app_asked_ms = mono_ms;
	note("kill %d %s", (int)pid, sig == SIGSTOP ? "STOP" : sig == SIGCONT ? "CONT" : sig == SIGUSR1 ? "USR1" :
	     sig == SIGUSR2 ? "USR2" : sig == SIGKILL ? "KILL" : "?");
	return 0;
}
/* An app's motor (rumble_tick, below): the pipe is file 30. What is in it
 * (rum_q), what comes into it as a poll returns (rum_at, by the poll's
 * number), whether its writer has gone by then (rum_hup, a bit a poll), and
 * at which polls the loop asked it (rum_polled, the same). The motor, the
 * pipe's opening again and the player's level are stand-ins that count. */
#define RUM_FD 30
static unsigned char rum_q[256], rum_at[8][16];
static int rum_qlen, rum_at_len[8], rum_hup, rum_polled, rum_reads;
static int motor_runs, motor_stops, motor_pct, motor_len, rum_agains, rum_level, rum_levels;
static bool motor_fails;
static long motor_at, motor_stop_at;
static void rum_put(int at, int mark, int pct, int ms)
{
	unsigned char *to = at < 0 ? rum_q + rum_qlen : rum_at[at] + rum_at_len[at];

	to[0] = (unsigned char)mark; to[1] = (unsigned char)pct;
	to[2] = (unsigned char)(ms & 0xff); to[3] = (unsigned char)(ms >> 8);
	if (at < 0) rum_qlen += 4; else rum_at_len[at] += 4;
}
/* For an app's pause (app_pause): an app that writes without end (every
 * read is full of bytes that are no record), and one that says "the pause
 * is taken" so many ms after it was told */
static bool rum_flood;
static int rum_word_ms = -1;
static ssize_t rum_read(void *out, size_t count)
{
	size_t k;

	if (rum_flood) {
		rum_reads++;
		memset(out, 0xff, count);
		return (ssize_t)count;
	}
	if (rum_word_ms >= 0 && app_asked_ms >= 0 && mono_ms - app_asked_ms >= rum_word_ms) {
		rum_word_ms = -1;
		rum_q[rum_qlen++] = ZYRUN_PAUSED_MARK;
		rum_q[rum_qlen++] = 0; rum_q[rum_qlen++] = 0; rum_q[rum_qlen++] = 0;
	}
	k = (size_t)rum_qlen < count ? (size_t)rum_qlen : count;
	rum_reads++;
	if (!k) { errno = EAGAIN; return -1; }
	memcpy(out, rum_q, k);
	memmove(rum_q, rum_q + k, (size_t)rum_qlen - k);
	rum_qlen -= (int)k;
	return (ssize_t)k;
}
static bool motor_run(int pct, int ms)
{
	motor_runs++; motor_pct = pct; motor_len = ms; motor_at = (long)mono_ms;
	return !motor_fails;
}
static void motor_stop(void) { motor_stops++; motor_stop_at = (long)mono_ms; }
static int rumble_again(int was) { (void)was; rum_agains++; return RUM_FD; }
/* The same for an app's LEDs: its pipe's bytes (led_q), at which polls the
 * loop asked it (led_polled), and what was handed to the LED program */
#define LED_FD 31
static unsigned char led_q[64];
static int led_qlen, led_polled, led_says, led_agains;
static char led_line[16];
static void lights_say(const char *line) { led_says++; snprintf(led_line, sizeof led_line, "%s", line); }
static int lights_again(int was) { (void)was; led_agains++; return LED_FD; }
static ssize_t led_read(void *out, size_t count)
{
	size_t k = (size_t)led_qlen < count ? (size_t)led_qlen : count;

	if (!k) { errno = EAGAIN; return -1; }
	memcpy(out, led_q, k);
	led_qlen -= (int)k;
	return (ssize_t)k;
}
static int rumble_level(void) { rum_levels++; return rum_level; }
/* zyapp's word on the motor for the app that has the pipe, and how often it was read */
static bool rum_motor = true;
static int rum_motor_asks;
static bool rumble_motor_word(void) { rum_motor_asks++; return rum_motor; }
/* The devices past the three the rows press keys on, where a row fills the
 * loop's set with as many as it takes: open, with nothing said. One past the
 * last of them */
static int quiet_to;
static ssize_t mock_read(int fd, void *out, size_t count)
{
	int id = fd - 10;
	if (fd == RUM_FD) return rum_read(out, count);
	if (fd == LED_FD) return led_read(out, count);
	if (id >= 3 && id < quiet_to) { errno = EAGAIN; return -1; }
	assert(id >= 0 && id < 3);
	reads[id]++;
	if (id == fail_read) { errno = ENODEV; return -1; }
	if (id == eof_device) return 0;
	if (id == short_device) return 1;
	if (interrupts && reads[id] < 200) { errno = EINTR; return -1; }
	if (noisy && reads[id] < 200) {
		struct input_event *e = out;
		for (size_t i = 0; i < count / sizeof *e; i++) {
			memset(e + i, 0, sizeof *e);
			e[i].type = EV_KEY; e[i].code = 304; e[i].value = 2;
		}
		return (ssize_t)count;
	}
	if (inject_menu && id == 1) {
		put(0, 1000001, EV_KEY, PK_BTN_MENU, 1);
		inject_menu = 0;
	}
	for (int i = 0; i < 4; i++)
		if (later[i].on && calls >= later[i].call && later[i].id == id) {
			put(id, later[i].us, EV_KEY, later[i].code, later[i].value);
			later[i].on = false;
		}
	int size = qlen[id] - qpos[id], max = (int)(count / sizeof(struct input_event));
	if (!size) { errno = EAGAIN; return -1; }
	if (size > max) size = max;
	memcpy(out, queued[id] + qpos[id], (size_t)size * sizeof(struct input_event));
	qpos[id] += size;
	return (ssize_t)((size_t)size * sizeof(struct input_event));
}
static int mock_ioctl(int fd, unsigned long request, void *data)
{
	int id = fd - 10;
	if (request == EVIOCGRAB) { assert(!data); return 0; }   /* pads_free */
	assert(id >= 0 && id < 2);
	if (request == EVIOCSCLOCKID) {
		assert(*(int *)data == CLOCK_REALTIME);
		if (id == fail_clock_reset) { errno = EINVAL; return -1; }
		return 0;
	}
	assert(request == EVIOCGKEY(NLONGS(KEY_MAX + 1) * sizeof(unsigned long)));
	queries++;
	if (id == fail_key_query) { errno = ENODEV; return -1; }
	unsigned long *bits = data;
	memset(bits, 0, NLONGS(KEY_MAX + 1) * sizeof *bits);
	if (menu_down[id]) bits[PK_BTN_MENU / BITS_PER_LONG] |= 1UL << (PK_BTN_MENU % BITS_PER_LONG);
	if (sel_down[id]) bits[PKHOT_BTN_SELECT / BITS_PER_LONG] |= 1UL << (PKHOT_BTN_SELECT % BITS_PER_LONG);
	/* EVIOCGKEY removes queued EV_KEY events represented by the snapshot. */
	int end = qpos[id];
	for (int i = end; i < qlen[id]; i++)
		if (queued[id][i].type != EV_KEY) queued[id][end++] = queued[id][i];
	qlen[id] = end;
	return 0;
}
static int mock_clock_gettime(clockid_t id, struct timespec *t)
{
	(void)id;
	if (fail_clock_read) { errno = EINVAL; return -1; }
	t->tv_sec = wall_us / 1000000;
	t->tv_nsec = (wall_us % 1000000) * 1000;
	return 0;
}
/* The low-battery disc's readings (lowbat_reading) and On-Screen Stats'
 * vertical blanks (over_poll_fd, over_vblank), outside the extracted code:
 * every reading the loop passed on, and whether the blanks' file was polled
 * and read when it was ready */
static int lowbat_calls, lowbat_pct;
static bool lowbat_charging;
static void lowbat_reading(int pct, bool charging)
{
	lowbat_calls++;
	lowbat_pct = pct;
	lowbat_charging = charging;
}
static int vbl_fd = -1, vbl_reads;
static int over_poll_fd(void) { return vbl_fd; }
static void over_vblank(void) { vbl_reads++; }
static int mock_poll(struct pollfd *, nfds_t, int);
/* ---- the program stopped and going on around the launcher ---------------
 *
 * The real menu_show_fb (portkeys-menu-fb.inc), the in-game menu's and
 * MENU's lock's stop and go on a framebuffer panel, as menu_show_as's is on a
 * DRM one: the port's group stopped, its frame kept, MP4's follower held,
 * the launcher started with what it is for, its answer read; then the frame
 * put back, what was pressed for it emptied out of the port's queues, and
 * the group going on, in that order; POWER's answer one USR1 to launch.sh
 * after it. The display, the processes and the launcher are stand-ins that
 * write to `trail`. */
typedef struct { unsigned w, h, pages, bpp; bool kept; } pkfb;
static const char *pkdev_menu_fb = "/dev/fb0";
static pid_t holder;            /* the port's process on the GPU, 0 still starting */
static int launcher_status;     /* the launcher's wait status */
static pid_t gpu_holder(void) { return holder; }
static pid_t port_group(void) { return 900; }
static bool split_fixture;
static int split_display = -1;
static bool separate_kms(void) { return split_fixture; }
static int waiting_display_node(void) { return split_display; }
static pid_t mock_getpgid(pid_t p) { return p > 0 ? 900 : -1; }
static pid_t mock_getpgrp(void) { return 4300; }
static bool pkfb_open(pkfb *f, const char *path)
{
	(void)path;
	*f = (pkfb){ 640, 480, 2, 32, false };
	return true;
}
static bool pkfb_keep(pkfb *f) { f->kept = true; note("frame kept"); return true; }
static bool pkfb_still(pkfb *f, const char *path) { (void)f; note("still %s", path); return true; }
static bool pkfb_put_back(pkfb *f) { (void)f; note("frame back"); return true; }
static void pkfb_close(pkfb *f) { (void)f; }
static bool group_stopped(int pg) { return pg == 900; }
static long mem_available_mb(void) { return 800; }
static void follow_hold(bool hold) { note(hold ? "follower held" : "follower on"); }
/* `no_launcher`: the launcher for the menu cannot be started (no process
 * left to start it in), as menu_spawn then says: -1 */
static bool no_launcher;
static pid_t menu_spawn(pid_t pg, const char *arg)
{
	(void)pg;
	if (no_launcher) {
		note("no launcher");
		return -1;
	}
	note("launcher %s", arg ? arg : "menu");
	return 777;
}
static pid_t mock_waitpid(pid_t p, int *status, int o) { (void)o; *status = launcher_status; return p; }
static void port_input_flush(int pg) { note("queues emptied %d", pg); }
static void over_load(void) {}
static int nights;                     /* Night Mode read again: the menu can change it */
static void night_again(void) { nights++; }
/* A port with save states (src/portstates.h, check-portstates): sent on once
 * its group goes on, and the reason when the state could not */
static const char *load_lost = "";
static void port_goes_on(char *lost, size_t n) { note("sent on"); snprintf(lost, n, "%s", load_lost); }
static void menu_why(const char *code) { note("why %s", code); }
static const char *no_save = "";       /* why it cannot be saved as it ends */
static bool port_autosave(char *why, size_t n)
{
	note("saved as it ends");
	snprintf(why, n, "%s", no_save);
	return !no_save[0];
}
/* The word for the next start (tools/portkeys-back-check.c has the real one) */
static int  marks;
static void off_mark(void) { marks++; }
static void menu_went(int how, char *lost, size_t n)
{
	lost[0] = '\0';
	if (how != PORT_MENU_QUIT && how != PORT_MENU_POWER) port_goes_on(lost, n);
}
static struct { ps_call call; } FS = { .call = { .fd = -1 } };
static int states_tick(void) { return -1; }
static bool keys_again;
static const char *menu_elf = "zyperos";
static int  asked_ends;                 /* the question before such an end, shown */
static int menu_show_as(const char *extra) { asked_ends++; note("asked %s", extra); return 1; }
static void keys_load(void) {}
static int mock_unlink(const char *p) { (void)p; return 0; }
static int kbd = -1;
/* The headset a port plays on, its volume set as portkeys sets it */
static bool muted, bt_muted;
static char bt_to[32];
static int bt_level = -1, bt_sets;
static bool pkdev_muted(void) { return muted; }
static pk_boost BO;
static sqlite3 *db;
bool btvol_set(const char *sink, int level, bool mute)
{
	bt_muted = mute;
	snprintf(bt_to, sizeof bt_to, "%s", sink);
	bt_level = level;
	bt_sets++;
	return true;
}
#define L levels
#include "portkeys-headset.inc"
#undef L
/* The level written on the codec (apply_volume, outside the extracted code),
 * the headset's with it: how often */
static int applies;
static void apply_volume(void) { applies++; headset_volume(); }
static void headset_checks(void)
{
	pk_levels was = levels;

	levels.vol = PK_VOL_MAX;
	headset_volume();
	ck(bt_sets == 0, "no headset: only the codec's volume is set");
	headset = "bt_C0_86_B3_A7_48_7F";
	headset_volume();
	ck(bt_level == 63 && !strcmp(bt_to, headset), "a port on a headset stops at half range");
	BO.headset = true;
	boost_init(&BO.bar[PK_VOLUME], PK_VOL_MAX, PK_VOL_MAX, BOOST_VOL_CELLS, 0);
	boost_volume_route(&BO.bar[PK_VOLUME], true, BOOST_VOL_CELLS);
	boost_open_at(&BO.bar[PK_VOLUME], 1);
	headset_volume();
	ck(bt_level == 66, "first red step moves a direct port three positions");
	boost_open_at(&BO.bar[PK_VOLUME], BOOST_BT_STEPS);
	headset_volume();
	ck(bt_level == 127 && pk_boost_gain(&BO) == 0, "the last red cell reaches full volume without software gain");
	boost_shut(&BO.bar[PK_VOLUME]);
	levels.vol = 10;
	headset_volume();
	ck(bt_level == 32, "the ordinary middle, as the launcher sends it");
	muted = true;
	headset_volume();
	ck(bt_muted && bt_level == 32, "FN mute uses the playback switch and keeps the level");
	muted = false;
	headset_volume();
	ck(!bt_muted && bt_level == 32, "a port releases a headset muted by the launcher");
	levels.vol = -1;
	bt_sets = 0;
	headset_volume();
	ck(bt_sets == 1 && bt_level == 32, "a volume never saved starts from the ordinary midpoint");
	BO = (pk_boost){ 0 };
	headset = NULL;
	levels = was;
}
/* The port's pad: made and told to launch.sh's FIFO, or the joypad let go of */
#ifndef EVIOCGRAB               /* Linux's alone; the double only tells it from others */
#define EVIOCGRAB 0x40044590ul
#endif
static pkcopy PC = { .fd = -1, .ff = -1 };
static bool pc_held, pc_sticks;
static char pc_hide[640];
static int pc_pad = -1, pad_grabs, pad_closed;
static int pad_ioctl(int fd, unsigned long request, long on)
{
	(void)fd;
	if (request == EVIOCGRAB) pad_grabs = on ? 1 : 0;
	return 0;
}
static bool pad_open(pkcopy *c, int real, const char *path, const char *uinput, bool sticks)
{
	(void)c; (void)real; (void)path; (void)uinput; (void)sticks;
	return true;
}
static bool pad_line(char *out, size_t n, const char *re, const char *ce, const char *rj, const char *cj)
{
	(void)rj; (void)cj;
	snprintf(out, n, "%s=%s", re, ce);
	return true;
}
static bool pad_hotkeys(const char *tag) { (void)tag; return false; }
#define ioctl(fd, request, on) pad_ioctl(fd, request, on)
/* The joypad's motor and its share are check-pkmotor's */
#define pkcopy_open(c, real, path, uinput, ff, line, pct, sticks) pad_open(c, real, path, uinput, sticks)
#define pkcopy_close(c) ((void)(c), pad_closed++)
#define pkcopy_js_of(event, js, n) ((void)(event), (js)[0] = '\0')
#define pkcopy_line pad_line
#define pad_holds_init() ((void)0)
#define port_hotkeys pad_hotkeys
#define menu_tag ((const char *)NULL)
#include "portkeys-pad.inc"
#undef menu_tag
#undef port_hotkeys
#undef pad_holds_init
#undef pkcopy_line
#undef pkcopy_js_of
#undef pkcopy_close
#undef pkcopy_open
#undef ioctl
static void pad_checks(void)
{
	char dir[] = "/tmp/portkeys-pad.XXXXXX", fifo[64], got[128] = "";
	int fd = -1;

	ck(mkdtemp(dir) != NULL, "a folder for launch.sh's FIFO");
	snprintf(fifo, sizeof fifo, "%s/pad", dir);
	snprintf(PC.node, sizeof PC.node, "/dev/input/event9");
	ck(mkfifo(fifo, 0600) == 0 && (fd = open(fifo, O_RDWR | O_NONBLOCK)) >= 0, "launch.sh waits at it");
	strcpy(pc_hide, " -/dev/input/event7");
	pc_start(fifo, 5, "/dev/input/event3");
	ck(read(fd, got, sizeof got - 1) > 0 && !strcmp(got, "/dev/input/event3=/dev/input/event9 -/dev/input/event7\n"),
	   "launch.sh is told of the copy, and of a USB pad's node to hide");
	pc_hide[0] = '\0';
	ck(pc_held && pc_pad == 5 && pad_grabs == 1 && !pad_closed, "and the joypad is held");
	/* It waits 3 s, closes it and starts the port on the joypad */
	pc_held = false; pc_pad = -1; pad_grabs = 0;
	close(fd);
	pc_start(fifo, 5, "/dev/input/event3");
	ck(!pc_held && pc_pad == -1 && pad_grabs == 0 && pad_closed == 1,
	   "launch.sh waits no more: the joypad is let go of, for the port to read");
	unlink(fifo);
	pc_start(fifo, 5, "/dev/input/event3");
	ck(!pc_held && pad_grabs == 0 && pad_closed == 2, "nor is it held with the FIFO gone");
	rmdir(dir);
}
static void menu_fb_checks(void);
static void menu_waiting_checks(void);

/* --app (the app's pause below has the switch itself): Auto Off counts over
 * an app too, and an app that asks to be kept awake holds it (awake_look).
 * The file its library moves the time of, as each look finds it: there or
 * not, and its time; and how many looks there were. */
static bool app_mode;
static bool awake_there;
static long awake_time, awake_step, awake_until = -1;
static int awake_looks;
static char awake_path[96];
/* An app that wants the network (net_wanted): its file's mode, 0 for none */
static mode_t net_mode;
static char net_path[96];
static int mock_lstat(const char *path, struct stat *st)
{
	if (strstr(path, ZYRUN_NET_WANTED)) {
		snprintf(net_path, sizeof net_path, "%s", path);
		if (!net_mode) { errno = ENOENT; return -1; }
		memset(st, 0, sizeof *st);
		st->st_mode = net_mode;
		return 0;
	}
	snprintf(awake_path, sizeof awake_path, "%s", path);
	awake_looks++;
	if (!awake_there) { errno = ENOENT; return -1; }
	/* Said again at each look, until awake_until, as an app that shows
	 * frames says it */
	if (awake_until < 0 || (long)mono_ms < awake_until) awake_time += awake_step;
	memset(st, 0, sizeof *st);
	st->st_mode = S_IFREG | 0644;
	st->st_mtime = (time_t)awake_time;
	return 0;
}
#define lstat mock_lstat
#define read mock_read
#define close mock_close
#define ioctl mock_ioctl
#define clock_gettime mock_clock_gettime
#define poll mock_poll
#define getppid mock_getppid
#define kill mock_kill
static bool pads_name(char *v, size_t len) __attribute__((unused));
static void pads_give(void) __attribute__((unused));
#include "portkeys-flow.inc"

/* ---- an app's pause, before the stop ---------------------------------------
 *
 * The real app_pause (portkeys-app-pause.inc), which the menu's and the
 * lock's stop call first: with --app, USR1 to the app's own process when it
 * catches it, then the wait for it to stop itself, APP_PAUSE_MS at most. The
 * process is a stand-in: whether it catches USR1, and how long after it is
 * asked it stops itself (never, for one that only saves). */
static bool app_hears;
static int app_stops_ms = -1, app_naps;
static bool proc_catches(int pid, int sig) { return pid == 900 && sig == SIGUSR1 && app_hears; }
static bool stopped(int pid)
{
	return pid == 900 && app_stops_ms >= 0 && app_asked_ms >= 0 && mono_ms - app_asked_ms >= app_stops_ms;
}
static int app_usleep(useconds_t us) { app_naps++; mono_ms += us / 1000; return 0; }
static void app_pause_checks(void);
/* A menu's end (menu_ended) takes over the viewers that the launcher counted
 * (pill_adopt, its own check in share-handoff-check.py): how often it did */
static int adopts;
static void pill_adopt(void) { adopts++; }
#define usleep app_usleep
#include "portkeys-app-pause.inc"
#undef usleep

#define pk_levels_load(...) ((void)0)
#define pk_boost_load(...) true
#define pkkbd_ctrl_r(k, nap) ((void)(k), note("CTRL-R"), true)
#define getpgid mock_getpgid
#define getpgrp mock_getpgrp
#define waitpid mock_waitpid
#define unlink mock_unlink
#include "portkeys-menu-fb.inc"

/* ---- the menu over a port still starting, and TERM ------------------------
 *
 * The real menu_waiting (portkeys-menu-waiting.inc): MENU, or MENU's lock,
 * while a port starts, over its loading screen on a DRM panel. Its DRM calls
 * and the launcher are stand-ins that write to `trail`, as menu_show_fb's.
 * TERM can land in the wait for the launcher: launch.sh ends this process
 * once the port has ended, and a port can end under the menu (zyhome's
 * MENU+START, or a kill from outside). */
struct drm_mode_crtc {
	uint64_t set_connectors_ptr;
	uint32_t count_connectors, crtc_id, fb_id, x, y, gamma_size, mode_valid;
};
#define DRM_IOCTL_DROP_MASTER  0x641eUL
#define DRM_IOCTL_SET_MASTER   0x641fUL
#define DRM_IOCTL_MODE_GETCRTC 0xc06864a1UL
#define DRM_IOCTL_MODE_SETCRTC 0xc06864a2UL
#define CARD "/dev/dri/card0"
#define DRM_FD 20
static int term_in_wait;        /* TERM lands in the first wait for the launcher */
static int menu_waits, menu_reaped;
static bool find_crtc(int fd) { assert(fd == DRM_FD); G.crtc = 31; return true; }
static bool still_save(uint32_t fb_id) { note("still %u", (unsigned)fb_id); return true; }
static uint32_t crtc_connector(void) { return 41; }
static int menu_open(const char *path, int flags, ...)
{
	(void)flags;
	return strcmp(path, CARD) ? 21 : DRM_FD;
}
static int menu_drm_ioctl(int fd, unsigned long request, void *data)
{
	assert(fd == DRM_FD);
	if (request == DRM_IOCTL_MODE_GETCRTC) {
		struct drm_mode_crtc *c = data;
		c->fb_id = 51;
		c->mode_valid = 1;
	} else if (request == DRM_IOCTL_MODE_SETCRTC) {
		note("loading screen back");
	}
	return 0;
}
/* The wait for the launcher: TERM in the first one when `term_in_wait`
 * (EINTR, the handler's flag set, as with no SA_RESTART); otherwise the
 * launcher's end, its status `launcher_status`. A look that does not wait
 * (WNOHANG) finds it still up. */
static pid_t menu_wait(pid_t p, int *status, int options)
{
	if (term_in_wait && !menu_waits++) {
		g_term = 1;
		note("TERM");
		errno = EINTR;
		return -1;
	}
	if (options & WNOHANG) {
		note("launcher still up");
		return 0;
	}
	*status = launcher_status;
	menu_reaped++;
	note("launcher ended");
	return p;
}
#define open menu_open
#undef ioctl
#define ioctl menu_drm_ioctl
#undef waitpid
#define waitpid menu_wait
#include "portkeys-menu-waiting.inc"
#undef open
#undef ioctl
#define ioctl mock_ioctl
#undef waitpid
#define waitpid mock_waitpid

static int poll_most;   /* the most places a wait asked for */
static int mock_poll(struct pollfd *f, nfds_t count, int timeout)
{
	if ((int)count > poll_most) poll_most = (int)count;
	assert(calls < 8);
	waits[calls] = timeout;
	if (calls++ >= limit) { n = 0; return -1; }
	wall_us = clocks[calls - 1]; mono_ms = times[calls - 1];
	for (nfds_t i = 0; i < count; i++) f[i].revents = (ready & (1 << i)) ? POLLIN : 0;
	/* What reaches the app's pipe by now, and the pipe where it is asked */
	memcpy(rum_q + rum_qlen, rum_at[calls - 1], (size_t)rum_at_len[calls - 1]);
	rum_qlen += rum_at_len[calls - 1];
	rum_at_len[calls - 1] = 0;
	for (nfds_t i = 0; i < count; i++)
		if (f[i].fd == RUM_FD) {
			rum_polled |= 1 << (calls - 1);
			f[i].revents = (short)((rum_qlen ? POLLIN : 0) | ((rum_hup >> (calls - 1)) & 1 ? POLLHUP : 0));
		} else if (f[i].fd == LED_FD) {
			led_polled |= 1 << (calls - 1);
			f[i].revents = (short)(led_qlen ? POLLIN : 0);
		}
	return ready != 0;
}
static void reset(void)
{
	pkkeys_init(&K); n = 2; calls = steps = repeats = queries = closes = 0;
	limit = 1; ready = 3; levels = (pk_levels){4, 7};
	fail_read = fail_key_query = fail_clock_reset = eof_device = short_device = -1;
	fail_clock_read = interrupts = noisy = inject_menu = 0;
	memset(qlen, 0, sizeof qlen); memset(qpos, 0, sizeof qpos);
	memset(reads, 0, sizeof reads); memset(menu_down, 0, sizeof menu_down);
	memset(sel_down, 0, sizeof sel_down);
	pkhot_init(&HOT); hot_pending = hot_done = 0; hot_dos = 0;
	pkkeys_menu_keys(&K, IN_L1, IN_L2); shots_taken = lock_shows = 0; lock_answer = 1; trail[0] = '\0';
	vpad_held = vpad_home = false; vpad_wait = -1; vpad_polls = vpad_resyncs = vpad_gone = vpad_events = 0;
	vpad_axes = vpad_axis_code = vpad_axis_value = 0;
	pc_wait = -1; pc_polls = pc_resyncs = pc_gone = pc_events = pc_ffs = 0;
	usb_reads = usb_drains = usb_holds = 0; usb_covers = -1;
	memset(&USB, 0, sizeof USB);
	idle_c = (idle_clock){ 0 }; idle_input = idle_charging = idle_fired = false; P.on = false;
	memset(has_menu, 0, sizeof has_menu); memset(has_vol, 0, sizeof has_vol);
	memset(dropped, 0, sizeof dropped); memset(resync, 0, sizeof resync);
	lost_menu = lost_vol = false; ev_clock = CLOCK_MONOTONIC;
	powfd = -1; kills = kill_sig = 0; kill_pid = 0; parent_pid = 4242;
	app_mode = app_hears = false; app_stops_ms = -1; app_asked_ms = -1; app_naps = 0; no_launcher = false;
	awake_there = false; awake_time = 5000; awake_step = 0; awake_until = -1; awake_looks = 0; awake_next = 0;
	awake_seen = 0; awake_pg = 0; awake_path[0] = '\0';
	rumble_fd = -1; rumble_pct = -1; rumble_said = rumble_old = false; pk_rumble_init(&RUM, 1000);
	/* An app that was allowed the motor, unless a row says otherwise (portkeys reads zyapp's word for it) */
	motor_known = motor_ok = false; rum_motor = true; rum_motor_asks = 0; rum_flood = false; rum_word_ms = -1;
	lights_fd = -1; lights_next = 0; lights_said = false; pk_lights_init(&LED);
	led_qlen = led_polled = led_says = led_agains = 0; led_line[0] = 0;
	rum_qlen = rum_hup = rum_polled = rum_reads = 0; memset(rum_at_len, 0, sizeof rum_at_len);
	motor_runs = motor_stops = motor_pct = motor_len = rum_agains = rum_levels = 0; rum_level = 100;
	motor_fails = false; motor_at = motor_stop_at = -1;
	batt_next = 0; batt_run = (batt_empty){ 0 }; batt_said = BATT_FINE;
	batt_len = batt_i = 0; batt_charging = false; memset(batt_mv_seq, 0, sizeof batt_mv_seq);
	batt_chg_bits = 0; batt_save_said = false;
	save_shows = save_pct = save_at = save_drops = 0; save_after_kill = false;
	menu_shows = 0; menu_answer = 1;
	lowbat_calls = lowbat_pct = 0; lowbat_charging = false; vbl_fd = -1; vbl_reads = 0;
	powerhold_set_mode(false); PW = (powerhold){ 0 }; pw_shown = pw_lock = false;
	bar_shows = bar_level = bar_fades = 0;
	bar_tapped = pw_dones = 0; pw_tap_kills = -1;
	sel_shows = sel_level = sel_fades = sel_dones = 0; sel_shown = false;
	memset(later, 0, sizeof later);
	plugs = boost_clocks = 0;
	overlay_ends = 0;
	for (int i = 0; i < 8; i++) { clocks[i] = 1000100; times[i] = 1000; waits[i] = -99; }
	wall_us = clocks[0]; mono_ms = times[0];
	fds[0] = (struct pollfd){10, POLLIN, 0}; fds[1] = (struct pollfd){11, POLLIN, 0};
}
/* One stop and go: the port drawing (`draws`) or still starting, the
 * launcher started with `extra` (menu_show_fb's) and answering `status` */
static int fb_run(bool draws, const char *extra, int status)
{
	reset(); has_menu[0] = has_vol[1] = true;
	holder = draws ? 700 : 0;
	launcher_status = status;
	return menu_show_fb(extra);
}
static void menu_fb_checks(void)
{
	/* the frame written for the lock as for the menu (PORT_MENU_STILL),
	 * before the launcher starts: the lock is over it */
	const char *go_on = "kill -900 STOP|frame kept|still " PORT_MENU_STILL "|follower held|launcher --lock|"
	                    "follower on|frame back|queues emptied 900|kill -900 CONT|sent on|";
	const int ended = (int)(strlen(go_on) - strlen("sent on|"));
	char want[512];
	int r;

	/* MENU's lock: opened (Continue), the port goes on where it was */
	applies = nights = adopts = 0;
	r = fb_run(true, PORT_MENU_LOCK_ARG, PORT_MENU_CONTINUE << 8);
	ck(r == 1 && !strcmp(trail, go_on),
	   "the lock: the port stopped, the launcher's lock, then its frame back, its queues emptied, it goes on");
	if (strcmp(trail, go_on)) fprintf(stderr, "  trail: %s\n", trail);
	ck(applies == 1, "the level written once by this side after a launcher had the codec");
	ck(nights == 1, "Night Mode read again: Quick Settings in the menu may have changed it");
	ck(adopts == 1, "the viewers counted under the menu taken over once: no sound for them again");
	/* Auto Off or the battery while locked: POWER, the port going on first
	 * as after POWER in the menu, and launch.sh ending it */
	r = fb_run(true, PORT_MENU_LOCK_ARG, PORT_MENU_POWER << 8);
	snprintf(want, sizeof want, "%.*skill 4242 USR1|", ended, go_on);
	ck(r == 1 && !strcmp(trail, want), "Auto Off while locked: then one USR1 to launch.sh, as POWER over the menu");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	/* A launcher that crashed or could not start is Continue (src/portmenu.h) */
	r = fb_run(true, PORT_MENU_LOCK_ARG, SIGKILL);
	ck(r == 1 && !strcmp(trail, go_on), "a launcher killed while locked: the port goes on, nothing ended");
	/* Over a port still starting: the lock all the same, it needs no cart */
	r = fb_run(false, PORT_MENU_LOCK_ARG, PORT_MENU_CONTINUE << 8);
	ck(r == 1 && !strcmp(trail, go_on), "the lock over a port still starting: the same stop, lock and go on");
	/* ...where a hotkey's question has no cart to be about, and MENU alone
	 * is Keep Waiting's menu */
	r = fb_run(false, PORT_MENU_RESET_ARG, PORT_MENU_CONTINUE << 8);
	ck(r == 0 && !trail[0], "a hotkey's question over a port still starting: nothing stopped, no launcher");
	r = fb_run(false, NULL, PORT_MENU_CONTINUE << 8);
	ck(r == 1 && strstr(trail, "launcher " PORT_MENU_WAITING "|"), "MENU over a port still starting: Keep Waiting's menu");
	/* The in-game menu goes the same way, Quit one USR2 after the port
	 * goes on */
	r = fb_run(true, NULL, PORT_MENU_QUIT << 8);
	ck(r == 1 && strstr(trail, "launcher menu|") && strstr(trail, "kill -900 CONT|kill 4242 USR2|"),
	   "the in-game menu the same way: Quit, then one USR2 to launch.sh");
	ck(!strstr(trail, "send "), "with no send of an app's at work, no end of one is said");
	/* A loaded state the port could not go on from: said once, over the
	 * game before it, which has gone on */
	load_lost = "held";
	r = fb_run(true, NULL, PORT_MENU_CONTINUE << 8);
	load_lost = "";
	ck(r == 1 && strstr(trail, "kill -900 CONT|sent on|why held|"), "a load that was lost: the game goes on, and why is said");
	r = fb_run(true, NULL, PORT_MENU_QUIT << 8);
	ck(r == 1 && !strstr(trail, "sent on"), "Quit: a port saved as it ends is not sent on");
	/* The pages of an app's send (PORT_MENU_SEND_ARG): the same stop and
	 * go, and the end said to the keeper once the app goes on, with the
	 * launcher's status, BEFORE anything is asked of launch.sh: however
	 * the player left the pages, the request has its end */
	{
		static const char pages[] = "kill -900 STOP|frame kept|still " PORT_MENU_STILL "|follower held|launcher " PORT_MENU_SEND_ARG "|"
		                            "follower on|frame back|queues emptied 900|kill -900 CONT|";

		send_n = 7;
		r = fb_run(true, PORT_MENU_SEND_ARG, PORT_MENU_SEND_PART << 8);
		snprintf(want, sizeof want, "%ssend 7 ended, a page, status %d|sent on|", pages, PORT_MENU_SEND_PART << 8);
		ck(r == 1 && !strcmp(trail, want) && !send_n,
		   "an app's send: the app stopped, the launcher's pages, the app goes on, then the end to the keeper; nothing ended");
		if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
		send_n = 8;
		r = fb_run(true, PORT_MENU_SEND_ARG, PORT_MENU_QUIT << 8);
		snprintf(want, sizeof want, "%ssend 8 ended, a page, status %d|kill 4242 USR2|", pages, PORT_MENU_QUIT << 8);
		ck(r == 1 && !strcmp(trail, want) && !send_n,
		   "the player quits the app from a page: the end to the keeper first, then one USR2 to launch.sh");
		if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
		send_n = 9;
		r = fb_run(true, PORT_MENU_SEND_ARG, PORT_MENU_POWER << 8);
		snprintf(want, sizeof want, "%ssend 9 ended, a page, status %d|kill 4242 USR1|", pages, PORT_MENU_POWER << 8);
		ck(r == 1 && !strcmp(trail, want) && !send_n,
		   "POWER on a page: the end to the keeper first, then one USR1 to launch.sh");
		if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
		send_n = 10;
		r = fb_run(true, PORT_MENU_SEND_ARG, SIGKILL);
		snprintf(want, sizeof want, "%ssend 10 ended, a page, status %d|sent on|", pages, SIGKILL);
		ck(r == 1 && !strcmp(trail, want) && !send_n, "the launcher killed on a page: the app goes on, the end is said, nothing ended");
		send_n = 11;
		r = fb_run(false, PORT_MENU_SEND_ARG, PORT_MENU_SEND_SENT << 8);
		ck(r == 0 && !trail[0] && send_n == 11,
		   "a send over an app that draws nothing yet: nothing stopped, no launcher; its caller says the end (refused)");
		send_n = 0;
	}
}

/* An app under the menu and the lock (--app): one stop and go on a
 * framebuffer panel and one over an app still starting, the app catching
 * USR1 or not and stopping itself `stops_ms` after it (-1 never). How long
 * the pause took into *took. */
static bool next_no_launcher;   /* the next app_run's launcher cannot be started */
/* The app's pipe for the next app_run: there or not, what is in it before
 * the pause, the word so many ms after the app was told, a flood */
static bool next_pipe, next_word_before, next_flood;
static int next_word_ms = -1, pause_reads;
static int app_run(bool mode, bool hears, int stops_ms, const char *extra, int status, long *took)
{
	int64_t t0;
	int r;

	reset(); has_menu[0] = has_vol[1] = true;
	if (next_pipe) rumble_fd = RUM_FD;
	if (next_word_before) rum_put(-1, ZYRUN_PAUSED_MARK, 0, 0);
	rum_word_ms = next_word_ms;
	rum_flood = next_flood;
	next_pipe = next_word_before = next_flood = false;
	next_word_ms = -1;
	holder = 700;
	launcher_status = status;
	app_mode = mode; app_hears = hears; app_stops_ms = stops_ms;
	no_launcher = next_no_launcher;
	next_no_launcher = false;
	t0 = mono_ms;
	r = menu_show_fb(extra);
	*took = app_asked_ms < 0 ? 0 : (long)(mono_ms - t0);
	pause_reads = rum_reads;
	return r;
}
static void app_pause_checks(void)
{
	const char *port = "kill -900 STOP|frame kept|still " PORT_MENU_STILL "|follower held|launcher menu|"
	                   "follower on|frame back|queues emptied 900|kill -900 CONT|sent on|";
	const int ended = (int)(strlen(port) - strlen("sent on|"));   /* what an end is not sent on after */
	char want[512];
	long took;
	int r;

	/* A port, and an app that does not listen: exactly a port's stop */
	r = app_run(false, true, 10, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, port) && app_naps == 0,
	   "a port (no --app) is never sent USR1, even one that catches it: its stop as before");
	if (strcmp(trail, port)) fprintf(stderr, "  trail: %s\n", trail);
	r = app_run(true, false, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, port) && app_naps == 0,
	   "an app that catches no USR1 (its default would end it): none sent, stopped at once");
	if (strcmp(trail, port)) fprintf(stderr, "  trail: %s\n", trail);
	/* One that listens: USR1 to its own process, never its group, first */
	snprintf(want, sizeof want, "kill 900 USR1|%s", port);
	r = app_run(true, true, 10, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= 10 && took < 20,
	   "an app that listens: USR1 to its process before the stop, and the stop as soon as its process is stopped");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	r = app_run(true, true, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= APP_PAUSE_MS && took < APP_PAUSE_MS + 10,
	   "one that is not stopped before (an app in its box cannot stop itself): stopped after 100 ms, no later");
	if (took < APP_PAUSE_MS || took >= APP_PAUSE_MS + 10) fprintf(stderr, "  took %ld ms\n", took);
	r = app_run(true, true, 500, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= APP_PAUSE_MS && took < APP_PAUSE_MS + 10,
	   "one that would take half a second: the same 100 ms");
	/* The app's pipe to portkeys (tools/pkline.h): the app says that the
	 * pause is taken, and is stopped at once and not after the whole time */
	next_pipe = true; next_word_ms = 6;
	r = app_run(true, true, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= 6 && took < 6 + 6,
	   "an app that says \"the pause is taken\" 6 ms after it was told: stopped then, not after 100 ms");
	if (took < 6 || took >= 12) fprintf(stderr, "  took %ld ms\n", took);
	next_pipe = true; next_word_before = true;
	r = app_run(true, true, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= APP_PAUSE_MS && took < APP_PAUSE_MS + 10,
	   "the word written BEFORE the pause is emptied out first and is not this pause's: the whole 100 ms");
	if (took < APP_PAUSE_MS || took >= APP_PAUSE_MS + 10) fprintf(stderr, "  took %ld ms\n", took);
	next_pipe = true;
	r = app_run(true, true, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= APP_PAUSE_MS && took < APP_PAUSE_MS + 10,
	   "an app with the pipe that says nothing (an older library, a busy app): 100 ms, as before there was the word");
	next_pipe = true; next_flood = true;
	r = app_run(true, true, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= APP_PAUSE_MS && took < APP_PAUSE_MS + 10 &&
	   pause_reads <= PK_LINE_DRAIN_READS + APP_PAUSE_MS / 2 + 2,
	   "an app that writes without end, never a record: the emptying before the pause is bounded, and MENU opens "
	   "after 100 ms, no later");
	if (took < APP_PAUSE_MS || took >= APP_PAUSE_MS + 10) fprintf(stderr, "  took %ld ms, %d reads\n", took, pause_reads);
	next_pipe = true; next_word_ms = 6;
	r = app_run(true, true, 3, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want) && took >= 3 && took < 6,
	   "one that is stopped by somebody else before it says the word: the stop as soon as it is stopped");
	/* MENU's lock pauses it the same way, and Quit is still launch.sh's */
	snprintf(want, sizeof want, "kill 900 USR1|kill -900 STOP|frame kept|still " PORT_MENU_STILL
	         "|follower held|launcher --lock|follower on|frame back|queues emptied 900|kill -900 CONT|sent on|");
	r = app_run(true, true, 0, PORT_MENU_LOCK_ARG, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && !strcmp(trail, want), "MENU's lock over an app: the pause first, the same way");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	snprintf(want, sizeof want, "kill 900 USR1|%.*skill 4242 USR2|", ended, port);
	r = app_run(true, true, 0, NULL, PORT_MENU_QUIT << 8, &took);
	ck(r == 1 && !strcmp(trail, want),
	   "Quit over an app: the pause, the menu, the app going on, then one USR2 to launch.sh, which ends it");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	/* The launcher for the menu cannot be started (an app that left the
	 * system no process to start it in): MENU is still the way out of an
	 * app, so the app's group is killed, which needs no new process; a port
	 * goes on as it did */
	next_no_launcher = true;
	r = app_run(true, false, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && strstr(trail, "kill -900 STOP|") && strstr(trail, "|no launcher|kill -900 KILL|") &&
	   !strstr(trail, "launcher menu"),
	   "MENU over an app, and no launcher can be started for the menu: the app's whole group is killed");
	if (!strstr(trail, "|no launcher|kill -900 KILL|")) fprintf(stderr, "  trail: %s\n", trail);
	next_no_launcher = true;
	r = app_run(false, false, -1, NULL, PORT_MENU_CONTINUE << 8, &took);
	ck(r == 1 && strstr(trail, "|no launcher|") && !strstr(trail, "KILL") && strstr(trail, "kill -900 CONT|"),
	   "over a port the same failure ends nothing: the port goes on");
	reset(); has_menu[0] = has_vol[1] = true; launcher_status = PORT_MENU_CONTINUE << 8;
	app_mode = true; no_launcher = true; menu_waits = menu_reaped = 0;
	r = menu_waiting(false);
	ck(r == 1 && strstr(trail, "|no launcher|kill -900 KILL|"),
	   "and over an app still starting: killed the same way");
	if (!strstr(trail, "|no launcher|kill -900 KILL|")) fprintf(stderr, "  trail: %s\n", trail);
	/* Over an app still starting (menu_waiting): zyapp and zyrun catch
	 * nothing, so nothing is sent; one that already listens is told */
	reset(); has_menu[0] = has_vol[1] = true; launcher_status = PORT_MENU_CONTINUE << 8;
	app_mode = true; app_hears = false; menu_waits = menu_reaped = 0;
	r = menu_waiting(false);
	ck(r == 1 && !strncmp(trail, "kill -900 STOP|", 15), "MENU over an app still starting: no USR1, stopped at once");
	reset(); has_menu[0] = has_vol[1] = true; launcher_status = PORT_MENU_CONTINUE << 8;
	app_mode = true; app_hears = true; app_stops_ms = 4; menu_waits = menu_reaped = 0;
	r = menu_waiting(false);
	ck(r == 1 && !strncmp(trail, "kill 900 USR1|kill -900 STOP|", 29),
	   "and over one that listens before it draws: the pause first there too");
	if (strncmp(trail, "kill 900 USR1|kill -900 STOP|", 29)) fprintf(stderr, "  trail: %s\n", trail);
}

/* ---- an app's motor -----------------------------------------------------------
 *
 * The rules (tools/pkrumble.c, the real ones) on a clock moved by hand, and
 * then the loop's own part with them (rumble_tick and its place in the
 * loop, app_pause's stop): the pipe asked only when it is due a read, a
 * wish made a run at the player's level, the motor off at the run's end,
 * when the app is stopped, when its end of the pipe closes and as portkeys
 * ends. */
static pk_rumble_act rum_wish(pk_rumble *r, long now, int pct, int ms, int level)
{
	unsigned char b[4] = { ZYRUN_RUMBLE_MARK, (unsigned char)pct, (unsigned char)(ms & 0xff), (unsigned char)(ms >> 8) };

	pk_rumble_read(r, b, sizeof b, now);
	return pk_rumble_step(r, now, level);
}
static void rumble_checks(void)
{
	pk_rumble r;
	pk_rumble_act a;
	unsigned char b[16];
	long t, off_at = -1;
	int i, ran;

	/* The rules */
	pk_rumble_init(&r, 1000);
	ck(pk_rumble_reads(&r, 1000) && pk_rumble_wait(&r, 1000) == -1 && !pk_rumble_wishes(&r) &&
	   pk_rumble_step(&r, 1000, 100).what == PK_RUMBLE_KEEP,
	   "the motor's rules: nothing asked, nothing done, and the loop is not woken for it");
	a = rum_wish(&r, 1000, 100, 250, 100);
	ck(a.what == PK_RUMBLE_RUN && a.pct == 100 && a.ms == 250 && r.on && r.on_until == 1250 && r.took == 1,
	   "a wish of 250 ms at 100 with Rumble at Full: a run of that");
	ck(!pk_rumble_reads(&r, 1049) && pk_rumble_reads(&r, 1050) && pk_rumble_wait(&r, 1000) == 50 &&
	   pk_rumble_wait(&r, 1100) == 150 && PK_RUMBLE_READ_MS == 50,
	   "the pipe is not read again for 50 ms: 20 reads a second at the most; the loop sleeps to that, then to the run's end");
	ck(pk_rumble_step(&r, 1249, 100).what == PK_RUMBLE_KEEP && pk_rumble_step(&r, 1250, 100).what == PK_RUMBLE_STOP &&
	   !r.on && pk_rumble_step(&r, 1260, 100).what == PK_RUMBLE_KEEP && pk_rumble_wait(&r, 1260) == -1,
	   "a run stops at the end of its length, once");
	a = rum_wish(&r, 2000, 100, 300, 35);
	ck(a.what == PK_RUMBLE_RUN && a.pct == 35, "the player's level is over the wish: 100 at Low is 35");
	a = rum_wish(&r, 2100, 1, 300, 35);
	ck(a.what == PK_RUMBLE_RUN && a.pct == 1 && r.on_until == 2400,
	   "a level above Off never makes a wish above nothing into nothing, and a new wish takes the running one's place");
	a = rum_wish(&r, 2200, 0, 0, 35);
	ck(a.what == PK_RUMBLE_STOP && !r.on, "a wish of 0 stops what runs");
	ck(rum_wish(&r, 2300, 50, 0, 100).what == PK_RUMBLE_KEEP && rum_wish(&r, 2400, 0, 500, 100).what == PK_RUMBLE_KEEP &&
	   !r.on, "and with nothing running it does nothing: no strength, or no length");
	a = rum_wish(&r, 3000, 80, 400, 100);
	ck(a.what == PK_RUMBLE_RUN && rum_wish(&r, 3100, 80, 400, 0).what == PK_RUMBLE_STOP && !r.on &&
	   rum_wish(&r, 3200, 80, 400, 0).what == PK_RUMBLE_KEEP,
	   "Rumble at Off: a wish runs nothing, and stops what was running");
	/* What is not a wish */
	pk_rumble_init(&r, 1000);
	memcpy(b, (unsigned char[]){ 0x5b, 50, 100, 0, 0x5a, 101, 100, 0, 0x5a, 50, 0x89, 0x13, 0x5a, 50, 0x88, 0x13 }, 16);
	pk_rumble_read(&r, b, 12, 1000);
	ck(!pk_rumble_wishes(&r) && r.dropped == 3 && r.took == 0,
	   "another mark, a strength over 100 and a length over 5 s are each dropped");
	pk_rumble_read(&r, b + 12, 4, 1000);
	a = pk_rumble_step(&r, 1000, 100);
	ck(a.what == PK_RUMBLE_RUN && a.ms == 5000 && ZYRUN_RUMBLE_MS_MOST == 5000, "5 s is the longest wish");
	pk_rumble_init(&r, 1000);
	memcpy(b, (unsigned char[]){ 0x5a, 50, 100, 0, 0x5a, 60, 100 }, 7);
	pk_rumble_read(&r, b, 7, 1000);
	ck(!pk_rumble_wishes(&r) && r.dropped == 2 && !pk_rumble_reads(&r, 1010),
	   "a read that is not a whole number of records is dropped whole, and counts as a read");
	memcpy(b, (unsigned char[]){ 0x5a, 10, 100, 0, 0x00, 0, 0, 0, 0x5a, 30, 200, 0 }, 12);
	pk_rumble_read(&r, b, 12, 1100);
	a = pk_rumble_step(&r, 1100, 100);
	ck(a.what == PK_RUMBLE_RUN && a.pct == 30 && a.ms == 200 && r.took == 2,
	   "of the records of one read the last good one is the wish, a bad one among them passed over");
	pk_rumble_read(&r, NULL, 0, 1200);
	pk_rumble_read(&r, b, 0, 1200);
	ck(!pk_rumble_wishes(&r), "no bytes is no read");
	/* The budget: an app that asks 5 s again and again, every 50 ms */
	pk_rumble_init(&r, 0);
	ran = 0;
	for (t = 0; t < 60000; t += 50) {
		a = pk_rumble_step(&r, t, 100);
		if (pk_rumble_reads(&r, t)) a = rum_wish(&r, t, 100, 5000, 100);
		if (!r.on && off_at < 0) off_at = t;
		if (r.on) ran += 50;
	}
	ck(off_at == 10000, "the motor runs 10 s in a row at the most");
	ck(PK_RUMBLE_FULL_MS == 10000 && ran >= 10000 + 24000 && ran <= 10000 + 26000,
	   "and after that half of the time at the most: an app that asks without end has it 35 s of a minute");
	if (ran < 34000 || ran > 36000) fprintf(stderr, "  the motor ran %d ms of 60000\n", ran);
	pk_rumble_init(&r, 0);
	rum_wish(&r, 0, 100, 5000, 100);
	pk_rumble_step(&r, 5000, 100);
	a = rum_wish(&r, 5000, 100, 5000, 100);
	i = a.ms;
	pk_rumble_step(&r, 10000, 100);
	a = rum_wish(&r, 10010, 100, 5000, 100);
	ck(i == 5000 && a.what == PK_RUMBLE_KEEP && r.dropped == 1 && PK_RUMBLE_LEAST_MS == 20,
	   "with under 20 ms left a wish is dropped");
	a = rum_wish(&r, 13000, 100, 5000, 100);
	ck(a.what == PK_RUMBLE_RUN && a.ms == 3000, "a wish is cut to what the rest has given back: 3 s after 3 s of rest");
	pk_rumble_init(&r, 0);
	rum_wish(&r, 0, 100, 1000, 100);
	pk_rumble_read(&r, (unsigned char[]){ 0x5a, 100, 0xe8, 0x03 }, 4, 500);
	ck(pk_rumble_halt(&r, 500) && !r.on && !pk_rumble_wishes(&r) && !pk_rumble_halt(&r, 600) &&
	   pk_rumble_step(&r, 700, 100).what == PK_RUMBLE_KEEP && r.budget == PK_RUMBLE_FULL_MS - 500 + 200,
	   "a halt: the motor is to stop, a wish read before it is forgotten, and only what ran is spent");

	/* The loop: an app's sign for the LEDs in its pipe at the first poll,
	 * a second one right behind it */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true; lights_fd = LED_FD;
	times[0] = 1000; times[1] = 1010; times[2] = 1150;
	{
		static const unsigned char two[] = { ZYRUN_LIGHTS_MARK, ZYRUN_LIGHT_DONE, 0, 0, ZYRUN_LIGHTS_MARK, ZYRUN_LIGHT_CHEER, 0, 0 };

		memcpy(led_q, two, sizeof two); led_qlen = (int)sizeof two;
	}
	run_loop();
	ck(led_says == 1 && strcmp(led_line, "cheer") == 0 && LED.took == 1 && LED.dropped == 1,
	   "an app's signs in the LEDs' pipe: one line handed to the LED program for what was read at once, the last sign");
	ck((led_polled & 7) == 1 && waits[1] == LIGHTS_READ_MS && waits[2] == LIGHTS_READ_MS - 10,
	   "the pipe is asked at the first poll and not again inside 100 ms; the loop sleeps to its next look");
	if (led_says != 1 || (led_polled & 7) != 1 || waits[1] != LIGHTS_READ_MS)
		fprintf(stderr, "  (says=%d line=%s polled=%d waits[1]=%d took=%lu dropped=%lu)\n", led_says, led_line, led_polled,
		        waits[1], LED.took, LED.dropped);
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 2; app_mode = true;
	times[0] = 1000; times[1] = 1010;
	run_loop();
	ck(led_says == 0 && led_polled == 0, "an app with no pipe for the LEDs: the loop asks none");

	/* The loop: a wish in the pipe as the first poll returns, Rumble at Medium */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true; rumble_fd = RUM_FD; rum_level = 65;
	times[0] = 1000; times[1] = 1010; times[2] = 1300;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 250);
	run_loop();
	ck(motor_runs == 1 && motor_pct == 65 && motor_len == 250 && motor_at == 1000 && rum_levels == 1 && rum_motor_asks == 1,
	   "an app's wish in the pipe, from an app that zyapp named as allowed the motor: the motor run for its length, "
	   "at the wish times the player's level");
	ck((rum_polled & 7) == 1 && rum_reads == 2 && waits[1] == 50 && waits[2] == 40,
	   "the pipe is asked at the first poll and not again inside 50 ms; the loop sleeps to its next read");
	ck(motor_stops == 1 && motor_stop_at == 1300, "the motor is told to stop at the first pass after the run's end");
	if (motor_runs != 1 || (rum_polled & 7) != 1 || waits[1] != 50)
		fprintf(stderr, "  runs %d pct %d ms %d polled %x reads %d waits %d %d stops %d\n", motor_runs, motor_pct,
		        motor_len, rum_polled, rum_reads, waits[1], waits[2], motor_stops);
	/* An app that was NOT allowed the motor has the pipe too, and writes a
	 * true wish into it: zyapp's word is no, and the motor stays still */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true; rumble_fd = RUM_FD; rum_level = 65;
	rum_motor = false;
	times[0] = 1000; times[1] = 1010; times[2] = 1300;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 250);
	run_loop();
	ck(motor_runs == 0 && motor_stops == 0 && rum_levels == 0 && rum_reads >= 1,
	   "an app that was not allowed the motor writes a true wish: read and dropped, the motor is told nothing");
	ck((rum_polled & 7) == 1 && waits[1] == 50 && rum_motor_asks == 1,
	   "and its pipe is asked no more often for it: not again inside 50 ms, and zyapp's word is read once");
	if (motor_runs || (rum_polled & 7) != 1 || waits[1] != 50)
		fprintf(stderr, "  runs %d polled %x reads %d waits %d %d\n", motor_runs, rum_polled, rum_reads, waits[1], waits[2]);
	/* Many wishes in one read: one run, the last one's; the level asked once */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 2; app_mode = true; rumble_fd = RUM_FD;
	times[0] = 1000; times[1] = 1020;
	for (i = 0; i < 3; i++) rum_put(0, ZYRUN_RUMBLE_MARK, 10 + 10 * i, 100 + 100 * i);
	rum_put(1, ZYRUN_RUMBLE_MARK, 100, 5000);
	run_loop();
	ck(motor_runs == 1 && motor_pct == 30 && motor_len == 300 && RUM.took == 3 && rum_levels == 1 && rum_qlen == 4,
	   "three wishes in one read are one run, the last one's; one that comes 20 ms later waits in the pipe");
	/* The app stopped for the menu: off, and the level read again after it */
	reset(); app_mode = true; rumble_fd = RUM_FD; rum_level = 100; mono_ms = 1000;
	pk_rumble_init(&RUM, 1000);
	rum_put(-1, ZYRUN_RUMBLE_MARK, 100, 2000);
	rumble_tick(POLLIN);
	mono_ms = 1200;
	app_pause(900);
	ck(motor_runs == 1 && motor_stops == 1 && motor_stop_at == 1200 && !RUM.on,
	   "the app stopped for the in-game menu or the lock: its motor is off first, 1.8 s before its run's end");
	/* The menu closed, the pipe asked and empty; then a wish */
	rum_level = 0; mono_ms = 5000;
	rumble_tick(0);
	rum_put(-1, ZYRUN_RUMBLE_MARK, 100, 2000);
	rumble_tick(POLLIN);
	ck(motor_runs == 1 && rum_levels == 2 && motor_stops == 1,
	   "and the level is read again after it: Rumble turned Off in the menu, and the next wish runs nothing");
	mono_ms = 6000;
	app_pause(900);
	ck(motor_stops == 1, "a stop of an app whose motor is off tells the motor nothing");
	/* A wish written before the stop and not read by then is old when the
	 * app goes on: thrown away, and the next one counts */
	rum_level = 100; mono_ms = 9000;
	rum_put(-1, ZYRUN_RUMBLE_MARK, 100, 3000);
	rumble_tick(-1);
	ck(motor_runs == 1 && rum_qlen == 4, "a pass that did not ask the pipe reads nothing of it");
	rumble_tick(POLLIN);
	ck(motor_runs == 1 && rum_qlen == 0 && !RUM.on && RUM.took == 2,
	   "a wish from before the stop, read only after the menu, runs nothing");
	mono_ms = 9100;
	rum_put(-1, ZYRUN_RUMBLE_MARK, 100, 300);
	rumble_tick(POLLIN);
	ck(motor_runs == 2 && motor_len == 300, "and the first wish after it runs");
	reset(); rumble_fd = RUM_FD; mono_ms = 1000;
	pk_rumble_init(&RUM, 1000);
	rum_put(-1, ZYRUN_RUMBLE_MARK, 100, 2000);
	rumble_tick(POLLIN);
	app_pause(900);
	ck(motor_runs == 1 && motor_stops == 0, "a port (no --app) is never an app: its pause stops no motor");
	/* The app's end of the pipe closed: off, its last wish forgotten, the
	 * pipe opened anew */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true; rumble_fd = RUM_FD;
	times[0] = 1000; times[1] = 1100; times[2] = 1200;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 3000);
	rum_put(2, ZYRUN_RUMBLE_MARK, 100, 3000);
	rum_hup = 1 << 2;
	run_loop();
	ck(motor_runs == 1 && motor_stops == 1 && motor_stop_at == 1200 && rum_agains == 1 && !RUM.on && rum_qlen == 0,
	   "the app's end of the pipe closed (it ended, however): the motor off at once, the wish it left not run, "
	   "the pipe opened anew");
	/* An app that opens and closes its end without end: every poll that
	 * asks the pipe finds it closed. Opened anew once, and not asked again
	 * inside a second, so the loop does not turn for it */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 6; app_mode = true; rumble_fd = RUM_FD;
	times[0] = 1000; times[1] = 1001; times[2] = 1050; times[3] = 1300; times[4] = 1700; times[5] = 1999;
	rum_hup = 0x7f;
	run_loop();
	ck(rum_agains == 1 && (rum_polled & 0x3e) == 0 && rum_motor_asks == 0,
	   "an app that closes its end again and again: the pipe is opened anew once in a second, not asked at the "
	   "passes between, and nothing is read of the motor's word for it");
	if (rum_agains != 1 || (rum_polled & 0x3e)) fprintf(stderr, "  opened anew %d times, polled %x\n", rum_agains, rum_polled);
	/* portkeys ending with the motor on */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 1; app_mode = true; rumble_fd = RUM_FD;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 3000);
	run_loop();
	ck(motor_runs == 1 && motor_stops == 1 && overlay_ends == 1, "portkeys ending: the motor is off before it goes");
	/* No motor: nothing is held to be running, and nothing stopped */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true; rumble_fd = RUM_FD; motor_fails = true;
	times[0] = 1000; times[1] = 1100; times[2] = 4000;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 1000);
	run_loop();
	ck(motor_runs == 1 && motor_stops == 0 && !RUM.on && waits[2] != 900,
	   "a handheld whose motor cannot be run: the wish is asked of it once, and nothing is held to be running");
	/* No pipe: an app without the permission, a port */
	reset(); n = 1; has_vol[0] = true; ready = 0; limit = 3; app_mode = true;
	rum_put(0, ZYRUN_RUMBLE_MARK, 100, 1000);
	run_loop();
	ck(rum_polled == 0 && rum_reads == 0 && motor_runs == 0 && motor_stops == 0 && rum_levels == 0,
	   "with no pipe (no --rumble) nothing is asked, read or run");
}

/* The loop's wait set with everything in it at once: as many devices as it
 * takes, and each other thing it waits for. A wait that is added to the loop
 * is turned on HERE too and gets its name in the list the set is counted
 * from (PK_WAITS, tools/portkeys.c): the row fails for a wait without a name,
 * which would be written past the set's end, and for a name without a wait. */
static void wait_set_checks(void)
{
	int room = (int)(sizeof fds / sizeof fds[0]);

	reset(); n = PK_DEVICES; ready = 0; limit = 1; app_mode = true;
	for (int i = 0; i < PK_DEVICES; i++) fds[i] = (struct pollfd){ 10 + i, POLLIN, 0 };
	quiet_to = PK_DEVICES;
	G.pidfd = 40; powfd = 41; vbl_fd = 42; pc_fd = 44; rumble_fd = RUM_FD; send_fd = 43; lights_fd = LED_FD;
	poll_most = 0;
	run_loop();
	G.pidfd = -1; send_fd = pc_fd = -1; quiet_to = 0;
	ck(poll_most == PK_DEVICES + PK_WAITS,
	   "every wait at once: the devices and each other wait the loop has, as many as the list of names says");
	ck(poll_most <= room, "and the set has room for them all");
	reset();
}

/* One menu over a port still starting: the lock or MENU, the launcher
 * answering `status`, TERM in its wait or not */
static int waiting_run(bool lock, int status, bool term)
{
	int r;

	reset(); has_menu[0] = has_vol[1] = true;
	launcher_status = status;
	term_in_wait = term;
	menu_waits = menu_reaped = 0;
	g_term = 0;
	r = menu_waiting(lock);
	g_term = 0;
	term_in_wait = 0;
	return r;
}
static void menu_waiting_checks(void)
{
	char want[512];
	int r;

	split_fixture = true;
	split_display = -1;
	r = waiting_run(false, PORT_MENU_CONTINUE << 8, false);
	ck(r == 0 && menu_reaped == 0 && trail[0] == 0,
	   "two DRM nodes but no active display: no launcher, no stop or signal to the port");
	split_display = DRM_FD;
	r = waiting_run(false, PORT_MENU_CONTINUE << 8, false);
	ck(r == 1 && menu_reaped == 1 && strstr(trail, "kill -900 CONT|"),
	   "split DRM display selected: Keep Waiting restores the port");
	split_fixture = false;
	/* Keep Waiting: the port's group stopped, its loading screen kept, the
	 * launcher waited for, the screen back, the queues emptied, it goes on */
	applies = adopts = 0;
	r = waiting_run(false, PORT_MENU_CONTINUE << 8, false);
	ck(applies == 1, "the level written once after the menu over a port still starting too");
	ck(adopts == 1, "and the viewers counted under it taken over once");
	snprintf(want, sizeof want, "kill -900 STOP|still 51|follower held|launcher %s|launcher ended|follower on|"
	         "loading screen back|queues emptied 900|kill -900 CONT|", PORT_MENU_WAITING);
	ck(r == 1 && menu_reaped == 1 && !strcmp(trail, want),
	   "MENU over a port still starting: stopped, the launcher's menu waited for, the screen back, it goes on");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	/* TERM while it is up (the port ended under it): the launcher still
	 * waited for to its end, the card's library closed with it, before
	 * anything goes on and launch.sh, which waits for this, goes on */
	r = waiting_run(false, PORT_MENU_CONTINUE << 8, true);
	snprintf(want, sizeof want, "kill -900 STOP|still 51|follower held|launcher %s|TERM|launcher ended|follower on|"
	         "loading screen back|queues emptied 900|kill -900 CONT|", PORT_MENU_WAITING);
	ck(r == 1 && menu_reaped == 1 && !strcmp(trail, want),
	   "TERM while the menu over a port still starting is up: its launcher waited for to its end first");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
	/* The same over MENU's lock, Quit after the TERM one USR2 as ever */
	r = waiting_run(true, PORT_MENU_QUIT << 8, true);
	snprintf(want, sizeof want, "kill -900 STOP|still 51|follower held|launcher %s|TERM|launcher ended|follower on|"
	         "loading screen back|queues emptied 900|kill -900 CONT|kill 4242 USR2|", PORT_MENU_LOCK_ARG);
	ck(r == 1 && menu_reaped == 1 && !strcmp(trail, want),
	   "TERM while MENU's lock is up over a port still starting: the launcher waited for, then its Quit");
	if (strcmp(trail, want)) fprintf(stderr, "  trail: %s\n", trail);
}

static void hold(void)
{
	pk_step s[2]; pk_key e = {0, PK_KEY_VOLUMEUP, 1};
	int m = pkkeys_pass(&K, &e, 1, 0, 0, s, 2);
	for (int i = 0; i < m; i++) press(&s[i]);
}
/* "Getting hot"'s degrees over a port (heat_trip_c), on chip zones made in a
 * scratch folder. The profile is the one worn as portkeys starts, before its
 * display names the panel_twin: an R36 Ultra's port then has the R36S's
 * default, 90 C, where the launcher gave the kernel the Ultra's 85 */
static const char *const heat_zones[] = { "soc-thermal", "gpu-thermal", NULL };
static device_profile heat_worn;
const device_profile *plat_profile(void) { return &heat_worn; }
#include "portkeys-heat.inc"

static void heat_file(const char *root, int z, const char *name, const char *text)
{
	char path[160];
	FILE *f;

	snprintf(path, sizeof path, "mkdir -p %s/sys/class/thermal/thermal_zone%d", root, z);
	assert(system(path) == 0);
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/%s", root, z, name);
	assert((f = fopen(path, "w")));
	fputs(text, f);
	fclose(f);
}

static void heat_trips(void)
{
	char root[] = "/tmp/zyperos-pkheat-XXXXXX", rm[64];

	heat_worn.thermal_zones = heat_zones;
	heat_worn.throttle.trip = 1;
	heat_worn.throttle.tree_c = 85;
	heat_worn.throttle.def_c = 90;
	assert(mkdtemp(root));
	ck(heat_trip_c(0, root) == 90 && heat_trip_c(95, root) == 95,
	   "getting hot: no trip to read, the saved degrees or the default");
	heat_file(root, 0, "type", "soc-thermal\n");
	heat_file(root, 1, "type", "gpu-thermal\n");
	heat_file(root, 0, "trip_point_1_temp", "85000\n");
	heat_file(root, 1, "trip_point_1_temp", "85000\n");
	ck(heat_trip_c(0, root) == 85,
	   "getting hot: said where the kernel slows the chip, 85 C on an R36 Ultra, not at the R36S's default");
	heat_file(root, 0, "trip_point_1_temp", "95000\n");
	heat_file(root, 1, "trip_point_1_temp", "95000\n");
	ck(heat_trip_c(0, root) == 95 && heat_trip_c(95, root) == 95, "getting hot: the trip the launcher gave the kernel");
	heat_file(root, 1, "trip_point_1_temp", "85000\n");
	ck(heat_trip_c(95, root) == 85, "getting hot: a zone that kept its own trip slows first");
	heat_file(root, 0, "trip_point_1_temp", "72000\n");
	ck(heat_trip_c(0, root) == 90, "getting hot: a trip Slow Down At has no choice for, the default");
	/* A TrimUI handheld's: the notice at its own 85 C, not at a trip of 63
	 * or under that normal play crosses */
	heat_worn.throttle.tree_c = 63;
	heat_worn.throttle.def_c = 63;
	heat_worn.throttle.step_c = -5;
	heat_worn.throttle.warn_c = 85;
	heat_file(root, 0, "trip_point_1_temp", "58000\n");
	heat_file(root, 1, "trip_point_1_temp", "58000\n");
	ck(heat_trip_c(58, root) == 85 && heat_trip_c(0, root) == 85,
	   "getting hot: the profile's own 85 C where it does not follow the trip (a TrimUI handheld at 58 C)");
	heat_worn.throttle.step_c = 0;
	heat_worn.throttle.warn_c = 0;
	heat_worn.throttle.tree_c = 0;
	ck(heat_trip_c(0, root) == 0, "getting hot: no Slow Down At on this handheld, its own degrees left as they are");
	snprintf(rm, sizeof rm, "rm -r %s", root);
	assert(system(rm) == 0);
}

int main(void)
{
	heat_trips();
	for (int pad = 0; pad < 2; pad++) {
		int vol = 1 - pad;
		reset(); ready = 1 << vol; has_menu[pad] = has_vol[vol] = true;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(vol, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
		run_loop();
		ck(levels.vol == 4 && levels.bright == 8 && first_kind == PK_BRIGHT,
		   "poll misses MENU readiness: chord in either device order");

		reset(); has_menu[pad] = has_vol[vol] = true;
		put(vol, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
		for (int j = 0; j < 512; j++) put(vol, 1000006 + j, EV_KEY, j % 2 ? 304 : PK_KEY_VOLUMEUP, 2);
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		run_loop();
		ck(levels.vol == 4 && levels.bright == 8 && steps == 1,
		   "over 256 irrelevant/repeat events cannot split the chord");

		reset(); limit = 2; has_menu[pad] = has_vol[vol] = true;
		for (int j = 0; j < 65; j++) put(vol, 1001000 + j, EV_KEY, PK_KEY_VOLUMEUP, !(j % 2));
		put(pad, 1000999, EV_KEY, PK_BTN_MENU, 1); menu_down[pad] = true;
		run_loop();
		ck(steps == 0 && K.nwaiting == 0 && !K.key[0].down && K.menu_held,
		   "over 64 pending keys discard the whole batch and resync MENU");

		reset(); has_menu[pad] = has_vol[vol] = true;
		for (int j = 0; j < 257; j++) put(vol, 900005 + j, EV_KEY, PK_KEY_VOLUMEUP, !(j % 2));
		put(pad, 900000, EV_KEY, PK_BTN_MENU, 1);
		run_loop();
		ck(steps == 0 && !K.key[0].down && K.nwaiting == 0,
		   "over 256 relevant keys discard the whole batch in both device orders");
	}
	reset(); n = 1; has_vol[0] = true; clocks[0] = 299900; times[0] = 300; hold();
	put(0, 283000, EV_KEY, PK_KEY_VOLUMEUP, 2);
	put(0, 299950, EV_KEY, PK_KEY_VOLUMEUP, 0);
	run_loop();
	ck(levels.vol == 5 && repeats == 0, "pending release at 299.950 ms blocks the 300 ms repeat");

	reset(); limit = 3; n = 1; has_vol[0] = true; hold();
	for (int i = 0; i < 8; i++) { clocks[i] = 100; times[i] = 1000; }
	put(0, 9000000000LL, EV_KEY, PK_BTN_MENU, 1);
	run_loop();
	ck(K.nwaiting == 0 && repeats == 1 && waits[1] == 0 && waits[2] == 90,
	   "future wall timestamp resolves once with no spin or catchup burst");

	reset(); limit = 2; has_menu[0] = has_vol[1] = true; inject_menu = 1;
	clocks[0] = 1000000; clocks[1] = 1000100;
	put(1, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
	run_loop();
	ck(levels.vol == 4 && levels.bright == 8, "MENU arrives after its first read: next pass joins the chord");

	reset(); limit = 2; n = 1; has_vol[0] = true;
	put(0, 1001000, EV_KEY, PK_KEY_VOLUMEUP, 1);
	for (int j = 0; j < 80; j++) put(0, 1001001 + j, EV_KEY, 304, j % 2);
	put(0, 1001100, EV_KEY, PK_KEY_VOLUMEUP, 0);
	run_loop();
	ck(steps == 1 && !K.key[0].down && K.nwaiting == 0, "irrelevant keys do not exhaust the pending queue");

	reset(); n = 1; has_vol[0] = true; hold();
	put(0, 900000, EV_SYN, SYN_DROPPED, 0);
	put(0, 900001, EV_KEY, PK_KEY_VOLUMEUP, 0);
	put(0, 900002, EV_SYN, SYN_REPORT, 0);
	run_loop();
	ck(!K.key[0].down && repeats == 0 && queries == 1, "SYN_DROPPED release clears the hold");

	for (int error = 0; error < 3; error++) {
		reset(); has_vol[0] = true; hold();
		if (error == 0) fail_read = 0;
		if (error == 1) eof_device = 0;
		if (error == 2) short_device = 0;
		run_loop();
		ck(!K.key[0].down && repeats == 0 && closes == 1, "read error, EOF or malformed read removes input safely");
	}
	reset(); n = 1; has_vol[0] = true; hold(); fail_key_query = 0;
	put(0, 900000, EV_SYN, SYN_DROPPED, 0); put(0, 900001, EV_SYN, SYN_REPORT, 0);
	run_loop();
	ck(!K.key[0].down && repeats == 0, "failed resync cannot leave a repeat armed");

	for (int mode = 0; mode < 2; mode++) {
		reset(); has_vol[0] = true; hold(); noisy = mode == 0; interrupts = mode == 1;
		run_loop();
		ck(reads[0] <= 32 && reads[1] <= 32 && repeats == 0 && !K.key[0].down,
		   "constant noise or EINTR has bounded work and cancels holds");
	}
	reset();
	ck(event_clock_fallback(EINVAL) && ev_clock == CLOCK_REALTIME,
	   "fallback accepts realtime only after every reset succeeds");
	for (int id = 0; id < 2; id++) {
		reset(); fail_clock_reset = id;
		ck(!event_clock_fallback(EINVAL) && ev_clock == CLOCK_MONOTONIC && steps == 0,
		   "failed clock reset rejects mixed timestamp clocks");
	}
	reset(); fail_clock_read = 1;
	put(0, 900000, EV_KEY, PK_KEY_VOLUMEUP, 1);
	ck(run_loop() == 1 && steps == 0, "failed cutoff clock read stops before applying any keys");
	ck(overlay_ends == 1, "and closes the overlay's layer as it stops");
	/* TERM from launch.sh as the port ends: the loop ends at once, the
	 * overlay's layer closed (off, so no frame of ours stays on the panel),
	 * and no key read; and with no keys left to read, the same */
	reset(); has_vol[0] = true; g_term = 1;
	put(0, 900000, EV_KEY, PK_KEY_VOLUMEUP, 1);
	ck(run_loop() == 0 && overlay_ends == 1 && steps == 0, "TERM ends the loop with the overlay's layer closed");
	g_term = 0;
	reset(); n = 0;
	ck(run_loop() == 0 && overlay_ends == 1, "no keys left ends the loop with the overlay's layer closed");
	/* POWER over a port, on its own file (fd 12, after the two devices):
	 * the press goes to launch.sh, the parent, as USR1, once, and neither its
	 * release nor a repeat is a second press or a volume step; with the
	 * parent gone (init's child) nothing is sent, since USR1 halts init */
	reset(); has_vol[0] = has_menu[1] = true; powfd = 12; ready = 1 << 2;
	put(2, 1000000, EV_KEY, KEY_POWER, 1); put(2, 1000001, EV_SYN, SYN_REPORT, 0);
	put(2, 1000002, EV_KEY, KEY_POWER, 2); put(2, 1000003, EV_KEY, KEY_POWER, 0);
	run_loop();
	ck(kills == 1 && kill_pid == 4242 && kill_sig == SIGUSR1 && steps == 0 && powfd == 12,
	   "POWER over a port is one USR1 to launch.sh");
	reset(); powfd = 12; ready = 1 << 2; parent_pid = 1;
	put(2, 1000000, EV_KEY, KEY_POWER, 1);
	run_loop();
	ck(kills == 0, "POWER never signals init");
	/* One that cannot be saved now: the player is asked first, over the
	 * port, which was let go on; POWER again soon after ends it */
	reset(); powfd = 12; ready = 1 << 2; no_save = "video"; end_saved = false; end_asked = 0; asked_ends = 0;
	put(2, 1000000, EV_KEY, KEY_POWER, 1);
	run_loop();
	ck(kills == 0 && asked_ends == 1 && strstr(trail, "saved as it ends|sent on|asked --ends=video|"),
	   "POWER over a port that cannot be saved: asked, and not ended");
	reset(); powfd = 12; ready = 1 << 2;
	put(2, 1000000, EV_KEY, KEY_POWER, 1);
	run_loop();
	ck(kills == 1 && kill_sig == SIGUSR1 && asked_ends == 1, "POWER again: it ends, and nothing is asked");
	no_save = ""; end_saved = false; end_asked = 0;
	reset(); powfd = 12; ready = 1 << 2; eof_device = 2;
	run_loop();
	ck(kills == 0 && powfd == -1 && closes == 1, "a power key gone is closed, not read again");
	/* MENU > Power Button on Hold (src/powerhold.h): the press is not the
	 * turn-off; the hold is, POWERHOLD_MS after it, once, with the loop woken
	 * for the bar's next segment and the bar showing the hold; let go early,
	 * nothing ends */
	reset(); has_vol[0] = has_menu[1] = true; powfd = 12; ready = 1 << 2; limit = 3;
	powerhold_set_mode(true);
	times[0] = 1000; times[1] = 1000 + POWERHOLD_MS / 2; times[2] = 1000 + POWERHOLD_MS + 50;
	put(2, 1000000, EV_KEY, KEY_POWER, 1);
	run_loop();
	ck(kills == 1 && kill_sig == SIGUSR1 && kill_pid == 4242,
	   "Hold: POWER held for its time is one USR1 to launch.sh");
	ck(waits[1] > 0 && waits[1] <= (int)(POWERHOLD_MS / OSDBAR_POWER_STEPS),
	   "Hold: the loop wakes for the bar's next segment while POWER is held");
	ck(bar_shows >= 2 && bar_level == OSDBAR_POWER_STEPS, "Hold: the bar fills, and ends full");
	ck(pw_dones == 1 && pw_tap_kills == 0, "Hold: full, one motor's tap, before the USR1 that ends the port");
	reset(); has_vol[0] = has_menu[1] = true; powfd = 12; ready = 1 << 2; limit = 2;
	powerhold_set_mode(true);
	times[0] = 1000; times[1] = 1000 + POWERHOLD_MS + 50;
	put(2, 1000000, EV_KEY, KEY_POWER, 1); put(2, 1000300, EV_KEY, KEY_POWER, 0);
	run_loop();
	ck(kills == 0, "Hold: a press let go early ends nothing");
	ck(pw_dones == 0, "Hold: and no tap");
	/* SELECT held as the MENU Button (src/menubutton.h): the bar's MENU
	 * kind up as SELECT goes down alone, the loop woken for its next
	 * segment, full at the hold and kept full while SELECT is MENU; let go
	 * as MENU, the in-game menu, and the pill gone at once. Let go early,
	 * or a button pressed under it first (its chord): gone at once, no
	 * menu. Another MENU Button: no pill at all. Each later key is read at
	 * its own pass (put_at). */
	for (int c = 0; c < 4; c++) {
		reset(); has_vol[0] = has_menu[1] = true; limit = 4;
		pkkeys_menu_as(&K, c == 3 ? IN_NONE : IN_SELECT);
		times[0] = 1000; times[1] = 1000 + MB_HOLD_MS / 2; times[2] = 1000 + MB_HOLD_MS + 50;
		times[3] = 1000 + MB_HOLD_MS + 400;
		for (int k = 0; k < 4; k++) clocks[k] = times[k] * 1000 + 100;
		put(0, 1000000, EV_KEY, PKHOT_BTN_SELECT, 1);
		if (c == 1) put_at(2, 0, 1200000, PKHOT_BTN_SELECT, 0);
		if (c == 2) put_at(2, 0, 1200000, PKHOT_BTN_SOUTH, 1);
		if (c == 0 || c == 3) put_at(4, 0, (1000 + MB_HOLD_MS + 300) * 1000, PKHOT_BTN_SELECT, 0);
		run_loop();
		if (c == 0) {
			ck(sel_shows >= 3 && sel_level == OSDBAR_HOLD_STEPS,
			   "Hold SELECT over a port: its pill fills, and is full at the hold");
			ck(waits[1] > 0 && waits[1] <= MB_HOLD_MS / OSDBAR_HOLD_STEPS,
			   "Hold SELECT: the loop wakes for the pill's next segment");
			ck(menu_shows == 1 && sel_fades == 1,
			   "Hold SELECT: let go as MENU, the in-game menu, and the pill gone at once");
			ck(sel_dones >= 1, "Hold SELECT: full, the hold is done: its check and the motor's tap");
		} else if (c == 3) {
			ck(sel_shows == 0 && menu_shows == 0 && sel_dones == 0, "another MENU Button: SELECT held shows no pill");
		} else {
			ck(sel_shows >= 1 && sel_level < OSDBAR_HOLD_STEPS && sel_fades == 1 && menu_shows == 0 && sel_dones == 0,
			   c == 1 ? "Hold SELECT: let go early, the pill gone at once, no menu"
			          : "Hold SELECT: A under it first (its chord), the pill gone at once, no menu");
		}
	}
	/* While MP4 plays behind the port (your PICO-8's: the shared file's
	 * cut, src/powerhold.h), on Press too: a click of POWER is the
	 * launcher's lock and ends nothing; POWER held is the turn-off, the bar
	 * filling; with no cut a press ends the port at once, as before */
	{
		char sp[] = "/tmp/portkeys-flow-eqXXXXXX";
		int sfd = mkstemp(sp);
		FILE *sf = sfd >= 0 ? fdopen(sfd, "w") : NULL;
		eq_share sh;

		for (int cut = 1; sf && cut >= 0; cut--) {
			memset(&sh, 0, sizeof sh);
			sh.magic = EQ_SHARE_MAGIC;
			eq_share_cut_put(&sh, cut);
			rewind(sf);
			fwrite(&sh, sizeof sh, 1, sf);
			fflush(sf);
			pk_boost_free(&BO);
			BO.share_path = sp;
			reset(); has_vol[0] = has_menu[1] = true; powfd = 12; ready = 1 << 2; limit = 2;
			times[0] = 1000; times[1] = 1000 + POWERHOLD_MS + 50;
			put(2, 1000000, EV_KEY, KEY_POWER, 1);
			if (cut) put(2, 1000040, EV_KEY, KEY_POWER, 0);
			run_loop();
			if (cut)
				ck(kills == 0 && lock_shows == 1,
				   "MP4 playing, Press: a click of POWER is the launcher's lock, and ends nothing");
			else
				ck(kills == 1 && kill_sig == SIGUSR1 && lock_shows == 0 && bar_shows == 0,
				   "no MP4, Press: a press ends the port at once, no lock, no bar");
			if (!cut) break;
			reset(); has_vol[0] = has_menu[1] = true; powfd = 12; ready = 1 << 2; limit = 3;
			times[0] = 1000; times[1] = 1000 + POWERHOLD_MS / 2; times[2] = 1000 + POWERHOLD_MS + 50;
			put(2, 1000000, EV_KEY, KEY_POWER, 1);
			run_loop();
			ck(kills == 1 && kill_sig == SIGUSR1 && lock_shows == 0 && bar_shows >= 2 &&
			   bar_level == OSDBAR_POWER_STEPS,
			   "MP4 playing, Press: POWER held for its time, the bar filling, is one USR1 to launch.sh");
		}
		ck(sf != NULL, "the shared file for the cut made");
		if (sf) fclose(sf);
		remove(sp);
		pk_boost_free(&BO);
		BO.share_path = NULL;
	}
	/* The battery run flat over a port: two readings at BATT_EMPTY_PCT, 5 s
	 * apart, off the charger, are one USR1, and a third is not a second; on
	 * the charger, a point above, or one stray reading, nothing */
	for (int c = 0; c < 4; c++) {
		reset(); has_vol[0] = has_menu[1] = true; limit = 3;
		times[0] = 6000; times[1] = 11000; times[2] = 16000;
		batt_len = 1; batt_seq[0] = BATT_EMPTY_PCT;
		if (c == 1) batt_charging = true;
		if (c == 2) batt_seq[0] = BATT_EMPTY_PCT + 1;
		if (c == 3) { batt_len = 2; batt_seq[1] = 50; }
		run_loop();
		ck(c == 0 ? kills == 1 && kill_pid == 4242 && kill_sig == SIGUSR1 && batt_i == 4 : kills == 0,
		   c == 0 ? "an empty battery over a port is one USR1 to launch.sh" :
		   c == 1 ? "on the charger, an empty reading powers nothing off" :
		   c == 2 ? "a point above empty powers nothing off" :
		            "one stray empty reading powers nothing off");
		/* ...with "Battery almost empty" said once at its first reading,
		 * before the end, off the charger, and never on it */
		ck(c == 1 ? save_shows == 0 : save_shows == 1 && save_at == 1 && !save_after_kill,
		   c == 1 ? "on the charger, an empty reading says no save-now notice" :
		            "an empty battery's first reading says the save-now notice once, before any USR1");
	}
	/* "Battery almost empty" (DESIGN.md 11.78) over a port: the first reading
	 * at the critical level off the charger says it, once, and nothing else
	 * changes: no USR1, the disc's readings as before (lowbat_reading, over
	 * your PICO-8: the same reading says both). 8% is low, not critical. */
	reset(); has_vol[0] = has_menu[1] = true; limit = 3;
	times[0] = 6000; times[1] = 11000; times[2] = 16000;
	batt_len = 4; batt_seq[0] = 8; batt_seq[1] = STATUS_BATT_CRITICAL; batt_seq[2] = 4; batt_seq[3] = 3;
	run_loop();
	ck(save_shows == 1 && save_pct == STATUS_BATT_CRITICAL && save_at == 2 && save_drops == 0 && kills == 0,
	   "over a port, the first reading at the critical level says the save-now notice once");
	ck(waits[0] == 5000 && waits[1] == 0 && waits[2] == 5000,
	   "the pass after the reading that says it comes at once, to put it up; the battery's 5 s after");
	ck(lowbat_calls == 4, "and every reading still goes to your PICO-8's disc beside it");
	/* Low, never critical: nothing */
	reset(); has_vol[0] = has_menu[1] = true; limit = 3;
	times[0] = 6000; times[1] = 11000; times[2] = 16000;
	batt_len = 1; batt_seq[0] = STATUS_BATT_LOW;
	run_loop();
	ck(save_shows == 0, "a low battery that is not critical says no save-now notice");
	/* On the charger at the critical level: nothing, at any reading */
	reset(); has_vol[0] = has_menu[1] = true; limit = 3;
	times[0] = 6000; times[1] = 11000; times[2] = 16000;
	batt_len = 1; batt_seq[0] = 3; batt_charging = true;
	run_loop();
	ck(save_shows == 0 && save_drops == 0, "on the charger, a critical battery says no save-now notice");
	/* Once a crossing: a reading back over the line and down again (a
	 * gauge's wobble) says it no second time */
	reset(); has_vol[0] = has_menu[1] = true; limit = 4;
	times[0] = 6000; times[1] = 11000; times[2] = 16000; times[3] = 21000;
	batt_len = 5; batt_seq[0] = 6; batt_seq[1] = 5; batt_seq[2] = 6; batt_seq[3] = 5; batt_seq[4] = 4;
	run_loop();
	ck(save_shows == 1 && save_at == 2 && batt_i == 5,
	   "a battery that wobbles over the critical line and back says the save-now notice once");
	/* ...and again only after the charger came and went: said, then on the
	 * charger (one not up yet let go of), then off it, still critical */
	reset(); has_vol[0] = has_menu[1] = true; limit = 4;
	times[0] = 6000; times[1] = 11000; times[2] = 16000; times[3] = 21000;
	batt_len = 5; for (int i = 0; i < 5; i++) batt_seq[i] = 4;
	batt_chg_bits = 1u << 1 | 1u << 2;
	run_loop();
	ck(save_shows == 2 && save_at == 4 && save_drops == 1 && kills == 0,
	   "the charger in and out again says the save-now notice once more, and lets go of one on its way");
	/* A reading that failed changes nothing: no notice from no reading */
	reset(); has_vol[0] = has_menu[1] = true; limit = 3;
	times[0] = 6000; times[1] = 11000; times[2] = 16000;
	batt_len = 0;
	run_loop();
	ck(save_shows == 0 && save_drops == 0, "no battery reading, no save-now notice");
	/* And by the voltage, whatever the level says (src/battempty.h): three
	 * readings in a row under the Pixel 2's empty voltage at 50%, off the
	 * charger, are one USR1; two and then one at the voltage itself, or on
	 * the charger, nothing */
	for (int c = 0; c < 3; c++) {
		reset(); has_vol[0] = has_menu[1] = true; limit = 3;
		times[0] = 6000; times[1] = 11000; times[2] = 16000;
		batt_len = 1; batt_seq[0] = 50; batt_mv_seq[0] = PX2_BATT_EMPTY_MV - 1;
		if (c == 1) {
			batt_len = 3; batt_seq[1] = batt_seq[2] = 50;
			batt_mv_seq[1] = PX2_BATT_EMPTY_MV - 1; batt_mv_seq[2] = PX2_BATT_EMPTY_MV;
		}
		if (c == 2) batt_charging = true;
		run_loop();
		ck(c == 0 ? kills == 1 && kill_pid == 4242 && kill_sig == SIGUSR1 && batt_i >= 3 : kills == 0,
		   c == 0 ? "three readings under the empty voltage at 50% over a port are one USR1 to launch.sh" :
		   c == 1 ? "two readings under the empty voltage and one at it power nothing off" :
		            "on the charger, a voltage under empty powers nothing off");
	}
	reset(); batt_len = 1; batt_seq[0] = 50;
	run_loop();
	ck(waits[0] == 5000, "the loop wakes for the battery every 5 s when nothing else wakes it");
	/* The low-battery disc over your PICO-8: every reading goes to it, the
	 * charger with it, once a look, low or not (lowbat_reading) */
	reset(); has_vol[0] = has_menu[1] = true; limit = 3;
	times[0] = 6000; times[1] = 7000; times[2] = 11000;
	batt_len = 2; batt_seq[0] = 8; batt_seq[1] = 4; batt_charging = true;
	run_loop();
	ck(lowbat_calls == 3 && lowbat_pct == 4 && lowbat_charging && kills == 0,
	   "every 5 s look at the battery is a reading for the disc, the charger with it");
	reset(); batt_len = 0;
	run_loop();
	ck(lowbat_calls == 0, "and no reading, no disc's");
	/* On-Screen Stats' blanks: the file polled with the keys, and read when
	 * it is ready, not before */
	reset(); vbl_fd = 20; ready = 1 << 2;
	run_loop();
	ck(vbl_reads == 1, "a vertical blank ready is read (over_vblank)");
	reset(); vbl_fd = 20; ready = 1;
	run_loop();
	ck(vbl_reads == 0, "and a pass with none ready reads none");
	/* MENU on its own asks for the in-game menu once, in the pass that reads
	 * its release; MENU+VOL+ (the backlight) does not. After a menu that was
	 * up, the power key's file is drained unread, so a POWER pressed in the
	 * menu (the launcher's) does not end the port a second time, and the keys
	 * are queried again (resync) */
	for (int pad = 0; pad < 2; pad++) {
		int vol = 1 - pad;

		reset(); has_menu[pad] = has_vol[vol] = true; powfd = 12; ready = 1 << pad;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		put(2, 1000060, EV_KEY, KEY_POWER, 1);
		run_loop();
		ck(menu_shows == 1 && steps == 0 && kills == 0 && queries == 2 && qpos[2] == qlen[2] && usb_drains == 1,
		   "MENU alone: the in-game menu once, then the power key and the USB pads drained and the keys resynced");

		/* A second MENU, down before this side has read the first: not
		 * read here, for the menu to find. What came before the let-go is
		 * this side's, and the let-go's own report the port's pad's */
		reset(); has_menu[pad] = has_vol[vol] = true; ready = 1 << pad; menu_pad = pad;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000000, EV_SYN, SYN_REPORT, 0);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		put(pad, 1000050, EV_SYN, SYN_REPORT, 0);
		put(pad, 1000110, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000110, EV_SYN, SYN_REPORT, 0);
		pc_events = 0;
		run_loop();
		ck(menu_shows == 1 && menu_told == 1000050 && menu_finds == 2 && pc_events == 4,
		   "MENU twice: the menu is told when the first was let go, and finds the second");

		reset(); has_menu[pad] = has_vol[vol] = true; ready = 1 << pad;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(vol, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
		put(vol, 1000040, EV_KEY, PK_KEY_VOLUMEUP, 0);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		run_loop();
		ck(menu_shows == 0 && levels.bright == 8, "MENU+VOL+: the backlight, and no menu");

		reset(); has_menu[pad] = has_vol[vol] = true; ready = 1 << pad; menu_answer = 0;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		run_loop();
		ck(menu_shows == 1 && queries == 0, "no menu over this port: nothing resynced");

		/* MENU's chords, by the Pixel 2's table: MENU+L1 the screenshot
		 * and MENU+L2 the lock, MENU then opening no menu */
		reset(); has_menu[pad] = has_vol[vol] = true; ready = 1 << pad;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000010, EV_KEY, 0x136, 1);
		put(pad, 1000040, EV_KEY, 0x136, 0);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		run_loop();
		ck(shots_taken == 1 && lock_shows == 0 && menu_shows == 0, "MENU+L1: the screenshot, and no menu");

		/* MENU+L2: the launcher's lock over the port, once, and no menu;
		 * what was pressed while it was locked was the launcher's, as
		 * after the menu: a POWER then drained unread (the launcher's
		 * lock blocks it), and the keys read again from what is down */
		reset(); has_menu[pad] = has_vol[vol] = true; powfd = 12; ready = 1 << pad;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000010, EV_KEY, 0x138, 1);
		put(pad, 1000040, EV_KEY, 0x138, 0);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		put(2, 1000060, EV_KEY, KEY_POWER, 1);
		run_loop();
		ck(lock_shows == 1 && shots_taken == 0 && menu_shows == 0 && steps == 0,
		   "MENU+L2: the launcher's lock over the port once, and no menu");
		ck(kills == 0 && queries == 2 && qpos[2] == qlen[2] && usb_drains == 1,
		   "after the lock: the power key and the USB pads drained unread, the keys resynced");

		reset(); has_menu[pad] = has_vol[vol] = true; ready = 1 << pad; lock_answer = 0;
		put(pad, 1000000, EV_KEY, PK_BTN_MENU, 1);
		put(pad, 1000010, EV_KEY, 0x138, 1);
		put(pad, 1000040, EV_KEY, 0x138, 0);
		put(pad, 1000050, EV_KEY, PK_BTN_MENU, 0);
		run_loop();
		ck(lock_shows == 1 && queries == 0, "no lock over this port (nothing on its display): nothing resynced");
	}
	/* A plug in or out is the jack's switch, read with the keys: one change
	 * of output for the pass that read it, and the boost's clock runs after
	 * every pass, a pass with nothing read too */
	reset(); n = 1; has_vol[0] = true; limit = 2;
	put(0, 1000000, EV_SW, SW_HEADPHONE_INSERT, 1);
	put(0, 1000001, EV_SYN, SYN_REPORT, 0);
	run_loop();
	ck(plugs == 1 && steps == 0, "a plug in is one change of output, and no step");
	ck(boost_clocks == 2, "the boost's clock runs after every pass");
	reset(); n = 1; has_vol[0] = true;
	put(0, 1000000, EV_KEY, PK_KEY_VOLUMEUP, 1);
	run_loop();
	ck(plugs == 0 && steps == 1 && boost_clocks == 1, "a key is no change of output");
	/* SELECT's hotkeys over your PICO-8: the joypad's events, read with the
	 * rest, go through Diatom's chord rule in the order they came, and what
	 * they ask for is done once after the pass; never from another device,
	 * never with no table, never for SELECT that went with the d-pad first,
	 * and never for a SELECT a resync found down (its press was not seen) */
	for (int c = 0; c < 6; c++) {
		reset(); has_menu[0] = has_vol[1] = true; ready = 1;
		if (c != 2) pkhot_set(&HOT, "save:r1,load:l1,faster:r2,slower:l2,shot:y,quit:x");
		const int dev = c == 1 ? 1 : 0;
		if (c == 4) put(dev, 1000000, EV_SYN, SYN_DROPPED, 0), put(dev, 1000001, EV_SYN, SYN_REPORT, 0);
		if (c == 4) sel_down[dev] = true, limit = 2;
		if (c != 4) put(dev, 1000010, EV_KEY, PKHOT_BTN_SELECT, 1);
		if (c == 3) put(dev, 1000020, EV_KEY, PKHOT_BTN_UP, 1);
		put(dev, 1000050, EV_KEY, c == 5 ? PKHOT_BTN_TR : PKHOT_BTN_WEST, 1);
		run_loop();
		ck(c == 0 ? hot_dos == 1 && hot_done == (1u << CHORD_SHOT) && steps == 0 : hot_dos == 0,
		   c == 0 ? "SELECT+Y over your PICO-8: the screenshot, once, after the pass" :
		   c == 1 ? "SELECT and Y from a device that is not the joypad: nothing" :
		   c == 2 ? "no hotkeys handed over: nothing" :
		   c == 3 ? "SELECT with the d-pad first is the game's: nothing" :
		   c == 4 ? "a SELECT found down at a resync is no chord's" :
		            "SELECT+R1, Quick Save, is no act over your PICO-8: nothing");
	}
	reset(); has_menu[0] = true; n = 1; ready = 1;
	pkhot_set(&HOT, "quit:x");
	put(0, 1000000, EV_KEY, PKHOT_BTN_NORTH, 1);
	put(0, 1000060, EV_KEY, PKHOT_BTN_SELECT, 1);
	run_loop();
	ck(hot_done == (1u << CHORD_QUIT), "X a moment before SELECT is the same chord: Quit");
	/* Auto Off over your PICO-8 (src/idle.h): its time with no key, the
	 * looks under IDLE_GAP_MS apart, is one USR1 to launch.sh, as POWER;
	 * the charger and a recording of the screen hold it, a longer gap (the in-game menu was up) starts it
	 * again, and with Auto Off at Never the loop is not woken for it */
	for (int c = 0; c < 5; c++) {
		reset(); n = 1; has_vol[0] = true; limit = 6; ready = 0;
		idle_c.seconds = c == 3 ? 0 : 2;
		for (int i = 0; i < 6; i++) times[i] = 1000 + 800 * i;
		if (c == 1) { batt_len = 1; batt_seq[0] = 50; batt_charging = true; }
		P.on = c == 4;
		/* 2.4 s after its first look without the gap, 1.6 s after the gap */
		if (c == 2) { limit = 4; for (int i = 1; i < 6; i++) times[i] += 1500; }
		run_loop();
		ck(c == 0 ? kills == 1 && kill_sig == SIGUSR1 && kill_pid == 4242 && idle_fired : kills == 0,
		   c == 0 ? "Auto Off: no key for its time is one USR1 to launch.sh" :
		   c == 1 ? "Auto Off: the charger holds the clock" :
		   c == 2 ? "Auto Off: a gap past IDLE_GAP_MS starts the clock again" :
		   c == 4 ? "Auto Off: a recording of the screen holds the clock" :
		            "Auto Off at Never ends nothing");
		if (c == 0) ck(waits[0] > 0 && waits[0] <= (int)IDLE_GAP_MS - 100,
		               "Auto Off: the loop looks well inside its gap while it counts");
		if (c == 3) ck(waits[0] == 5000, "Auto Off at Never: the loop is not woken for it");
		ck(awake_looks == 0, "over a port nothing is asked of an app's wish to stay awake");
	}
	/* Auto Off over an app, and the app that asks to be kept awake (the
	 * SDK's zy_keep_awake): its file's time moving at each look is somebody
	 * there, so the app is not ended; a file that is not there, one whose
	 * time stands still, and one that stops moving hold nothing, and the
	 * time then starts whole from the app's last word */
	for (int c = 0; c < 6; c++) {
		reset(); n = 1; has_vol[0] = true; limit = 6; ready = 0;
		app_mode = true;
		idle_c.seconds = 2;
		for (int i = 0; i < 6; i++) times[i] = 1000 + 800 * i;
		awake_there = c != 0;
		awake_step = c == 1 || c == 3 || c == 5 ? 1 : 0;
		/* Its last word at the look at 2600: its time is whole from then,
		 * so it is ended at the look at 5000 (c 3) and not by the one at
		 * 4200 (c 5), where 2 s from the first look were long over */
		if (c == 3 || c == 5) awake_until = 3000;
		if (c == 5) limit = 5;
		if (c == 4) { awake_step = 1; idle_c.seconds = 0; }
		run_loop();
		ck(c == 0 ? kills == 1 && kill_sig == SIGUSR1 && kill_pid == 4242 :
		   c == 1 ? kills == 0 :
		   c == 2 ? kills == 1 && kill_sig == SIGUSR1 :
		   c == 3 ? kills == 1 && kill_sig == SIGUSR1 :
		   c == 4 ? kills == 0 && awake_looks == 0 :
		            kills == 0,
		   c == 0 ? "Auto Off over an app that asks nothing: no key for its time is one USR1 to launch.sh" :
		   c == 1 ? "an app that asks to be kept awake and goes on saying it is not ended" :
		   c == 2 ? "a file whose time stands still holds nothing: said once is not said again" :
		   c == 3 ? "an app that stops saying it is ended" :
		   c == 4 ? "Auto Off at Never: the app's file is not looked at" :
		            "and not before its time is over, whole, from its last word");
		if (c == 1) {
			ck(!strcmp(awake_path, "/proc/900/root" ZYRUN_AWAKE) && !strcmp(ZYRUN_AWAKE, "/tmp/.zy-awake"),
			   "its file is asked of the app's own root, where the box's /tmp is");
			ck(awake_looks >= 2 && awake_looks <= 6, "looked at twice a second at the most");
		}
	}
	/* The network an app wants (the SDK's zy_net_wanted): its file in the
	 * box's own /tmp, asked as the menu is opened, over an app alone */
	reset(); app_mode = true; net_mode = S_IFREG | 0644; net_path[0] = '\0';
	ck(net_wanted(900) && !strcmp(net_path, "/proc/900/root" ZYRUN_NET_WANTED) &&
	   !strcmp(ZYRUN_NET_WANTED, "/tmp/.zy-net-wanted"),
	   "an app whose file is there wants the network, asked of the app's own root");
	net_mode = S_IFLNK | 0777;
	ck(!net_wanted(900), "a link of that name is no wish");
	net_mode = 0;
	ck(!net_wanted(900), "and no file is none");
	app_mode = false; net_mode = S_IFREG | 0644; net_path[0] = '\0';
	ck(!net_wanted(900) && !net_path[0] && !net_wanted(0), "over a port nothing is looked for");
	net_mode = 0;
	/* The pad PICO-8 reads: every joypad event handed to it in the order
	 * read, none from another device; a pass asks vpad_poll each time; a
	 * resync of the joypad resyncs it, the joypad gone tells it; and while
	 * MENU+START has sent the port home, a MENU let go opens no menu */
	reset(); has_menu[0] = has_vol[1] = true; ready = 3;
	put(0, 1000000, EV_KEY, PKHOT_BTN_SELECT, 1); put(0, 1000010, EV_KEY, PKHOT_BTN_SOUTH, 1);
	put(0, 1000020, EV_KEY, PKHOT_BTN_SOUTH, 0); put(1, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
	run_loop();
	ck(vpad_events == 3 && vpad_codes[0] == PKHOT_BTN_SELECT && vpad_codes[1] == PKHOT_BTN_SOUTH &&
	   vpad_codes[2] == PKHOT_BTN_SOUTH, "the joypad's events reach the pad PICO-8 reads, in order, and only its");
	ck(vpad_polls == 1, "each pass asks the pad PICO-8 reads for its turn");
	/* The joypad's axes too, and another device's not; no key of them */
	reset(); has_menu[0] = has_vol[1] = true; ready = 3;
	put(0, 1000000, EV_ABS, 1, -1500); put(1, 1000005, EV_ABS, 0, 900);
	run_loop();
	ck(vpad_axes == 1 && vpad_axis_code == 1 && vpad_axis_value == -1500 && vpad_events == 0,
	   "the joypad's stick reaches the pad PICO-8 reads, another device's not, and no key with it");
	reset(); n = 1; has_menu[0] = true; limit = 2;
	put(0, 900000, EV_SYN, SYN_DROPPED, 0); put(0, 900001, EV_SYN, SYN_REPORT, 0);
	run_loop();
	ck(vpad_resyncs >= 1, "a resync of the joypad resyncs the pad PICO-8 reads");
	reset(); has_menu[0] = has_vol[1] = true; eof_device = 0;
	run_loop();
	ck(vpad_gone == 1, "the joypad gone, the pad PICO-8 reads is told");
	/* The jack's own device gone: it has no answer any more, and the speaker's
	 * tuning hears that at once, not at the next step of the volume */
	reset(); has_menu[0] = has_vol[1] = true; eof_device = 1; tune_unread = 0; jack = fds[1].fd;
	run_loop();
	ck(jack == -1 && tune_unread == 1, "the jack's device gone, the speaker's tuning is told");
	reset(); has_menu[0] = has_vol[1] = true; eof_device = 1; jack = fds[1].fd;
	pkdev_unknown_headphone_gain = true;
	run_loop();
	ck(jack == -1 && plugs == 1, "the Pixel 2 jack gone: reapply gain before a key press");
	pkdev_unknown_headphone_gain = false;
	jack = -1;
	reset(); has_menu[0] = has_vol[1] = true; ready = 1; vpad_home = true;
	put(0, 1000000, EV_KEY, PK_BTN_MENU, 1); put(0, 1000050, EV_KEY, PK_BTN_MENU, 0);
	run_loop();
	ck(menu_shows == 0, "after MENU+START sent the port home, MENU let go opens no menu");
	/* The port's pad: every event of the joypad on to it as read, keys,
	 * axes and reports alike, none of another device's; a fragment the
	 * kernel dropped never (its SYN_DROPPED, then up to its report), a
	 * resync of the joypad after it instead; the joypad gone tells it; a
	 * pass asks it each time */
	reset(); has_menu[0] = has_vol[1] = true; ready = 3;
	put(0, 1000000, EV_KEY, PKHOT_BTN_SOUTH, 1); put(0, 1000001, EV_SYN, SYN_REPORT, 0);
	put(0, 1000010, EV_ABS, 1, -1500); put(1, 1000005, EV_KEY, PK_KEY_VOLUMEUP, 1);
	run_loop();
	ck(pc_events == 3 && pc_types[0] == EV_KEY && pc_codes[0] == PKHOT_BTN_SOUTH && pc_types[1] == EV_SYN &&
	   pc_codes[1] == SYN_REPORT && pc_types[2] == EV_ABS && pc_codes[2] == 1,
	   "the joypad's every event reaches the port's pad as read, reports too, and only the joypad's");
	ck(pc_polls == 1, "each pass asks the port's pad for its turn");
	ck(usb_reads == 1 && usb_holds == 1, "and reads and holds what is plugged in");
	reset(); n = 1; has_menu[0] = true; limit = 2;
	put(0, 900000, EV_SYN, SYN_DROPPED, 0); put(0, 900001, EV_KEY, PKHOT_BTN_SOUTH, 1);
	put(0, 900002, EV_SYN, SYN_REPORT, 0);
	run_loop();
	ck(pc_events == 0 && pc_resyncs >= 1,
	   "what follows SYN_DROPPED never reaches the port's pad; it is resynced instead");
	reset(); has_menu[0] = has_vol[1] = true; eof_device = 0;
	run_loop();
	ck(pc_gone == 1, "the joypad gone, the port's pad is told");
	headset_checks();
	pad_checks();
	menu_fb_checks();
	menu_waiting_checks();
	app_pause_checks();
	rumble_checks();
	wait_set_checks();
	printf("portkeys-flow: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
