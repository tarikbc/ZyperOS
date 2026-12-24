/* SPDX-License-Identifier: GPL-3.0-only */
/* See lid.h: the policy, and the kernel's half of a sleep. No SDL and no
 * device, so tools/lid-check.c holds all of it. */
#include "lid.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

lid_act lid_frame(lid_state *s, const lid_now *n)
{
	if (n->lid != LID_CLOSED) {
		/* A switch that went away shuts nothing either */
		s->wrong = false;
		if (!s->shut) return LID_ACT_NONE;
		memset(s, 0, sizeof *s);
		return LID_ACT_OPEN;
	}
	if (s->wrong) return LID_ACT_NONE;
	if (!s->shut) {
		memset(s, 0, sizeof *s);
		s->shut = true;
		return LID_ACT_SHUT;
	}
	if (n->key) {
		if (!s->keys || n->now - s->key_at > LID_LIT_MS) {
			s->keys = 0;
			s->keys_from = n->now;
		}
		s->keys++;
		s->key_at = n->now;
		if (s->keys >= LID_WRONG_KEYS && n->now - s->keys_from >= LID_WRONG_MS) {
			memset(s, 0, sizeof *s);
			s->wrong = true;
			return LID_ACT_WRONG;
		}
		if (s->lit) s->lit_at = n->now;
	}
	if (n->power) {
		s->lit = true;
		s->lit_at = n->now;
		return LID_ACT_LIGHT;
	}
	if (s->lit) {
		if (n->now - s->lit_at < LID_LIT_MS) return LID_ACT_NONE;
		s->lit = false;
		return LID_ACT_DARK;
	}
	if (n->stay) return LID_ACT_NONE;
	if (s->refused && n->now - s->refused_at < LID_RETRY_MS) return LID_ACT_NONE;
	return LID_ACT_SLEEP;
}

void lid_ended(lid_state *s, lid_end end, unsigned now)
{
	s->refused = end == LID_END_REFUSED;
	s->refused_at = now;
	if (end == LID_END_POWER) {
		s->lit = true;
		s->lit_at = now;
	}
}

lid_end lid_sleep_run(const lid_ops *o, void *ctx, unsigned *since)
{
	bool charged = false;
	int shorts = 0;

	for (;;) {
		unsigned off = o->off_s(ctx), gone, left, look;
		lid_slept r = { .count_before = -1, .count_after = -1 };
		bool charging = false;
		int pct = -1;

		/* Looked at before the first sleep too: a lid shut on a battery
		 * that is nearly empty */
		if (o->battery(ctx, &pct, &charging)) {
			/* The time starts as the charger comes out, not at the
			 * last look that saw it in */
			if (charging || charged) *since = o->clock_s(ctx);
			charged = charging;
			if (!charging && pct >= 0 && pct <= LID_LOW_PCT) return LID_END_LOW;
		}
		gone = o->clock_s(ctx) - *since;
		if (gone >= off) return LID_END_LONG;
		left = off - gone;
		look = charging && o->limited(ctx) ? LID_LOOK_LIMIT_S : LID_LOOK_S;
		o->sleep(ctx, left < look ? left : look, &r);
		if (o->woke) o->woke(ctx, &r);
		if (r.opened || o->lid(ctx) != LID_CLOSED) return LID_END_OPENED;
		if (r.power) return LID_END_POWER;
		/* The clock went off on the way down: what it was for is looked at */
		if (r.due) continue;
		if (!r.slept) return LID_END_REFUSED;
		/* The clock, a charger, or nothing that says its name: asleep again */
		shorts = r.ms < LID_SHORT_MS ? shorts + 1 : 0;
		if (shorts >= LID_SHORTS) return LID_END_REFUSED;
	}
}

/* ---- the kernel's half -------------------------------------------------------- */

/* CLOCK_BOOTTIME counts the time spent asleep; CLOCK_MONOTONIC may not */
unsigned lid_boot_ms(void)
{
	struct timespec ts;

#ifdef CLOCK_BOOTTIME
	if (clock_gettime(CLOCK_BOOTTIME, &ts) == 0)
#else
	if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
#endif
		return (unsigned)ts.tv_sec * 1000u + (unsigned)(ts.tv_nsec / 1000000L);
	return 0;
}

/* One word into <dir>/<file>: 0, or the errno */
static int put(const char *dir, const char *file, const char *word)
{
	char path[256];
	size_t n = strlen(word);
	ssize_t w;
	int fd, err;

	snprintf(path, sizeof path, "%s/%s", dir, file);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) return errno;
	w = write(fd, word, n);
	err = w == (ssize_t)n ? 0 : w < 0 ? errno : EIO;
	close(fd);
	return err;
}

/* <dir>/<file>'s first line; false when it cannot be read */
static bool get(const char *dir, const char *file, char *out, size_t n)
{
	char path[256];
	ssize_t got;
	int fd;

	snprintf(path, sizeof path, "%s/%s", dir, file);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return false;
	while ((got = read(fd, out, n - 1)) < 0 && errno == EINTR) { }
	close(fd);
	if (got <= 0) return false;
	out[got] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return true;
}

static int count_of(const char *dir)
{
	char v[32];

	return get(dir, "suspend_stats/success", v, sizeof v) ? atoi(v) : -1;
}

/* A wakeup source that is active now, named; false for none, or a kernel that
 * lists none */
static bool held_by(const char *dir, char *out, size_t n)
{
	char all[256], one[600], v[32];
	struct dirent *e;
	bool found = false;
	DIR *d;

	out[0] = '\0';
	snprintf(all, sizeof all, "%s/../class/wakeup", dir);
	if (!(d = opendir(all))) return false;
	while (!found && (e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		snprintf(one, sizeof one, "%s/%s", all, e->d_name);
		if (!get(one, "active_time_ms", v, sizeof v) || atoi(v) <= 0) continue;
		found = true;
		if (!get(one, "name", out, n)) snprintf(out, n, "%s", e->d_name);
	}
	closedir(d);
	return found;
}

bool lid_suspend(const char *dir, const lid_way *way, void *ctx, lid_slept *r)
{
	memset(r, 0, sizeof *r);
	r->count_before = r->count_after = -1;
	for (;;) {
		char wakes[32];
		unsigned held = 0;
		/* The kernel answers this once no wakeup is being handled, so a
		 * switch still in its debounce is waited for here; and one that
		 * never ends is not, or the launcher would hang in the read */
		bool counted;
		unsigned t0;

		while (held_by(dir, r->holder, sizeof r->holder)) {
			if (way->lid(ctx) != LID_CLOSED) {
				r->holder[0] = '\0';
				r->opened = true;
				r->err = 0;
				return false;
			}
			if (held >= LID_HOLD_MS) { r->err = EBUSY; return false; }
			usleep(20000);
			held += 20;
		}
		counted = get(dir, "wakeup_count", wakes, sizeof wakes);

		if (way->lid(ctx) != LID_CLOSED) {
			r->opened = true;
			r->err = 0;
			return false;
		}
		/* A press since: it is answered now, not laid to a later wake */
		if (way->power && way->power(ctx)) {
			r->power = true;
			r->err = 0;
			return false;
		}
		/* After the count is read: an alarm that goes off from here on
		 * is a wakeup the count does not have */
		if (way->arm && !way->arm(ctx)) {
			r->due = true;
			r->err = 0;
			return false;
		}
		if (counted) r->err = put(dir, "wakeup_count", wakes);
		if (!counted || !r->err) {
			r->count_before = count_of(dir);
			t0 = lid_boot_ms();
			r->err = put(dir, "state", "mem");
			r->ms = lid_boot_ms() - t0;
			if (!r->err) {
				r->count_after = count_of(dir);
				r->slept = true;
				r->power = way->power && way->power(ctx);
				return true;
			}
			/* EBUSY: a wakeup on the way down. The rest is a refusal */
			if (!counted || r->err != EBUSY) return false;
		}
		/* Something woke it since the look at the lid: look again */
		if (++r->races >= LID_RACES) return false;
	}
}

bool lid_alarm(const char *rtc, unsigned s)
{
	char v[24];

	/* A set alarm refuses a new one, so it is taken back first */
	if (put(rtc, "wakealarm", "0")) return false;
	if (!s) return true;
	snprintf(v, sizeof v, "+%u", s);
	return !put(rtc, "wakealarm", v);
}

bool lid_alarm_until(const char *rtc, unsigned until, bool *set)
{
	int left = (int)(until - lid_boot_ms());

	*set = false;
	if (left <= 0) return false;
	*set = lid_alarm(rtc, ((unsigned)left + 999u) / 1000u + 1u);
	return true;
}

bool lid_alarm_find(const char *dir, const char *name, char *out, size_t n)
{
	int i;

	for (i = 0; i < 8; i++) {
		char v[64];

		snprintf(out, n, "%s/rtc%d", dir, i);
		if (get(out, "name", v, sizeof v) && !strncmp(v, name, strlen(name))) return true;
	}
	out[0] = '\0';
	return false;
}

long lid_irqs(const char *path, const char *name)
{
	FILE *f = fopen(path, "re");
	char line[1024];
	size_t nn = strlen(name);
	long total = -1;

	if (!f) return -1;
	while (total < 0 && fgets(line, sizeof line, f)) {
		size_t len = strcspn(line, "\r\n");
		char *p;

		line[len] = '\0';
		if (len <= nn || strcmp(line + len - nn, name) || line[len - nn - 1] != ' ') continue;
		if (!(p = strchr(line, ':'))) continue;
		/* A column a processor, then the controller's name */
		for (p++, total = 0;;) {
			char *end;
			long v;

			while (*p == ' ') p++;
			if (!isdigit((unsigned char)*p)) break;
			v = strtol(p, &end, 10);
			if (*end != ' ') break;
			total += v;
			p = end;
		}
	}
	fclose(f);
	return total;
}
