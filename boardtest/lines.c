/* SPDX-License-Identifier: GPL-3.0-only */
/* The LEDs and free GPIO lines a test turns on and off: LED:<name> is the
 * kernel's LED, GPIO:<bank>:<line> a line no driver holds, taken through
 * sysfs and found by the bank's own label. The helper holds them, not the
 * script, and lets each go as it was after the undo, so a script that dies
 * leaves none on.
 *
 * A name is a script's word: it is read whole before it goes into a path,
 * and leads nowhere outside /sys/class/leds and /sys/class/gpio. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "boardtest.h"

#define HELD_MAX   32
#define NAME_MAX_B 80                  /* over the kernel's longest LED name */
#define VALUE_MAX  16
#define TRIG_MAX   64                  /* a trigger's name */
#define AGAIN_MS   1000                /* a held LED is written again */

typedef struct {
	char name[NAME_MAX_B];
	int gpio;                          /* its number; -1: an LED */
	bool on;
	char was[VALUE_MAX];               /* an LED's brightness before */
	char trigger[TRIG_MAX];            /* and its trigger; "": none */
} line;

static line held[HELD_MAX];
static int nheld;
static long long again = -1;
static bt_run *run;

void lines_start(bt_run *r)
{
	run = r;
}

static const char *sys_root(void)
{
#ifdef ZT_HOST
	const char *tree = getenv("ZT_SYS");

	if (tree) return tree;
#endif
	return "/sys";
}

static void sys_path(char out[PATH_MAX], const char *under, const char *name, const char *file)
{
	snprintf(out, PATH_MAX, "%s/class/%s/%s%s%s", sys_root(), under, name, *file ? "/" : "", file);
}

#ifdef ZT_HOST
/* The check's tree is files: each write is noted in its order, and a line's
 * folder comes and goes as the kernel's does */
static void as_the_kernel(const char *path, const char *value)
{
	char other[PATH_MAX];
	const char *file = strrchr(path, '/') + 1;
	FILE *f;

	snprintf(other, sizeof other, "%s/writes", sys_root());
	f = fopen(other, "ae");
	if (!f) abort();
	fprintf(f, "%s %s\n", path + strlen(sys_root()) + 1, value);
	if (fclose(f)) abort();

	if (!strcmp(file, "export")) {
		snprintf(other, sizeof other, "%s/class/gpio/gpio%s", sys_root(), value);
		if (mkdir(other, 0700)) abort();
		strcat(other, "/direction");
		f = fopen(other, "we");
		if (!f || fclose(f)) abort();
	} else if (!strcmp(file, "unexport")) {
		snprintf(other, sizeof other, "%s/class/gpio/gpio%s/direction", sys_root(), value);
		if (unlink(other)) abort();
		*strrchr(other, '/') = 0;
		if (rmdir(other)) abort();
	}
}
#endif

/* One write to a file that is there, as sysfs takes it */
static bool write_sys(const char *path, const char *value)
{
	int fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC), err;
	bool ok;

	if (fd < 0) return false;
	ok = bt_write(fd, value, strlen(value));
	err = errno;
	if (close(fd)) return false;
	errno = err;
#ifdef ZT_HOST
	if (ok) as_the_kernel(path, value);
#endif
	return ok;
}

/* The first line of a file */
static bool read_sys(const char *path, char out[VALUE_MAX])
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return false;
	n = read(fd, out, VALUE_MAX - 1);
	close(fd);
	if (n <= 0) return false;
	out[n] = 0;
	out[strcspn(out, "\n")] = 0;
	return true;
}

/* The trigger an LED has is the name in [] of its list, which is longer than
 * a page on some kernels: read to its end. "" with no list or [none] */
static bool read_trigger(const char *path, char out[TRIG_MAX])
{
	FILE *f = fopen(path, "re");
	bool in = false, found = false, ok;
	size_t n = 0;
	int c, err;

	out[0] = 0;
	if (!f) return errno == ENOENT;
	while ((c = getc(f)) != EOF) {
		if (found) continue;
		if (c == '[') {
			in = true;
			n = 0;
		} else if (in && c == ']') {
			in = false;
			found = true;
		} else if (in) {
			if (n == TRIG_MAX - 1) break;
			out[n++] = (char)c;
		}
	}
	/* Left before its end: a name longer than any trigger's */
	ok = c == EOF && !ferror(f);
	err = ferror(f) ? errno : ENAMETOOLONG;
	fclose(f);
	out[found && ok ? n : 0] = 0;
	if (!strcmp(out, "none")) out[0] = 0;
	errno = err;
	return ok;
}

/* A number at *s, written one way only: no sign, no zero before it */
static bool number(const char **s, unsigned max, unsigned *out)
{
	const char *p = *s;
	unsigned v;

	if (*p < '0' || *p > '9') return false;
	v = (unsigned)(*p++ - '0');
	while (v && *p >= '0' && *p <= '9') {
		v = v * 10 + (unsigned)(*p++ - '0');
		if (v > max) return false;
	}
	*s = p;
	*out = v;
	return true;
}

/* The first number of a bank's lines, by the bank's own label */
static bool bank_base(unsigned bank, unsigned *base)
{
	char dir[PATH_MAX], path[PATH_MAX], label[VALUE_MAX], value[VALUE_MAX], want[VALUE_MAX];
	struct dirent *e;
	bool found = false;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/class/gpio", sys_root());
	snprintf(want, sizeof want, "gpio%u", bank);
	d = opendir(dir);
	if (!d) return false;
	while (!found && (e = readdir(d))) {
		const char *p = value;

		if (strncmp(e->d_name, "gpiochip", 8)) continue;
		sys_path(path, "gpio", e->d_name, "label");
		if (!read_sys(path, label) || strcmp(label, want)) continue;
		sys_path(path, "gpio", e->d_name, "base");
		found = read_sys(path, value) && number(&p, 1u << 20, base) && !*p;
	}
	closedir(d);
	return found;
}

static void say(const char *name, const char *why)
{
	char text[NAME_MAX_B + BT_ERROR_MAX];

	snprintf(text, sizeof text, "%s: %s\n", name, why);
	bt_log(run, text);
}

static bool put(const line *l, bool on)
{
	char path[PATH_MAX], n[VALUE_MAX];

	if (l->gpio < 0) {
		sys_path(path, "leds", l->name + 4, "brightness");
		return write_sys(path, on ? "1" : "0");
	}
	snprintf(n, sizeof n, "gpio%d", l->gpio);
	sys_path(path, "gpio", n, "direction");
	return write_sys(path, on ? "high" : "low");
}

/* A trigger writes the LED over what a test sets, and a 0 takes it off for
 * good: it is taken off here and put back when the LED is let go */
static void take_trigger(line *l)
{
	char path[PATH_MAX], why[BT_ERROR_MAX];

	sys_path(path, "leds", l->name + 4, "trigger");
	if (!read_trigger(path, l->trigger)) {
		snprintf(why, sizeof why, "its trigger cannot be read: %s", strerror(errno));
		say(l->name, why);
	} else if (l->trigger[0] && !write_sys(path, "none")) {
		snprintf(why, sizeof why, "its trigger was not taken off: %s", strerror(errno));
		say(l->name, why);
	}
}

/* After the brightness: setting it takes the trigger off again */
static void put_trigger(const line *l)
{
	char path[PATH_MAX], why[BT_ERROR_MAX];

	sys_path(path, "leds", l->name + 4, "trigger");
	if (write_sys(path, l->trigger)) return;
	snprintf(why, sizeof why, "its trigger was not put back: %s", strerror(errno));
	say(l->name, why);
}

/* A line let go as it was found. All of it is tried, and what fails is the
 * run's error: it may be on still */
static void let_go(const line *l)
{
	char path[PATH_MAX], n[VALUE_MAX];
	bool ok;

	if (l->gpio < 0) {
		sys_path(path, "leds", l->name + 4, "brightness");
		if (!write_sys(path, l->was)) bt_fail(run, "%s was not let go: %s", l->name, strerror(errno));
		if (l->trigger[0]) put_trigger(l);
		return;
	}
	ok = put(l, false);
	if (!ok) bt_fail(run, "%s was not turned off: %s", l->name, strerror(errno));
	snprintf(n, sizeof n, "gpio%d", l->gpio);
	sys_path(path, "gpio", n, "direction");
	if (!write_sys(path, "in")) bt_fail(run, "%s was not let go: %s", l->name, strerror(errno));
	snprintf(n, sizeof n, "%d", l->gpio);
	sys_path(path, "gpio", "unexport", "");
	if (!write_sys(path, n)) bt_fail(run, "%s was not let go: %s", l->name, strerror(errno));
}

/* An LED: its name is one folder's under /sys/class/leds, and what its
 * brightness and trigger are now is kept */
static bool take_led(line *l, const char *led)
{
	char path[PATH_MAX];

	if (!*led || strchr(led, '/') || !strcmp(led, ".") || !strcmp(led, "..")) {
		say(l->name, "not an LED's name");
		return false;
	}
	l->gpio = -1;
	sys_path(path, "leds", led, "brightness");
	if (!read_sys(path, l->was)) {
		say(l->name, "no such LED");
		return false;
	}
	take_trigger(l);
	return true;
}

/* A line, exported by this helper: one that is exported already is another
 * program's, and one a driver holds the kernel refuses */
static bool take_gpio(line *l, const char *s)
{
	char path[PATH_MAX], n[VALUE_MAX];
	unsigned bank, offset, base;
	struct stat st;

	if (!number(&s, 999, &bank) || *s++ != ':' || !number(&s, 31, &offset) || *s) {
		say(l->name, "not a line's name");
		return false;
	}
	if (!bank_base(bank, &base)) {
		say(l->name, "no such bank");
		return false;
	}
	l->gpio = (int)(base + offset);
	snprintf(n, sizeof n, "gpio%d", l->gpio);
	sys_path(path, "gpio", n, "");
	if (!stat(path, &st) || errno != ENOENT) {
		say(l->name, "in use already");
		return false;
	}
	snprintf(n, sizeof n, "%d", l->gpio);
	sys_path(path, "gpio", "export", "");
	if (!write_sys(path, n)) {
		say(l->name, strerror(errno));
		return false;
	}
	return true;
}

bool lines_set(const char *name, bool on)
{
	line *l;
	bool taken = false;
	int i;

	if (strlen(name) >= NAME_MAX_B || !zt_text_ok(name, strlen(name))) {
		bt_log(run, "not a line's name\n");
		return false;
	}
	for (i = 0; i < nheld && strcmp(held[i].name, name); i++)
		;
	l = &held[i];
	if (i == nheld) {
		if (nheld == HELD_MAX) {
			say(name, "too many lines at once");
			return false;
		}
		memset(l, 0, sizeof *l);
		strcpy(l->name, name);
		if (!strncmp(name, "LED:", 4)) taken = take_led(l, l->name + 4);
		else if (!strncmp(name, "GPIO:", 5)) taken = take_gpio(l, name + 5);
		else say(name, "not a line's name");
		if (!taken) return false;
		nheld++;
	}
	if (!put(l, on)) {
		say(name, strerror(errno));
		/* One that does not take its first word is not kept */
		if (taken) {
			let_go(l);
			nheld--;
		}
		return false;
	}
	l->on = on;
	return true;
}

void lines_release(void)
{
	while (nheld) let_go(&held[--nheld]);
}

/* The battery's gauge writes the red LED too, so an LED that is held on is
 * written again each second */
long long lines_tick(long long now)
{
	bool any = false, due = again >= 0 && now >= again;
	int i;

	for (i = 0; i < nheld; i++) {
		if (held[i].gpio >= 0 || !held[i].on) continue;
		if (due && !put(&held[i], true)) {
			held[i].on = false;
			bt_fail(run, "%s: %s", held[i].name, strerror(errno));
			continue;
		}
		any = true;
	}
	if (!any) again = -1;
	else if (due || again < 0) again = now + AGAIN_MS;
	return again;
}
