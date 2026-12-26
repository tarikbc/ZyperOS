/* SPDX-License-Identifier: GPL-3.0-only */
/* See sidelights.h. */
#include "sidelights.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "design.h"
#include "i18n.h"

/* The words, in the order of side_light_part. The first two are the battery's,
 * which share the legacy first word; the rest stand alone. */
static const char *const WORD[LP_COUNT] = { "bar", "low", "level", "done", "cheer", "battery" };
static const str_id NAME[LP_COUNT] = {
	S_LIGHTS_BAR, S_LIGHTS_LOW, S_LIGHTS_LEVEL, S_LIGHTS_DONE, S_LIGHTS_CHEER, S_LIGHTS_BATTERY
};
/* The newer parts on after auto; Battery Level is not one: off unless named */
#define NEWER ((1u << LP_LEVEL) | (1u << LP_DONE) | (1u << LP_CHEER))

const char *side_lights_part_name(side_light_part p)
{
	return p >= 0 && p < LP_COUNT ? T(NAME[p]) : "";
}

/* ---- the rest settings, above the parts' bits ---- */
#define REST_SHIFT  8
#define COLOR_SHIFT 10
#define GLOW_SHIFT  14
#define UNLIT_SHIFT 16
#define REST_WORDS  ((side_lights)0xfffu << REST_SHIFT)   /* every rest bit */
#define ONE_LIT     ((side_lights)1u << 20)   /* one light: its high colour at rest, */
#define ONE_DARK    ((side_lights)1u << 21)   /* or dark */

/* What the line needs that the setting does not hold (side_lights_env) */
static unsigned g_accent_rgb = 0xbef23c;   /* lime, the accent as it ships */
static const char *const *g_zones;

void side_lights_env(unsigned accent_rgb, const char *const *zone_words)
{
	g_accent_rgb = accent_rgb & 0xffffffu;
	g_zones = zone_words;
}

side_rest side_rest_of(side_lights on)
{
	side_rest r;
	unsigned g = (on >> GLOW_SHIFT) & 3u;

	r.effect = (side_rest_effect)((on >> REST_SHIFT) & 3u);
	if (r.effect >= SL_REST_EFFECTS) r.effect = SL_REST_OFF;
	r.color = (int)((on >> COLOR_SHIFT) & 15u);
	if (r.color > DS_ACCENTS) r.color = SIDE_COLOR_ACCENT;
	/* Kept as a step from Medium, so 0 is Medium: a setting with none of
	 * these bits is the look it always had */
	r.glow = g == 1 ? SL_GLOW_HIGH : g == 2 ? SL_GLOW_LOW : SL_GLOW_MEDIUM;
	r.unlit = (on >> UNLIT_SHIFT) & ((1u << SIDE_ZONES_MAX) - 1u);
	return r;
}

side_lights side_rest_put(side_lights on, side_rest r)
{
	unsigned g = r.glow == SL_GLOW_HIGH ? 1u : r.glow == SL_GLOW_LOW ? 2u : 0u;
	unsigned e = (int)r.effect >= 0 && r.effect < SL_REST_EFFECTS ? (unsigned)r.effect : 0u;
	unsigned c = r.color >= 0 && r.color <= DS_ACCENTS ? (unsigned)r.color : 0u;

	on &= ~REST_WORDS;
	return on | e << REST_SHIFT | c << COLOR_SHIFT | g << GLOW_SHIFT |
	       (r.unlit & ((1u << SIDE_ZONES_MAX) - 1u)) << UNLIT_SHIFT;
}

unsigned side_rest_rgb(int color)
{
	if (color > 0 && color <= DS_ACCENTS) {
		const ds_rgb c = DS_ACCENT[color - 1];

		return (unsigned)c.r << 16 | (unsigned)c.g << 8 | c.b;
	}
	return g_accent_rgb;
}

const char *side_rest_color_id(int color)
{
	return color > 0 && color <= DS_ACCENTS ? DS_ACCENT_ID[color - 1] : "accent";
}

/* ---- one light ---- */
side_one_rest side_one_of(side_lights on)
{
	return on & ONE_DARK ? SL_ONE_DARK : on & ONE_LIT ? SL_ONE_HIGH : SL_ONE_LOW;
}

side_lights side_one_put(side_lights on, side_one_rest r)
{
	return (on & ~(ONE_LIT | ONE_DARK)) | (r == SL_ONE_HIGH ? ONE_LIT : r == SL_ONE_DARK ? ONE_DARK : 0u);
}

int side_one_choices(side_one c, side_one_rest out[SL_ONE_RESTS])
{
	int n = 0;

	if (c.low) out[n++] = SL_ONE_LOW;
	if (c.high) out[n++] = SL_ONE_HIGH;
	if (c.dark) out[n++] = SL_ONE_DARK;
	return n;
}

side_one_rest side_one_now(side_one c, side_lights on)
{
	const side_one_rest r = side_one_of(on);

	if (r == SL_ONE_HIGH ? c.high != 0 : r == SL_ONE_DARK ? c.dark : c.low != 0) return r;
	return c.low ? SL_ONE_LOW : SL_ONE_DARK;
}

side_lights side_one_step(side_one c, side_lights on, int d)
{
	side_one_rest r[SL_ONE_RESTS];
	const int n = side_one_choices(c, r);
	int k, at = 0;

	if (!n) return on;
	for (k = 0; k < n; k++)
		if (r[k] == side_one_now(c, on)) at = k;
	return side_one_put(on, r[(at + (d < 0 ? n - 1 : 1)) % n]);
}

/* <node>/<child>/<prop>, a device-tree string list ("green\0blue\0"), as
 * Color choices (1 + each accent's place in DS_ACCENT) into out: how many,
 * 1 or 2; 0 for none, a word no accent has, or more than two */
static int tree_colors(const char *node, const char *child, const char *prop, int out[2])
{
	char path[600], list[48];
	ssize_t n;
	int fd, i, k = 0;

	snprintf(path, sizeof path, "%s/%s/%s", node, child, prop);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return 0;
	n = read(fd, list, sizeof list - 1);
	close(fd);
	if (n <= 0) return 0;
	list[n] = '\0';
	for (const char *w = list; w < list + n && *w; w += strlen(w) + 1) {
		size_t len = strcspn(w, "\n");   /* a stand-in's line, the tree's NUL */
		int c = 0;

		for (i = 0; i < DS_ACCENTS && !c; i++)
			if (strlen(DS_ACCENT_ID[i]) == len && !strncmp(w, DS_ACCENT_ID[i], len)) c = i + 1;
		if (!c || k == 2) return 0;
		out[k++] = c;
	}
	return k;
}

static bool is_color(int c, const char *id) { return c > 0 && c <= DS_ACCENTS && !strcmp(DS_ACCENT_ID[c - 1], id); }

bool side_one_read(const char *root, side_one *out)
{
	char leds[300], node[600];
	struct dirent *l, *k;
	bool found = false;
	DIR *dl, *dk;

	snprintf(leds, sizeof leds, "%s/sys/class/leds", root ? root : "");
	if (!(dl = opendir(leds))) return false;
	while (!found && (l = readdir(dl))) {
		if (l->d_name[0] == '.') continue;
		/* The LED's device is the gpio-leds node; each LED a child of it */
		snprintf(node, sizeof node, "%s/%s/device/of_node", leds, l->d_name);
		if (!(dk = opendir(node))) continue;
		while (!found && (k = readdir(dk))) {
			int high[2] = { 0, 0 }, low[2] = { 0, 0 }, nh, nl;
			char dark[600];
			bool goes;

			if (k->d_name[0] == '.') continue;
			nh = tree_colors(node, k->d_name, "led-high-color", high);
			nl = tree_colors(node, k->d_name, "led-low-color", low);
			snprintf(dark, sizeof dark, "%s/%s/led-goes-dark", node, k->d_name);
			goes = access(dark, F_OK) == 0;
			if (nh > 1 || (goes ? !nh && !nl : !nh || !nl)) continue;
			if (nh && nl && (low[0] == high[0] || low[1] == high[0])) continue;
			if (nl == 2 && low[0] == low[1]) continue;
			/* Two low: the R36S's pair, green or blue, the only one named */
			if (nl == 2 && !(is_color(low[0], "green") && is_color(low[1], "blue")) &&
			    !(is_color(low[0], "blue") && is_color(low[1], "green"))) continue;
			*out = (side_one){ nh ? high[0] : 0, nl ? low[0] : 0, nl == 2 ? low[1] : 0, goes };
			found = true;
		}
		closedir(dk);
	}
	closedir(dl);
	return found;
}

const char *side_one_name(side_one c, side_one_rest r)
{
	if (r == SL_ONE_DARK) return T(S_MENU_OFF_TITLE);
	if (r == SL_ONE_HIGH) return side_rest_color_name(c.high);
	return c.low_or ? T(S_LIGHTS_GREEN_OR_BLUE) : side_rest_color_name(c.low);
}

/* The accents' names, in DS_ACCENT's order, as Theme names them */
static const str_id ACCENT_NAME[DS_ACCENTS] = {
	S_LOOK_ACCENT_LIME, S_LOOK_ACCENT_GREEN, S_LOOK_ACCENT_TEAL, S_LOOK_ACCENT_BLUE,
	S_LOOK_ACCENT_PURPLE, S_LOOK_ACCENT_PINK, S_LOOK_ACCENT_RED, S_LOOK_ACCENT_ORANGE,
	S_LOOK_ACCENT_YELLOW, S_LOOK_ACCENT_SILVER
};

const char *side_rest_color_name(int color)
{
	return color > 0 && color <= DS_ACCENTS ? T(ACCENT_NAME[color - 1]) : T(S_LIGHTS_COLOR_THEME);
}

const char *side_rest_effect_name(side_rest_effect e)
{
	return e == SL_REST_STEADY ? T(S_LIGHTS_STEADY) : e == SL_REST_BREATHE ? T(S_LIGHTS_BREATHE)
	                                                                       : T(S_MENU_OFF_TITLE);
}

const char *side_rest_effect_note(side_rest_effect e)
{
	return e == SL_REST_STEADY ? T(S_LIGHTS_STEADY_NOTE) : e == SL_REST_BREATHE ? T(S_LIGHTS_BREATHE_NOTE)
	                                                                            : T(S_LIGHTS_OFF_NOTE);
}

const char *side_glow_name(side_glow g)
{
	return g == SL_GLOW_LOW ? T(S_LIGHTS_GLOW_LOW) : g == SL_GLOW_HIGH ? T(S_LIGHTS_GLOW_HIGH)
	                                                                   : T(S_LIGHTS_GLOW_MEDIUM);
}

const char *side_glow_note(void) { return T(S_LIGHTS_GLOW_NOTE); }

static const char *const EFFECT_WORD[SL_REST_EFFECTS] = { "off", "steady", "breathe" };
static const char *const GLOW_WORD[SL_GLOW_LEVELS] = { "low", "medium", "high" };

/* Word `w` (n bytes) is "key=..." : its value, or NULL */
static const char *value_of(const char *w, size_t n, const char *key, size_t *vn)
{
	size_t k = strlen(key);

	if (n <= k || strncmp(w, key, k) || w[k] != '=') return NULL;
	*vn = n - k - 1;
	return w + k + 1;
}

static bool same(const char *v, size_t n, const char *word) { return strlen(word) == n && !strncmp(v, word, n); }

/* A rest word into *r, or *one for "one=": true when the word was one
 * ("rgb=" is the line's for the gauge, and read here as nothing) */
static bool rest_word(const char *w, size_t n, side_rest *r, side_one_rest *one)
{
	const char *v;
	size_t vn;
	int i;

	if ((v = value_of(w, n, "one", &vn))) {
		*one = same(v, vn, "red") ? SL_ONE_HIGH : same(v, vn, "off") ? SL_ONE_DARK : SL_ONE_LOW;
		return true;
	}
	if ((v = value_of(w, n, "rest", &vn))) {
		r->effect = SL_REST_OFF;
		for (i = 0; i < SL_REST_EFFECTS; i++)
			if (same(v, vn, EFFECT_WORD[i])) r->effect = (side_rest_effect)i;
		return true;
	}
	if ((v = value_of(w, n, "color", &vn))) {
		r->color = SIDE_COLOR_ACCENT;
		for (i = 0; i < DS_ACCENTS; i++)
			if (same(v, vn, DS_ACCENT_ID[i])) r->color = i + 1;
		return true;
	}
	if ((v = value_of(w, n, "glow", &vn))) {
		r->glow = SL_GLOW_MEDIUM;
		for (i = 0; i < SL_GLOW_LEVELS; i++)
			if (same(v, vn, GLOW_WORD[i])) r->glow = (side_glow)i;
		return true;
	}
	if ((v = value_of(w, n, "unlit", &vn))) {
		r->unlit = 0;
		while (vn) {
			size_t k = 0;

			while (k < vn && v[k] != ',') k++;
			for (i = 0; g_zones && g_zones[i] && i < SIDE_ZONES_MAX; i++)
				if (same(v, k, g_zones[i])) r->unlit |= 1u << i;
			v += k;
			vn -= k;
			if (vn) { v++; vn--; }
		}
		return true;
	}
	return value_of(w, n, "rgb", &vn) != NULL;
}

/* As plastron's gauge reads it (package/gauge/src/lights.c, lights_parse) */
side_lights side_lights_parse(const char *text)
{
	side_lights on = (1u << LP_BAR) | (1u << LP_LOW);
	side_rest rest = SIDE_REST_DEFAULT;
	side_one_rest one = SL_ONE_LOW;
	bool newer = true, first = true;
	const char *p = text ? text : "";

	for (;;) {
		size_t n;
		bool yes;
		int i;

		p += strspn(p, " \t\r\n");
		n = strcspn(p, " \t\r\n");
		if (!n) break;
		/* The rest words, which are no part and change none */
		if (!first && rest_word(p, n, &rest, &one)) { p += n; continue; }
		if (first) {
			first = false;
			if (n == 4 && !strncmp(p, "auto", 4)) { p += n; continue; }
			if (n == 8 && !strncmp(p, "charging", 8)) { on = 1u << LP_BAR; newer = false; p += n; continue; }
			if (n == 3 && !strncmp(p, "low", 3)) { on = 1u << LP_LOW; newer = false; p += n; continue; }
			if (n == 3 && !strncmp(p, "off", 3)) { on = 0; newer = false; p += n; continue; }
			/* none of the four: auto, and the word is a part */
		}
		if (newer) on |= NEWER;
		newer = false;
		yes = *p != '-';
		if (!yes) { p++; n--; }
		for (i = 0; i < LP_COUNT; i++)
			if (strlen(WORD[i]) == n && !strncmp(p, WORD[i], n))
				on = yes ? on | (1u << i) : on & ~(1u << i);
		p += n;
	}
	if (newer) on |= NEWER;
	return side_one_put(side_rest_put(on & LIGHTS_ALL, rest), one);
}

void side_lights_line(side_lights on, char *out, size_t cap)
{
	bool bar = side_lights_has(on, LP_BAR), low = side_lights_has(on, LP_LOW);
	const side_rest r = side_rest_of(on);
	size_t used;
	int i;

	snprintf(out, cap, "%s", bar && low ? "auto" : bar ? "charging" : low ? "low" : "off");
	for (i = LP_LEVEL; i < LP_COUNT; i++) {
		used = strlen(out);
		snprintf(out + used, cap - used, " %s%s", side_lights_has(on, (side_light_part)i) ? "" : "-", WORD[i]);
	}
	/* The rest words, each only away from its default, so a setting that
	 * never had them writes the line it always did; the colour itself for
	 * the gauge whenever it shows */
	used = strlen(out);
	if (r.effect != SL_REST_OFF)
		snprintf(out + used, cap - used, " rest=%s rgb=%06X", EFFECT_WORD[r.effect], side_rest_rgb(r.color));
	used = strlen(out);
	if (r.color != SIDE_COLOR_ACCENT) snprintf(out + used, cap - used, " color=%s", side_rest_color_id(r.color));
	used = strlen(out);
	if (r.glow != SL_GLOW_MEDIUM) snprintf(out + used, cap - used, " glow=%s", GLOW_WORD[r.glow]);
	if (r.unlit && g_zones) {
		bool any = false;

		for (i = 0; g_zones[i] && i < SIDE_ZONES_MAX; i++) {
			if (!((r.unlit >> i) & 1u)) continue;
			used = strlen(out);
			snprintf(out + used, cap - used, "%s%s", any ? "," : " unlit=", g_zones[i]);
			any = true;
		}
	}
	used = strlen(out);
	if (side_one_of(on) != SL_ONE_LOW)
		snprintf(out + used, cap - used, " one=%s", side_one_of(on) == SL_ONE_HIGH ? "red" : "off");
}

const char *side_lights_value(side_lights on, side_lights parts, char *buf, size_t cap)
{
	int i, n = 0;

	/* The parts the lights show: a part with no row is not counted */
	parts &= LIGHTS_ALL;
	on &= parts;
	for (i = 0; i < LP_COUNT; i++) n += side_lights_has(on, (side_light_part)i);
	/* "All on" only when every part is, Battery Level too: a new card,
	 * Battery Level off, reads "5 on" (2026-11-21: with Battery
	 * Level off, the row said All on) */
	if (parts && on == parts) return T(S_LIGHTS_ALL_ON);
	if (n == 0) return T(S_MENU_OFF_TITLE);
	snprintf(buf, cap, TN(S_LIGHTS_SOME_ON, n), n);
	return buf;
}

int side_lights_level_line(char *out, size_t cap, bool volume, int val, int max)
{
	return snprintf(out, cap, "level %s %d %d", volume ? "volume" : "brightness", val, max);
}

/* The lines the gauge keeps as a state, by their first word, and the last of
 * each while the lights are held */
static struct {
	const char *word;
	char fifo[64], line[64];
} kept[] = { { "dark ", "", "" }, { "move ", "", "" } };
static bool held;

void side_lights_hold(bool on)
{
	size_t i;

	held = on;
	for (i = 0; !on && i < sizeof kept / sizeof *kept; i++) {
		if (kept[i].line[0]) side_lights_say_to(kept[i].fifo, kept[i].line);
		kept[i].line[0] = '\0';
	}
}

bool side_lights_say_to(const char *fifo, const char *line)
{
	char buf[64];
	sigset_t pipe_sig, old;
	ssize_t w;
	int fd, n = snprintf(buf, sizeof buf, "%s\n", line);
	size_t i;

	if (n <= 1 || n >= (int)sizeof buf) return false;
	if (held) {
		for (i = 0; i < sizeof kept / sizeof *kept; i++) {
			if (strncmp(line, kept[i].word, strlen(kept[i].word))) continue;
			snprintf(kept[i].fifo, sizeof kept[i].fifo, "%s", fifo);
			snprintf(kept[i].line, sizeof kept[i].line, "%s", line);
		}
		return false;
	}
	/* O_NONBLOCK: open fails at once with no reader, and a full pipe is
	 * EAGAIN rather than a wait. No O_CREAT: only the gauge makes it. */
	fd = open(fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return false;
	sigemptyset(&pipe_sig);
	sigaddset(&pipe_sig, SIGPIPE);
	pthread_sigmask(SIG_BLOCK, &pipe_sig, &old);
	w = write(fd, buf, (size_t)n);   /* under PIPE_BUF: whole or not at all */
	if (w < 0 && errno == EPIPE) {
		sigset_t pending;
		int sig;

		/* Raised on this thread and held by the mask: taken off here, so
		 * it is not delivered when the mask comes back */
		if (!sigpending(&pending) && sigismember(&pending, SIGPIPE))
			sigwait(&pipe_sig, &sig);
	}
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	close(fd);
	return w == n;
}

bool side_lights_batch_done(side_lights_batch *b, bool arriving, unsigned now_ms)
{
	if (arriving) {
		b->moved = true;
		b->last = now_ms;
		return false;
	}
	if (b->moved && now_ms - b->last >= SIDE_LIGHTS_BATCH_MS) {
		b->moved = false;
		return true;
	}
	return false;
}

int side_lights_move_line(char *out, size_t cap, unsigned long long in_bps, unsigned long long out_bps)
{
	return snprintf(out, cap, "move %llu %llu", in_bps, out_bps);
}

bool side_lights_move_step(side_lights_move *m, unsigned long long in, unsigned long long out,
                           unsigned now_ms, char *line, size_t cap)
{
	unsigned dt;

	if (!m->started) {
		m->started = true;
		m->at = m->moved = now_ms;
	}
	/* The first bytes after a rest open a window of their own, so the
	 * first speed is theirs, not theirs over the rest before them */
	if ((in || out) && !m->on && !m->in && !m->out) m->at = now_ms;
	m->in += in;
	m->out += out;
	if (in || out) m->moved = now_ms;
	dt = now_ms - m->at;
	if (dt < SIDE_LIGHTS_MOVE_MS) return false;
	m->at = now_ms;
	if (m->in || m->out) {
		side_lights_move_line(line, cap, m->in * 1000 / dt, m->out * 1000 / dt);
		m->in = m->out = 0;
		m->on = true;
		return true;
	}
	if (m->on && now_ms - m->moved >= SIDE_LIGHTS_MOVE_IDLE_MS) {
		side_lights_move_line(line, cap, 0, 0);
		m->on = false;
		return true;
	}
	return false;
}

bool side_lights_move_files(side_lights_move *m, int uploads, int sends, unsigned long long in,
                            unsigned long long out, unsigned now_ms, char *line, size_t cap)
{
	bool up = uploads > 0 || m->up_was, send = sends > 0 || m->send_was;

	m->up_was = uploads > 0;
	m->send_was = sends > 0;
	return side_lights_move_step(m, up ? in : 0, send ? out : 0, now_ms, line, cap);
}

bool side_lights_move_end(side_lights_move *m, char *line, size_t cap)
{
	bool on = m->on;

	memset(m, 0, sizeof *m);
	if (on) side_lights_move_line(line, cap, 0, 0);
	return on;
}

/* `want` said at once when it is not what was said last, and again each
 * SIDE_LIGHTS_PREVIEW_MS */
static bool preview_say(side_lights_preview *p, const char *want, unsigned now_ms, char *line, size_t cap)
{
	if (p->on && !strcmp(p->said, want) && now_ms - p->at < SIDE_LIGHTS_PREVIEW_MS) return false;
	p->on = true;
	p->at = now_ms;
	snprintf(p->said, sizeof p->said, "%s", want);
	snprintf(line, cap, "%s", want);
	return true;
}

bool side_lights_preview_step(side_lights_preview *p, side_light_part part, unsigned now_ms,
                              char *line, size_t cap)
{
	char want[sizeof p->said];

	if (part < 0 || part >= LP_COUNT) {
		if (!p->on) return false;
		p->on = false;
		p->said[0] = '\0';
		snprintf(line, cap, "preview off");
		return true;
	}
	p->part = (int)part;
	snprintf(want, sizeof want, "preview %s", WORD[part]);
	return preview_say(p, want, now_ms, line, cap);
}

bool side_lights_preview_rest(side_lights_preview *p, side_rest r, unsigned now_ms, char *line, size_t cap)
{
	char want[sizeof p->said];
	const int e = (int)r.effect >= 0 && r.effect < SL_REST_EFFECTS ? (int)r.effect : SL_REST_OFF;
	const int g = (int)r.glow >= 0 && r.glow < SL_GLOW_LEVELS ? (int)r.glow : SL_GLOW_MEDIUM;

	p->part = -1;
	snprintf(want, sizeof want, "preview rest %06X %s %s", side_rest_rgb(r.color), EFFECT_WORD[e], GLOW_WORD[g]);
	return preview_say(p, want, now_ms, line, cap);
}

bool side_lights_preview_end(side_lights_preview *p, char *line, size_t cap)
{
	bool on = p->on;

	memset(p, 0, sizeof *p);
	if (on) snprintf(line, cap, "preview off");
	return on;
}
