/* SPDX-License-Identifier: GPL-3.0-only */
/* See usbpower.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "usbpower.h"
#include "atomic.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* fed='s word (usbpower.h); one this launcher does not know is untold, so a
 * newer usbrole's word never stops the question */
static int fed_of(const char *w)
{
	/* in USBPOWER_FED_* order */
	static const char *const words[] = { "-", "no", "wait", "computer", "handheld" };

	for (int i = 0; i < (int)(sizeof words / sizeof words[0]); i++)
		if (!strcmp(w, words[i])) return i;
	return USBPOWER_FED_UNTOLD;
}

/* there='s, the same way */
static int there_of(const char *w)
{
	/* in USBPOWER_THERE_* order */
	static const char *const ends[] = { "-", "nothing", "computer", "charger" };

	for (int i = 0; i < (int)(sizeof ends / sizeof ends[0]); i++)
		if (!strcmp(w, ends[i])) return i;
	return USBPOWER_THERE_UNTOLD;
}

bool usbpower_parse(const char *text, usb_power *o)
{
	char role[16] = "", fed[16] = "-", there[16] = "-";
	int ask = 0, computer = 0, automatic = 0, paused = 0, got;

	memset(o, 0, sizeof *o);
	if (!text)
		return false;
	o->contact = -1;
	got = sscanf(text, "plug=%u ask=%d pin=%d vbus=%d computer=%d role=%15s auto=%d paused=%d fed=%15s there=%15s contact=%d",
	             &o->plug, &ask, &o->pin, &o->vbus, &computer, role, &automatic, &paused, fed, there, &o->contact);
	if (got < 7 || got > 11)
		return false;
	if (strcmp(role, "host") && strcmp(role, "device"))
		return false;
	o->ask = ask == 1;
	o->computer = computer == 1;
	o->automatic = automatic == 1;
	o->paused = paused == 1;
	o->host = !strcmp(role, "host");
	o->fed = fed_of(fed);
	o->there = there_of(there);
	o->known = true;
	return true;
}

bool usbpower_read(const char *dir, usb_power *o)
{
	char path[256], text[160];
	ssize_t got;
	int fd;

	memset(o, 0, sizeof *o);
	snprintf(path, sizeof path, "%s/state", dir);
	if ((fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0) return false;
	got = read(fd, text, sizeof text - 1);
	close(fd);
	if (got <= 0) return false;
	text[got] = '\0';
	return usbpower_parse(text, o);
}

bool usbpower_request(const char *dir, unsigned plug)
{
	char tmp[256], path[256], text[16];
	int fd, n;
	bool ok;

	snprintf(tmp, sizeof tmp, "%s/host.new", dir);
	snprintf(path, sizeof path, "%s/host", dir);
	n = snprintf(text, sizeof text, "%u\n", plug);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0)
		return false;
	ok = write(fd, text, (size_t)n) == n;
	close(fd);
	if (!ok || rename(tmp, path) < 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

bool usbpower_demand(const char *dir, bool on)
{
	char tmp[256], path[256];
	const char *text = on ? "on\n" : "off\n";
	int fd;
	bool ok;

	snprintf(tmp, sizeof tmp, "%s/host.new", dir);
	snprintf(path, sizeof path, "%s/host", dir);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0)
		return false;
	ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text);
	close(fd);
	if (!ok || rename(tmp, path) < 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

bool usbpower_store(const char *path, const usb_power *p, bool *last)
{
	if (!p->known) return true;
	bool keep = p->host && !p->computer;
	if (last && *last == keep) return true;
	if (last) *last = keep;
	if (!keep) return unlink(path) == 0 || errno == ENOENT;

	FILE *f = atomic_open(path, 0600);
	if (!f) return false;
	if (fprintf(f, "accessory plug %u\n", p->plug) < 0) {
		atomic_abort(f, path);
		return false;
	}
	return atomic_commit(f, path);
}

bool usbpower_resume(const usb_power *p, bool kept, unsigned since_start_ms)
{
	return kept && p->known && p->ask && p->plug == 1 && p->pin == 1 && p->vbus == 0 &&
	       !p->computer && !p->automatic && since_start_ms < USBPOWER_RESUME_MS;
}

int usbpower_kept_step(usbpower_kept *k, const usb_power *p, bool seen, unsigned since_start_ms)
{
	if (!k->kept) return USBPOWER_KEPT_NOTHING;
	if (!k->asked) {
		if (since_start_ms >= USBPOWER_RESUME_MS || (p->known && (p->host || p->computer))) {
			k->kept = false;
			return USBPOWER_KEPT_NOTHING;
		}
		if (!p->known || p->vbus != 0) return USBPOWER_KEPT_NOTHING;
		k->asked = true;
		k->at = since_start_ms;
		return USBPOWER_KEPT_ON;
	}
	if (seen || (p->known && p->computer)) {
		k->kept = false;
		return USBPOWER_KEPT_NOTHING;
	}
	if (since_start_ms - k->at < USBPOWER_KEPT_LOOK_MS) return USBPOWER_KEPT_NOTHING;
	k->kept = false;
	return p->known && p->host ? USBPOWER_KEPT_OFF : USBPOWER_KEPT_NOTHING;
}

int usbpower_match_step(usbpower_match *m, const usb_power *p, bool waits, bool demand, bool seen)
{
	const bool host = p->known && p->host && !p->computer;

	if (!waits) {
		const bool back = m->told && (!demand || (host && !seen));

		*m = (usbpower_match){ .powered = host && seen && (demand || p->plug) };
		return back ? USBPOWER_MATCH_OFF : USBPOWER_MATCH_NOTHING;
	}
	if (!m->powered || (m->told && !demand)) return USBPOWER_MATCH_NOTHING;
	if (demand) {
		/* The port is a host until its accessory goes, so one that is none
		 * is asked for once. A charger or a computer on it is left alone */
		if (host) m->asked = false;
		if (!p->known || p->host || p->computer || p->vbus != 0 || m->asked) return USBPOWER_MATCH_NOTHING;
		m->asked = true;
	}
	m->told = true;
	return USBPOWER_MATCH_ON;
}

bool usbpower_offer_after(unsigned answers, bool automatic, bool answered, unsigned *count)
{
	*count = answers;
	if (automatic || answered)
		return false;
	if (*count < USBPOWER_OFFER_AT)
		(*count)++;
	return *count >= USBPOWER_OFFER_AT;
}

void usbpower_guard_start(usbpower_guard *g, unsigned now_ms, unsigned down)
{
	g->opened = now_ms;
	g->held = down;
}

unsigned usbpower_guard_pass(usbpower_guard *g, unsigned now_ms, unsigned down, unsigned pressed)
{
	/* Let go: counts from its next press */
	g->held &= down;
	/* Pressed too soon: held over until it is let go */
	if (now_ms - g->opened < USBPOWER_TAKES_MS) {
		g->held |= pressed;
		return 0;
	}
	return pressed & ~g->held;
}

bool usbpower_guard_hints(const usbpower_guard *g, unsigned now_ms)
{
	return now_ms - g->opened >= USBPOWER_TAKES_MS;
}

bool usbpower_mode(const char *dir, bool automatic)
{
	char tmp[256], path[256];
	const char *text = automatic ? "auto\n" : "ask\n";
	int fd;
	bool ok;

	snprintf(tmp, sizeof tmp, "%s/mode.new", dir);
	snprintf(path, sizeof path, "%s/mode", dir);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0)
		return false;
	ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text);
	close(fd);
	if (!ok || rename(tmp, path) < 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

bool usbpower_waits(const usb_power *p)
{
	return p->known && p->pin == 1 && p->vbus == 0 && !p->host;
}

int usbpower_follow(usbpower_follow_state *f, const usb_power *p, unsigned now, unsigned *plug)
{
	/* A computer on the bus during this plug, or a plug that came back
	 * while one paused Automatic (the Mac's port dropping and coming back
	 * when its power went, 2026-11-10) */
	bool replug = usbpower_waits(p) && (p->computer || p->paused) && p->plug;

	*plug = 0;
	/* A computer on the bus, waiting: said at once, once */
	if (replug && f->told != p->plug) {
		f->told = p->plug;
		*plug = p->plug;
		return USBPOWER_REPLUG;
	}
	if (!p->known || !p->ask || !p->plug || (p->automatic && !p->paused)) {
		f->since = 0;
		return USBPOWER_NOTHING;
	}
	if (p->plug != f->plug) {
		f->plug = p->plug;
		f->since = 0;
	}
	if (!f->since) f->since = now ? now : 1;
	if (f->asked == p->plug || now - f->since < USBPOWER_ASK_MS) return USBPOWER_NOTHING;
	f->asked = p->plug;
	*plug = p->plug;
	return USBPOWER_ASK;
}

bool usbpower_said_ends(int say, unsigned plug, const usb_power *p)
{
	if (say == USBPOWER_SAY_NONE || !p->known || p->plug != plug || p->pin != 1)
		return true;
	if (say == USBPOWER_SAY_PHONE || say == USBPOWER_SAY_IPHONE || say == USBPOWER_SAY_IPHONE_NET)
		return !p->host && p->vbus == 1;
	return p->vbus == 1 || p->host;
}
