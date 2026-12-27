/* SPDX-License-Identifier: GPL-3.0-only */
/* See linebreak.h. */
#include "linebreak.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Words a text is read as; the rest of a longer one is its last word, spaces
 * and all, and is cut where it does not fit. A game's name has a handful; a
 * line of Chinese is a word a character (lb_read), so a message of it has
 * dozens. */
#define LB_WORDS 80

/* Where a cut of `s` at or before byte `n` goes: never inside a character,
 * and the dots right after the last word, never after a space or the
 * punctuation between words ("Symphony of..." and not "Symphony of ...",
 * "Potatoes..." and not "Potatoes,...") */
static size_t lb_cut(const char *s, size_t n)
{
	while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
	while (n > 0 && strchr(" ,;:-", s[n - 1])) n--;
	return n;
}

/* The longest cut that fits. Each measure shapes the whole piece again, and
 * one letter off at a time took a name of 60 letters 50 of them: 35 ms of one
 * frame on the Pixel 2. So the place is guessed from the widths on each side
 * of it, which takes three or four. A letter more can be a hair narrower
 * where two of them kern, so the next cuts are tried as well. */
void lb_fit(const char *src, char *dst, size_t dstn, int maxw,
            lb_width_fn width, void *ctx)
{
	size_t in = 0, out, n, most, last;   /* bytes that fit, and that do not */
	float win = 0, wout;
	int w, more = 0;

	if (!dst || !dstn) return;
	if (!src) src = "";
	snprintf(dst, dstn, "%s", src);
	if ((w = width(ctx, dst)) <= maxw || dstn < 4) return;

	out = strlen(dst);
	if (!out) return;
	wout = (float)w;
	/* Something comes off, and there is room for the dots */
	most = out - 1 < dstn - 4 ? out - 1 : dstn - 4;
	while (out - in > 1) {
		const float k = wout > win ? ((float)maxw - win) / (wout - win) : .5f;

		n = in + (size_t)(k * (float)(out - in));
		if (n <= in) n = in + 1;
		if (n >= out) n = out - 1;
		if (n > most) n = most;
		if (n <= in) break;
		memcpy(dst, src, lb_cut(src, n));
		memcpy(dst + lb_cut(src, n), "...", 4);
		w = width(ctx, dst);
		if (w <= maxw) { in = n; win = (float)w; }
		else { out = n; wout = (float)w; }
	}
	last = lb_cut(src, out <= most ? out : in);
	for (n = in + 1; n <= most && more < 2; n++) {
		const size_t at = lb_cut(src, n);

		if (at <= last) continue;
		last = at;
		more++;
		memcpy(dst, src, at);
		memcpy(dst + at, "...", 4);
		if (width(ctx, dst) <= maxw) { in = n; more = 0; }
	}
	n = lb_cut(src, in);
	memcpy(dst, src, n);
	memcpy(dst + n, "...", 4);
	if (!n && width(ctx, dst) > maxw) dst[0] = '\0';
}

/* `s` with any UTF-8 character its end cuts in half taken off: for a run
 * copied into a line by its bytes, which can end inside one. */
static void lb_whole(char *s)
{
	size_t n = strlen(s), p = n;
	int need;

	while (p > 0 && n - p < 4 && ((unsigned char)s[p - 1] & 0xC0) == 0x80) p--;
	if (p == 0) return;
	p--;                                 /* the last character's first byte */
	need = (unsigned char)s[p] < 0x80 ? 1 : ((unsigned char)s[p] & 0xE0) == 0xC0 ? 2
	     : ((unsigned char)s[p] & 0xF0) == 0xE0 ? 3 : 4;
	if (p + (size_t)need > n) s[p] = '\0';
}

/* Chinese and Japanese are written without spaces, and a line may break
 * between any two of their characters (UAX 14's ideographic class): the
 * ideographs, kana and the full-width forms. Not before the marks that close
 * (，。、！？：；）」』》…), Japanese's small kana (っゃゅょ) and its long
 * mark (ー), which stay at the end of the line before, nor after those that
 * open (（「『《“), which go to the next with what they open: the rule a
 * Chinese or Japanese reader expects, kinsoku's simplest form. */
static int lb_cjk(unsigned c)
{
	return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
	       (c >= 0xFF00 && c <= 0xFFEF) || (c >= 0x20000 && c <= 0x2FFFF);
}

static int lb_closes(unsigned c)
{
	static const unsigned set[] = { 0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF01, 0xFF1F, 0xFF1A,
	                                0xFF1B, 0xFF09, 0x300D, 0x300F, 0x300B, 0x3009, 0x3011,
	                                0x201D, 0x2019, 0x2026, 0x30FC, 0x00B7, 0x30FB,
	                                /* Japanese's small kana, which no line starts with */
	                                0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083,
	                                0x3085, 0x3087, 0x308E, 0x30A1, 0x30A3, 0x30A5, 0x30A7,
	                                0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5, 0x30F6 };

	for (size_t i = 0; i < sizeof set / sizeof set[0]; i++)
		if (c == set[i]) return 1;
	return 0;
}

static int lb_opens(unsigned c)
{
	return c == 0xFF08 || c == 0x300C || c == 0x300E || c == 0x300A || c == 0x3008 ||
	       c == 0x3010 || c == 0x201C || c == 0x2018;
}

/* The code point at p, and its length in *len (1 for a byte that starts
 * none, so a broken text still moves on) */
static unsigned lb_cp(const char *p, int *len)
{
	const unsigned char *u = (const unsigned char *)p;

	if (u[0] < 0x80) { *len = 1; return u[0]; }
	if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) { *len = 2; return (u[0] & 0x1Fu) << 6 | (u[1] & 0x3F); }
	if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
		*len = 3;
		return (u[0] & 0x0Fu) << 12 | (u[1] & 0x3Fu) << 6 | (u[2] & 0x3F);
	}
	if ((u[0] & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80 && (u[3] & 0xC0) == 0x80) {
		*len = 4;
		return (u[0] & 0x07u) << 18 | (u[1] & 0x3Fu) << 12 | (u[2] & 0x3Fu) << 6 | (u[3] & 0x3F);
	}
	*len = 1;
	return u[0];
}

/* Whether a line may end between two characters with no space there */
static int lb_between(unsigned before, unsigned after)
{
	return (lb_cjk(before) || lb_cjk(after)) && !lb_closes(after) && !lb_opens(before);
}

int lb_breaks_at(const char *s, size_t at)
{
	size_t j = at;
	int len;

	if (!at || !s[at]) return 0;
	do j--; while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80);
	return lb_between(lb_cp(s + j, &len), lb_cp(s + at, &len));
}

/* How many bytes of the run of `wl` at `p` (a run with no spaces) go before
 * the first place a line may break inside it: wl when there is none */
static size_t lb_piece(const char *p, size_t wl)
{
	size_t at = 0;
	unsigned prev = 0;
	int len;

	while (at < wl) {
		unsigned c = lb_cp(p + at, &len);

		if (at && lb_between(prev, c)) return at;
		prev = c;
		at += (size_t)len;
	}
	return wl;
}

/* The text as its words, one space between each, a word too wide for the box
 * already cut: words [i, j) on one line are buf from at[i] to end[j - 1]. */
typedef struct {
	char buf[LB_WORDS * LB_LINE];
	int at[LB_WORDS], end[LB_WORDS], n;
	int maxw;
	lb_width_fn width;
	void *ctx;
	int span[LB_WORDS][LB_WORDS + 1];        /* -1: not measured yet */
	int best[LB_WORDS + 1][LB_MAX_LINES + 1]; /* -1: not worked out yet */
	int next[LB_WORDS + 1][LB_MAX_LINES + 1];
} lb_text;

/* Words [i, j) as one line, into `out`; false when they are longer than a
 * line can hold. */
static int lb_line(const lb_text *t, int i, int j, char out[LB_LINE])
{
	int len = t->end[j - 1] - t->at[i];

	if (len >= LB_LINE) return 0;
	memcpy(out, t->buf + t->at[i], (size_t)len);
	out[len] = '\0';
	return 1;
}

/* How wide words [i, j) are on one line, measured once; INT_MAX for a line
 * too long to hold. */
static int lb_span(lb_text *t, int i, int j)
{
	char line[LB_LINE];

	if (t->span[i][j] < 0)
		t->span[i][j] = lb_line(t, i, j, line) ? t->width(t->ctx, line) : INT_MAX;
	return t->span[i][j];
}

/* The narrowest the widest line can be when words [i, n) are broken into
 * exactly `k` lines, none wider than the box, and where the first of those
 * lines ends (next); INT_MAX when no such break exists. Each line takes at
 * least a word. A line only gets wider as it takes more words, so the first
 * line stops growing at the first that would not fit. Of breaks as narrow as
 * each other, the first found: the one whose first line is shortest. */
static int lb_best(lb_text *t, int i, int k)
{
	int r = INT_MAX, j;

	if (t->best[i][k] >= 0) return t->best[i][k];
	if (k == 1) {
		int w = i < t->n ? lb_span(t, i, t->n) : INT_MAX;

		if (w <= t->maxw) { r = w; t->next[i][k] = t->n; }
	} else {
		for (j = i + 1; j <= t->n - (k - 1); j++) {
			int w = lb_span(t, i, j), rest, m;

			if (w > t->maxw) break;
			rest = lb_best(t, j, k - 1);
			if (rest == INT_MAX) continue;
			m = w > rest ? w : rest;
			if (m < r) { r = m; t->next[i][k] = j; }
		}
	}
	t->best[i][k] = r;
	return r;
}

/* Reads `text` into `t`: its words, one space apart, each too wide for the
 * box on its own cut to fit it. */
static void lb_read(lb_text *t, const char *text)
{
	size_t len = 0;
	const char *p = text;

	int glued = 0;

	t->n = 0;
	while (*p) {
		char word[LB_LINE];
		size_t wl;

		if (*p == ' ') glued = 0;
		while (*p == ' ') p++;
		if (!*p) break;
		if (t->n == LB_WORDS - 1) {
			/* The last word holds the rest, its spaces as they are */
			wl = strlen(p);
			while (wl > 0 && p[wl - 1] == ' ') wl--;
		} else {
			/* To the next space, or to where a line may break inside the
			 * run (Chinese): the next word then follows with no space */
			wl = lb_piece(p, strcspn(p, " "));
			/* The ">" of a way through the menus ("MENU > Achievements")
			 * stays with the word before it, so no line starts with one:
			 * "in MENU" over "> Achievements" was the Achievements tab's
			 * sentence, filled (1.0.6). Only the ">": the name after it
			 * can be words of its own ("System Update", 系统更新), which
			 * a line may break between as before. */
			{
				const char *q = p + wl;

				while (*q == ' ') q++;
				if (q > p + wl && q[0] == '>' && (q[1] == ' ' || !q[1]))
					wl = (size_t)(q - p) + 1;
			}
		}
		snprintf(word, sizeof word, "%.*s", (int)wl, p);
		lb_whole(word);
		p += wl;
		if (t->width(t->ctx, word) > t->maxw) {
			char cut[LB_LINE];

			lb_fit(word, cut, sizeof cut, t->maxw, t->width, t->ctx);
			snprintf(word, sizeof word, "%s", cut);
		}
		wl = strlen(word);
		if (len + wl + 2 > sizeof t->buf) break;
		if (t->n && !glued) t->buf[len++] = ' ';
		t->at[t->n] = (int)len;
		memcpy(t->buf + len, word, wl);
		len += wl;
		t->end[t->n++] = (int)len;
		glued = *p && *p != ' ';
	}
	t->buf[len] = '\0';
}

/* Words read into `t`, as many as fit on each line but the last, which
 * takes the rest and is cut to fit when they do not: at most `cap` lines.
 * Every word fits a line on its own, cut as it is. */
static int lb_greedy(lb_text *t, int cap, char lines[][LB_LINE])
{
	int i, n;

	for (i = 0, n = 0; n < cap - 1 && i < t->n; n++) {
		int j = i + 1;

		while (j < t->n && lb_span(t, i, j + 1) <= t->maxw) j++;
		lb_line(t, i, j, lines[n]);
		i = j;
	}
	if (i < t->n) {
		char rest[LB_LINE];

		if (!lb_line(t, i, t->n, rest)) {
			snprintf(rest, sizeof rest, "%.*s", LB_LINE - 1, t->buf + t->at[i]);
			lb_whole(rest);
		}
		lb_fit(rest, lines[n], LB_LINE, t->maxw, t->width, t->ctx);
		n++;
	}
	return n;
}

/* `text` read into `t` for a box `maxw` wide, at most LB_MAX_LINES; the
 * cap held to that, 0 for no words or a cap under 1 */
static int lb_start(lb_text *t, const char *text, int maxw, int cap, lb_width_fn width,
                    void *ctx)
{
	if (!text || cap < 1) return 0;
	t->maxw = maxw;
	t->width = width;
	t->ctx = ctx;
	lb_read(t, text);
	if (!t->n) return 0;
	memset(t->span, -1, sizeof t->span);
	return cap > LB_MAX_LINES ? LB_MAX_LINES : cap;
}

int lb_balance(const char *text, int maxw, int cap, lb_width_fn width,
               void *ctx, char lines[][LB_LINE])
{
	lb_text t;   /* 26 KB */
	int k, i, n;

	if (!(cap = lb_start(&t, text, maxw, cap, width, ctx))) return 0;
	memset(t.best, -1, sizeof t.best);

	/* The fewest lines that fit, and the narrowest break into that many */
	for (k = 1; k <= cap; k++) {
		if (lb_best(&t, 0, k) == INT_MAX) continue;
		for (i = 0, n = 0; n < k; n++) {
			int j = t.next[i][k - n];

			lb_line(&t, i, j, lines[n]);
			i = j;
		}
		return k;
	}

	/* No `cap` lines hold it: filled, the last cut */
	return lb_greedy(&t, cap, lines);
}

int lb_fill(const char *text, int maxw, int cap, lb_width_fn width,
            void *ctx, char lines[][LB_LINE])
{
	lb_text t;

	if (!(cap = lb_start(&t, text, maxw, cap, width, ctx))) return 0;
	return lb_greedy(&t, cap, lines);
}

void lb_edges(const char *text, int at, lb_width_fn width, void *ctx,
              int *in, int *out)
{
	size_t n = text ? strlen(text) : 0, i = 0;
	char small[LB_LINE], *buf = small;
	int w = 0, before = 0;

	*in = *out = 0;
	if (!n) return;
	/* A name fits the stack; a longer text is copied to the heap, and one
	 * that cannot be leaves the edge where it was asked, as it was before
	 * there was a rule: a window that cuts a letter rather than one that
	 * hides the text for want of a few bytes. */
	if (n >= sizeof small && !(buf = malloc(n + 1))) {
		*in = *out = at;
		return;
	}
	memcpy(buf, text, n + 1);
	/* The text's first characters, one more each time, measured whole: the
	 * width of a run is where the next character starts, kerning and all,
	 * which is what a letter's end is to a window. */
	while (i < n) {
		i++;
		while (i < n && ((unsigned char)text[i] & 0xC0) == 0x80) i++;
		buf[i] = '\0';
		w = width(ctx, buf);
		buf[i] = text[i];
		if (w <= at) before = w;
		if (w >= at) break;
	}
	if (buf != small) free(buf);
	*in = before;
	*out = w;
}
