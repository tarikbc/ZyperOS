/* SPDX-License-Identifier: GPL-3.0-only */
/* The LEDs and free GPIO lines a test turns on and off: LED:<name> is the
 * kernel's LED, GPIO:<bank>:<line> a line no driver holds, taken through
 * sysfs and found by the bank's own label. The helper holds them, not the
 * script, and lets each go as it was after the undo, so a script that dies
 * leaves none on.
 *
 * A pin that a driver uses for something else (an SD card, a UART) can be
 * exported all the same where the pin controller is not strict, as Rockchip's
 * is not, and letting it go does not give the driver its pin back. So the pin
 * controller is asked before an export, and with no clear answer the line is
 * not taken.
 *
 * What is held is in the run folder's file "held" too, from before it is
 * changed until it is let go: a helper that was killed lets nothing go, and
 * one that can be let go no more may be the next time, so each run tries what
 * is there, once, before it starts. A line each, with tabs:
 *
 *   LED:<name>  its brightness before  its trigger before, or nothing
 *   GPIO:<bank>:<line>  its number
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
#define NUMBER_MAX (1u << 20)          /* of a GPIO or a pin */
#define AGAIN_MS   1000                /* a held LED is written again */

typedef struct {
	char name[NAME_MAX_B];
	int gpio;                          /* its number; -1: an LED */
	bool on;
	bool kept;                         /* an LED: written again as it is held */
	char was[VALUE_MAX];               /* an LED's brightness before */
	char trigger[TRIG_MAX];            /* and its trigger; "": none */
} line;

static line held[HELD_MAX];
static int nheld;
static line stuck[HELD_MAX];           /* could not be let go; HELD_MAX with the held */
static int nstuck;
static bool recovering;                /* an earlier run's: no fault of this one */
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
/* The writes the check's tree says the kernel refuses, a line each */
static bool refused(const char *path, const char *value)
{
	char list[PATH_MAX], line_[PATH_MAX], want[PATH_MAX];
	bool found = false;
	FILE *f;

	snprintf(list, sizeof list, "%s/refuse", sys_root());
	f = fopen(list, "re");
	if (!f) return false;
	snprintf(want, sizeof want, "%s %s\n", path + strlen(sys_root()) + 1, value);
	while (!found && fgets(line_, sizeof line_, f)) found = !strcmp(line_, want);
	fclose(f);
	return found;
}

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

	if (!strcmp(file, "trigger")) {
		/* The list again, with the one now set in [] */
		f = fopen(path, "we");
		if (!f || fprintf(f, "[%s]\n", value) < 0 || fclose(f)) abort();
	} else if (!strcmp(file, "export")) {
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
	int fd, err;
	bool ok;

#ifdef ZT_HOST
	if (refused(path, value)) {
		errno = EINVAL;
		return false;
	}
#endif
	fd = open(path, O_WRONLY | O_CLOEXEC);
	if (fd < 0) return false;
	ok = bt_write(fd, value, strlen(value));
#ifdef ZT_HOST
	/* A file of the check's tree keeps the rest of a longer word. It is cut
	 * after the write: one of /sys is never empty for who reads it */
	if (ok && ftruncate(fd, (off_t)strlen(value))) ok = false;
#endif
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

static void note_line(FILE *f, const line *l)
{
	if (l->gpio < 0) fprintf(f, "%s\t%s\t%s\n", l->name, l->was, l->trigger);
	else fprintf(f, "%s\t%d\n", l->name, l->gpio);
}

/* What the first n of held are, and all that are stuck, for the run after
 * this one */
static bool note_held(int n)
{
	char path[BT_PATH_MAX], tmp[BT_PATH_MAX];
	bool ok;
	FILE *f;
	int i;

	bt_path(run, "held", path);
	bt_path(run, "held.new", tmp);
	if (!n && !nstuck) {
		if (!unlink(path) || errno == ENOENT) return true;
		bt_fail(run, "the note of the lines: %s", strerror(errno));
		return false;
	}
	f = fopen(tmp, "we");
	for (i = 0; f && i < nstuck; i++) note_line(f, &stuck[i]);
	for (i = 0; f && i < n; i++) note_line(f, &held[i]);
	ok = f && !ferror(f);
	if (f && fclose(f)) ok = false;
	ok = ok && !rename(tmp, path);
	if (!ok) bt_fail(run, "the note of the lines: %s", strerror(errno));
	return ok;
}

/* The trigger an LED has is the name in [] of its list, which is longer than
 * a page on some kernels: read to its end. "" with no list or [none]; false
 * for a list that cannot be read or names none */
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
	ok = c == EOF && !ferror(f) && found && n;
	err = ferror(f) ? errno : EINVAL;
	fclose(f);
	out[ok ? n : 0] = 0;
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

/* A bank's first number and how many lines it has, by the bank's own label */
static bool bank_find(unsigned bank, unsigned *base, unsigned *ngpio)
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
		if (!read_sys(path, value) || !number(&p, NUMBER_MAX, base) || *p) continue;
		p = value;
		sys_path(path, "gpio", e->d_name, "ngpio");
		found = read_sys(path, value) && number(&p, NUMBER_MAX, ngpio) && !*p;
	}
	closedir(d);
	return found;
}

/* ---- the pin controller (drivers/pinctrl/core.c and pinmux.c) ---- */

static bool skip(const char **s, const char *words)
{
	size_t n = strlen(words);

	if (strncmp(*s, words, n)) return false;
	*s += n;
	return true;
}

/* The next line of f without its newline */
static bool next_line(FILE *f, char **text, size_t *cap)
{
	if (getline(text, cap, f) < 0) return false;
	(*text)[strcspn(*text, "\n")] = 0;
	return true;
}

/* A line of gpio-ranges: "N: NAME GPIOS [a - b] PINS [c - d]", or PINS
 * {c, d, ...} with one for each GPIO. false for any other form; *pin is left
 * alone when gpio is not in the range */
static bool range_line(const char *s, unsigned gpio, long *pin)
{
	const char *p = strstr(s, " GPIOS [");
	unsigned id, from, to, first, last, one, i;

	if (!number(&s, NUMBER_MAX, &id) || !skip(&s, ": ") || !p) return false;
	p += strlen(" GPIOS [");
	if (!number(&p, NUMBER_MAX, &from) || !skip(&p, " - ") || !number(&p, NUMBER_MAX, &to) ||
	    !skip(&p, "] PINS ") || to < from)
		return false;
	if (skip(&p, "[")) {
		if (!number(&p, NUMBER_MAX, &first) || !skip(&p, " - ") || !number(&p, NUMBER_MAX, &last) ||
		    strcmp(p, "]") || last - first != to - from)
			return false;
		if (gpio >= from && gpio <= to) *pin = (long)(first + (gpio - from));
		return true;
	}
	if (!skip(&p, "{")) return false;
	for (i = 0; i <= to - from; i++) {
		if ((i && !skip(&p, ", ")) || !number(&p, NUMBER_MAX, &one)) return false;
		if (gpio == from + i) *pin = (long)one;
	}
	return !strcmp(p, "}");
}

/* The owners a pin's line can name: a strict controller's one, or the mux's
 * and the GPIO's. 1 free, 0 taken, -1 a form not known */
static int owners(const char *s, bool strict)
{
	const char *gpio;

	if (strict) {
		if (!strcmp(s, "UNCLAIMED")) return 1;
		return skip(&s, "device ") || skip(&s, "GPIO ") ? 0 : -1;
	}
	if (!strcmp(s, "(MUX UNCLAIMED) (GPIO UNCLAIMED)")) return 1;
	gpio = s;
	if (!skip(&gpio, "(MUX UNCLAIMED) ")) {
		gpio = strchr(s, ' ');
		if (*s == '(' || !gpio) return -1;
		gpio++;
		if (skip(&gpio, "(GPIO UNCLAIMED)")) return !*gpio || *gpio == ' ' ? 0 : -1;
	}
	/* A GPIO's owner is its range's name and its number */
	return memchr(gpio, ':', strcspn(gpio, " ")) ? 0 : -1;
}

/* Whether nothing owns the pin in the controller's pinmux-pins; when not,
 * why */
static bool pin_free(const char *path, unsigned pin, char why[BT_ERROR_MAX])
{
	FILE *f = fopen(path, "re");
	char *text = NULL;
	size_t cap = 0;
	int strict = -1;
	bool free_ = false;

	if (!f) {
		snprintf(why, BT_ERROR_MAX, "pinmux-pins: %s", strerror(errno));
		return false;
	}
	snprintf(why, BT_ERROR_MAX, "pinmux-pins does not list pin %u", pin);
	while (next_line(f, &text, &cap)) {
		const char *p = text;
		unsigned n;
		int owned;

		if (!strcmp(p, "Format: pin (name): mux_owner|gpio_owner (strict) hog?")) strict = 1;
		else if (!strcmp(p, "Format: pin (name): mux_owner gpio_owner hog?")) strict = 0;
		if (!skip(&p, "pin ") || !number(&p, NUMBER_MAX, &n) || n != pin || !skip(&p, " (")) continue;
		p = strstr(p, "): ");
		owned = p && strict >= 0 ? owners(p + 3, strict) : -1;
		free_ = owned == 1;
		if (owned == 0) snprintf(why, BT_ERROR_MAX, "pin %u is taken: %.100s", pin, p + 3);
		else if (owned < 0) snprintf(why, BT_ERROR_MAX, "pin %u: pinmux-pins has a form not known", pin);
		break;
	}
	free(text);
	fclose(f);
	return free_;
}

/* Asks each pin controller that has the GPIO in a range; true when at least
 * one has and none of them has an owner for its pin */
static bool nothing_owns(unsigned gpio, char why[BT_ERROR_MAX])
{
	/* path: dir, a controller's name and a file's */
	char dir[PATH_MAX], path[PATH_MAX + NAME_MAX + 16];
	bool asked = false, ok = true;
	char *text = NULL;
	struct dirent *e;
	size_t cap = 0;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/kernel/debug/pinctrl", sys_root());
	d = opendir(dir);
	if (!d) {
		snprintf(why, BT_ERROR_MAX, "no pin controller to ask: %s", strerror(errno));
		return false;
	}
	while (ok && (e = readdir(d))) {
		long pin = -1;
		FILE *f;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "%s/%s/gpio-ranges", dir, e->d_name);
		f = fopen(path, "re");
		if (!f) {
			/* The files beside the controllers' folders */
			if (errno == ENOENT || errno == ENOTDIR) continue;
			snprintf(why, BT_ERROR_MAX, "gpio-ranges: %s", strerror(errno));
			ok = false;
			break;
		}
		while (ok && next_line(f, &text, &cap)) {
			long found = -1;

			if (!*text || !strcmp(text, "GPIO ranges handled:")) continue;
			if (!range_line(text, gpio, &found)) {
				snprintf(why, BT_ERROR_MAX, "gpio-ranges has a form not known");
				ok = false;
			} else if (found >= 0) {
				pin = found;
				snprintf(path, sizeof path, "%s/%s/pinmux-pins", dir, e->d_name);
				asked = true;
				ok = pin_free(path, (unsigned)pin, why);
			}
		}
		fclose(f);
	}
	free(text);
	closedir(d);
	if (ok && !asked) snprintf(why, BT_ERROR_MAX, "no pin controller has gpio %u in a range", gpio);
	return ok && asked;
}

static void say(const char *name, const char *why)
{
	char text[NAME_MAX_B + BT_ERROR_MAX + 4];

	snprintf(text, sizeof text, "%.*s: %s\n", NAME_MAX_B - 1, name, why);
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
 * good: it is taken off here and put back when the LED is let go. One that
 * cannot be read could not be put back: the LED is not taken. l is the one
 * after the last held */
static bool take_trigger(line *l)
{
	char path[PATH_MAX], why[BT_ERROR_MAX];

	sys_path(path, "leds", l->name + 4, "trigger");
	if (!read_trigger(path, l->trigger)) {
		snprintf(why, sizeof why, "its trigger cannot be read: %s", strerror(errno));
		say(l->name, why);
		return false;
	}
	if (!note_held(nheld + 1)) return false;
	if (l->trigger[0] && !write_sys(path, "none")) {
		snprintf(why, sizeof why, "its trigger was not taken off: %s", strerror(errno));
		say(l->name, why);
		return false;
	}
	return true;
}

static bool put_trigger(const line *l)
{
	char path[PATH_MAX];

	sys_path(path, "leds", l->name + 4, "trigger");
	return write_sys(path, l->trigger);
}

static bool put_was(const line *l)
{
	char path[PATH_MAX];

	sys_path(path, "leds", l->name + 4, "brightness");
	return write_sys(path, l->was);
}

static bool unexport(const line *l)
{
	char path[PATH_MAX], n[VALUE_MAX];

	snprintf(n, sizeof n, "%d", l->gpio);
	sys_path(path, "gpio", "unexport", "");
	return write_sys(path, n);
}

/* Whether a line that was noted is there: one not yet exported, or let go,
 * has no folder, and an LED may have gone with its device */
static bool is_there(const line *l)
{
	char path[PATH_MAX], n[VALUE_MAX];
	struct stat st;

	if (l->gpio < 0) {
		sys_path(path, "leds", l->name + 4, "brightness");
	} else {
		snprintf(n, sizeof n, "gpio%d", l->gpio);
		sys_path(path, "gpio", n, "");
	}
	return !stat(path, &st);
}

/* The run's error, as the line may be on still. For an earlier run's it is
 * only said. Either way a restart is what puts it back */
static void not_let_go(const line *l, const char *what)
{
	char why[BT_ERROR_MAX];

	snprintf(why, sizeof why, "%s: %s", what, strerror(errno));
	bt_need_restart(run);
	if (recovering) say(l->name, why);
	else bt_fail(run, "%s %s", l->name, why);
}

/* A line let go as it was found. All of it is tried; false when it is not
 * all as it was */
static bool let_go(const line *l)
{
	char path[PATH_MAX], n[VALUE_MAX], why[BT_ERROR_MAX];
	bool ok = true;

	if (l->gpio < 0) {
		if (!put_was(l)) {
			not_let_go(l, "was not let go");
			ok = false;
		}
		/* After the brightness: setting that takes a trigger off again */
		if (l->trigger[0] && !put_trigger(l)) {
			snprintf(why, sizeof why, "its trigger was not put back: %s", strerror(errno));
			say(l->name, why);
			bt_need_restart(run);
			ok = false;
		}
		return ok;
	}
	if (!put(l, false)) not_let_go(l, "was not turned off");
	snprintf(n, sizeof n, "gpio%d", l->gpio);
	sys_path(path, "gpio", n, "direction");
	if (!write_sys(path, "in")) not_let_go(l, "was not let go");
	if (!unexport(l)) not_let_go(l, "was not let go");
	/* Once it is no longer exported there is nothing left to try */
	return !is_there(l);
}

/* All that are held, the last first. What cannot be let go is kept for the
 * next run */
static void let_go_all(void)
{
	while (nheld) {
		line l = held[--nheld];

		if (!let_go(&l)) stuck[nstuck++] = l;
	}
	note_held(0);
}

/* A line that was taken and refused its first write: what the taking changed
 * is put back; false when it is not. A line's direction is as it was; an LED was changed only when
 * it had a trigger */
static bool put_back(const line *l)
{
	bool ok = true;

	if (l->gpio >= 0) {
		ok = unexport(l);
		if (!ok) not_let_go(l, "was not let go");
	} else if (l->trigger[0]) {
		if (!put_was(l)) {
			not_let_go(l, "was not let go");
			ok = false;
		}
		if (!put_trigger(l)) {
			not_let_go(l, "was not let go");
			ok = false;
		}
	}
	return ok;
}

/* One folder's name under /sys/class/leds */
static bool led_name(const char *led)
{
	return *led && !strchr(led, '/') && strcmp(led, ".") && strcmp(led, "..");
}

/* An LED: its name is one folder's under /sys/class/leds, and what its
 * brightness and trigger are now is kept */
static bool take_led(line *l, const char *led)
{
	char path[PATH_MAX];

	if (!led_name(led)) {
		say(l->name, "not an LED's name");
		return false;
	}
	l->gpio = -1;
	sys_path(path, "leds", led, "brightness");
	if (!read_sys(path, l->was)) {
		say(l->name, "no such LED");
		return false;
	}
	return take_trigger(l);
}

/* The number of <bank>:<line>; -1 and why when there is none */
static int gpio_number(const char *s, const char **why)
{
	unsigned bank, offset, base, ngpio;

	*why = "not a line's name";
	if (!number(&s, 999, &bank) || *s++ != ':' || !number(&s, 31, &offset) || *s) return -1;
	*why = "no such bank";
	if (!bank_find(bank, &base, &ngpio)) return -1;
	*why = "no such line in its bank";
	return offset < ngpio ? (int)(base + offset) : -1;
}

/* A line, exported by this helper: one that is exported already is another
 * program's, and one a driver holds the kernel refuses */
static bool take_gpio(line *l, const char *s)
{
	char path[PATH_MAX], n[VALUE_MAX], why[BT_ERROR_MAX];
	const char *not_one;
	struct stat st;

	l->gpio = gpio_number(s, &not_one);
	if (l->gpio < 0) {
		say(l->name, not_one);
		return false;
	}
	snprintf(n, sizeof n, "gpio%d", l->gpio);
	sys_path(path, "gpio", n, "");
	if (!stat(path, &st) || errno != ENOENT) {
		say(l->name, "in use already");
		return false;
	}
	if (!nothing_owns((unsigned)l->gpio, why)) {
		say(l->name, why);
		return false;
	}
	if (!note_held(nheld + 1)) return false;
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
	for (i = 0; i < nstuck; i++)
		if (!strcmp(stuck[i].name, name)) {
			say(name, "not taken: it could not be let go before");
			return false;
		}
	for (i = 0; i < nheld && strcmp(held[i].name, name); i++)
		;
	l = &held[i];
	if (i == nheld) {
		if (nheld + nstuck == HELD_MAX) {
			say(name, "too many lines at once");
			return false;
		}
		memset(l, 0, sizeof *l);
		strcpy(l->name, name);
		if (!strncmp(name, "LED:", 4)) taken = take_led(l, l->name + 4);
		else if (!strncmp(name, "GPIO:", 5)) taken = take_gpio(l, name + 5);
		else say(name, "not a line's name");
		if (!taken) {
			note_held(nheld);
			return false;
		}
		nheld++;
	}
	if (!put(l, on)) {
		say(name, strerror(errno));
		/* One that does not take its first word is not kept */
		if (taken) {
			nheld--;
			if (!put_back(l)) stuck[nstuck++] = *l;
			note_held(nheld);
		}
		return false;
	}
	l->on = on;
	l->kept = l->gpio < 0;
	return true;
}

void lines_release(void)
{
	if (nheld) let_go_all();
}

/* A line of the file held, checked as a script's word is */
static bool read_held(char *text, line *l)
{
	char *was = strchr(text, '\t'), *trigger;
	const char *p, *why;
	unsigned v;

	if (!was) return false;
	*was++ = 0;
	if (strlen(text) >= NAME_MAX_B || !zt_text_ok(text, strlen(text)) || !zt_text_ok(was, strcspn(was, "\t"))) return false;
	memset(l, 0, sizeof *l);
	strcpy(l->name, text);
	p = was;
	if (!strncmp(text, "GPIO:", 5)) {
		l->gpio = gpio_number(text + 5, &why);
		return l->gpio >= 0 && number(&p, NUMBER_MAX, &v) && !*p && v == (unsigned)l->gpio;
	}
	trigger = strchr(was, '\t');
	if (strncmp(text, "LED:", 4) || !led_name(text + 4) || !trigger) return false;
	*trigger++ = 0;
	if (!number(&p, NUMBER_MAX, &v) || *p || strlen(was) >= VALUE_MAX) return false;
	if (strlen(trigger) >= TRIG_MAX || !zt_text_ok(trigger, strlen(trigger)) || strchr(trigger, ' ')) return false;
	l->gpio = -1;
	strcpy(l->was, was);
	strcpy(l->trigger, trigger);
	return true;
}

bool lines_recover(char *err, size_t errn)
{
	char path[BT_PATH_MAX], *text = NULL;
	size_t cap = 0;
	FILE *f;

	bt_path(run, "held", path);
	f = fopen(path, "re");
	if (!f && errno == ENOENT) return true;
	while (f && nheld < HELD_MAX && next_line(f, &text, &cap)) {
		if (!read_held(text, &held[nheld])) fprintf(stderr, "zyperos-tests: a line of %s is not one\n", path);
		else if (is_there(&held[nheld])) nheld++;
	}
	if (!f || ferror(f)) bt_fail(run, "the last test's lines: %s", strerror(errno));
	if (f) fclose(f);
	free(text);
	recovering = true;
	if (run->end == BT_RUNNING) let_go_all();
	recovering = false;
	if (run->end == BT_RUNNING) return true;
	snprintf(err, errn, "%s", run->error);
	return false;
}

void lines_say_stuck(void)
{
	int i;

	for (i = 0; i < nstuck; i++) say(stuck[i].name, "an earlier test's, and it still cannot be let go");
}

/* The battery's gauge writes the red LED too, and the blue one, so a held LED
 * is written again each second, on or off. One that cannot be fails the run,
 * is not written again, and the wait ends at once: now is what is due */
long long lines_tick(long long now)
{
	bool any = false, failed = false, due = again >= 0 && now >= again;
	int i;

	for (i = 0; i < nheld; i++) {
		if (!held[i].kept) continue;
		if (due && !put(&held[i], held[i].on)) {
			held[i].kept = false;
			failed = true;
			bt_fail(run, "%s: %s", held[i].name, strerror(errno));
			continue;
		}
		any = true;
	}
	if (!any) again = -1;
	else if (due || again < 0) again = now + AGAIN_MS;
	return failed ? now : again;
}
