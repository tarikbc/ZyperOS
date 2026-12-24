/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4art.h. */
#include "mp4art.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fileio.h"
#include "i18n.h"
#include "net.h"
#include "rajson.h"

/* MusicBrainz's rate is a request a second; the margin is so a clock tick
 * early is not a request early. 503 is how it says to slow down, and one is
 * answered by waiting three seconds and asking once more. */
#define MB_GAP_MS  1100
#define MB_BUSY_MS 3000

bool mp4art_pick(const char *json, size_t len, int tracks, char *rg, size_t n)
{
	jsv root, rels, it = { 0 }, r;
	int best_d = INT_MAX, best_score = -1;
	char best[64] = "";

	if (!json || !len) return false;
	root = js_root(json, len);
	if (!js_member(root, "releases", &rels)) return false;
	while (js_next(rels, &it, &r)) {
		jsv v, g;
		char id[64];
		int score = 0, tc = -1, d;

		if (js_member(r, "score", &v)) score = (int)js_int(v);
		/* Below 90 is MusicBrainz reaching: a live album with the title in
		 * its name, a remix, a different record by a similar name. */
		if (score < 90) continue;
		if (!js_member(r, "release-group", &g) || !js_member(g, "id", &v) ||
		    !js_str(v, id, sizeof id) || !id[0])
			continue;
		if (js_member(r, "track-count", &v)) tc = (int)js_int(v);
		d = tc < 0 ? INT_MAX - 1 : abs(tc - tracks);
		if (d < best_d || (d == best_d && score > best_score)) {
			best_d = d;
			best_score = score;
			snprintf(best, sizeof best, "%s", id);
		}
	}
	if (!best[0]) return false;
	snprintf(rg, n, "%s", best);
	return true;
}

/* A name as the inside of a quoted phrase: the quote and the backslash are
 * the two characters a phrase gives meaning, so they are escaped and nothing
 * else is. An album called Doolittle (Deluxe) is a phrase with parentheses in
 * it, not a group. */
static bool phrase(const char *in, char *out, size_t n)
{
	size_t o = 0;

	for (; *in; in++) {
		if (*in == '"' || *in == '\\') {
			if (o + 2 >= n) return false;
			out[o++] = '\\';
		}
		if (o + 1 >= n) return false;
		out[o++] = *in;
	}
	out[o] = '\0';
	return true;
}

bool mp4art_search_url(const char *artist, const char *album, char *out, size_t n)
{
	char a[300], b[300], q[700], enc[2200];
	int k;

	if (!phrase(artist, a, sizeof a) || !phrase(album, b, sizeof b)) return false;
	if (a[0]) k = snprintf(q, sizeof q, "release:\"%s\" AND artist:\"%s\"", b, a);
	else      k = snprintf(q, sizeof q, "release:\"%s\"", b);
	if (k < 0 || k >= (int)sizeof q) return false;
	net_urlencode(q, enc, sizeof enc);        /* at most three bytes a byte */
	k = snprintf(out, n, "https://musicbrainz.org/ws/2/release/?query=%s"
	             "&fmt=json&limit=25", enc);
	return k > 0 && k < (int)n;
}

/* An album's title less one trailing "(...)" or "[...]": what an edition, a
 * disc or a rip adds to the name a record is known by. */
static void plain_title(const char *in, char *out, size_t n)
{
	size_t len;
	char open;
	char *at;

	snprintf(out, n, "%s", in);
	len = strlen(out);
	while (len && out[len - 1] == ' ') out[--len] = '\0';
	if (!len || (out[len - 1] != ')' && out[len - 1] != ']')) return;
	open = out[len - 1] == ')' ? '(' : '[';
	if (!(at = strrchr(out, open)) || at == out) return;
	*at = '\0';
	len = strlen(out);
	while (len && out[len - 1] == ' ') out[--len] = '\0';
}

/* The first of several artists: before a comma or an ampersand. */
static void first_artist(const char *in, char *out, size_t n)
{
	const char *comma = strstr(in, ", "), *amp = strstr(in, " & "), *cut = comma;

	if (amp && (!cut || amp < cut)) cut = amp;
	if (cut) snprintf(out, n, "%.*s", (int)(cut - in), in);
	else     snprintf(out, n, "%s", in);
}

int mp4art_tries(const char *artist, const char *album,
                  char artists[][128], char albums[][128])
{
	char ar[128], al[128];
	int n = 0, k, i;

	for (k = 0; k < MP4ART_TRIES; k++) {
		if (k == 0) {
			snprintf(ar, sizeof ar, "%s", artist);
			snprintf(al, sizeof al, "%s", album);
		} else if (k == 1) {
			first_artist(artist, ar, sizeof ar);
			plain_title(album, al, sizeof al);
		} else {
			if (strcasecmp(artist, album) != 0) break;
			ar[0] = '\0';
			plain_title(album, al, sizeof al);
		}
		for (i = 0; i < n; i++)
			if (!strcmp(artists[i], ar) && !strcmp(albums[i], al)) break;
		if (i < n || !al[0]) continue;
		snprintf(artists[n], 128, "%s", ar);
		snprintf(albums[n], 128, "%s", al);
		n++;
	}
	return n;
}

static unsigned be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static unsigned le16(const unsigned char *p) { return (unsigned)p[1] << 8 | p[0]; }
static unsigned long le24(const unsigned char *p) { return (unsigned long)p[2] << 16 | le16(p); }
static unsigned long le32(const unsigned char *p) { return (unsigned long)p[3] << 24 | le24(p); }

/* A JPEG's size: the first frame header its decoder comes to. The walk is
 * the decoder's own, or a file could show this one size and the decoder
 * another: a segment is passed over by its length; a marker that has no
 * length (a restart, TEM) is two bytes; bytes that are no marker, a marker's
 * fill and a stuffed zero are passed over one by one; and a second start of
 * image, the end, or a scan before any frame is no JPEG a decoder opens. */
static bool jpeg_size(FILE *f, int *w, int *h)
{
	unsigned char b[9];
	long at = 2, stray = 0;

	while (fseek(f, at, SEEK_SET) == 0 && fread(b, 1, 4, f) == 4) {
		const unsigned m = b[1], len = be16(b + 2);

		if (b[0] != 0xFF || m == 0xFF) {
			if (++stray > 65536) return false;
			at++;
			continue;
		}
		if (m == 0x00 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
			if (++stray > 65536) return false;
			at += 2;
			continue;
		}
		if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
			if (fread(b + 4, 1, 5, f) != 5) return false;
			*h = (int)be16(b + 5);
			*w = (int)be16(b + 7);
			return true;
		}
		if (m == 0xD8 || m == 0xD9 || m == 0xDA || len < 2) return false;
		at += 2 + (long)len;
	}
	return false;
}

/* A GIF's size: its first picture's own, which is what is decoded. The
 * screen's size in the file's head says nothing of it. */
static bool gif_size(FILE *f, const unsigned char *head, int *w, int *h)
{
	unsigned char e[10];
	long at = 13, blocks = 0;

	if (head[10] & 0x80) at += 3L << ((head[10] & 7) + 1);     /* the screen's colors */
	for (;;) {
		if (fseek(f, at, SEEK_SET) != 0 || fread(e, 1, 1, f) != 1) return false;
		if (e[0] == 0x2C) {
			if (fread(e + 1, 1, 9, f) != 9) return false;
			*w = (int)le16(e + 5);
			*h = (int)le16(e + 7);
			return true;
		}
		/* Anything but an extension here is the end, or no GIF this reads */
		if (e[0] != 0x21) return false;
		at += 2;                                                /* its mark and its label */
		for (;;) {                                              /* its blocks, to one of no bytes */
			if (++blocks > 65536 || fseek(f, at, SEEK_SET) != 0 || fread(e, 1, 1, f) != 1) return false;
			at += 1 + (long)e[0];
			if (!e[0]) break;
		}
	}
}

bool mp4art_image_size(const char *path, int *w, int *h)
{
	unsigned char b[32];
	FILE *f = fopen(path, "rb");
	bool ok = false;
	size_t n;

	if (!f) return false;
	n = fread(b, 1, sizeof b, f);
	if (n >= 24 && !memcmp(b, "\x89PNG\r\n\x1a\n\0\0\0\r" "IHDR", 16)) {
		const unsigned long pw = (unsigned long)be16(b + 16) << 16 | be16(b + 18);
		const unsigned long ph = (unsigned long)be16(b + 20) << 16 | be16(b + 22);

		if (pw <= 0x7fffffffUL && ph <= 0x7fffffffUL) { *w = (int)pw; *h = (int)ph; ok = true; }
	} else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {
		ok = jpeg_size(f, w, h);
	} else if (n >= 13 && (!memcmp(b, "GIF87a", 6) || !memcmp(b, "GIF89a", 6))) {
		ok = gif_size(f, b, w, h);
	} else if (n >= 26 && b[0] == 'B' && b[1] == 'M') {
		/* The first header of a bitmap is twelve bytes with sizes of two,
		 * or longer with sizes of four; a height under 0 is top to bottom */
		if (le32(b + 14) == 12) {
			*w = (int)le16(b + 18);
			*h = (int)le16(b + 20);
			ok = true;
		} else {
			const unsigned long bw = le32(b + 18), bh = le32(b + 22);

			if (bw <= 0x7fffffffUL) {
				*w = (int)bw;
				*h = bh <= 0x7fffffffUL ? (int)bh : bh == 0x80000000UL ? 0 : (int)(0xffffffffUL - bh + 1);
				ok = true;
			}
		}
	} else if (n >= 30 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) {
		/* WebP's three kinds of first part, as libwebp reads its size */
		if (!memcmp(b + 12, "VP8X", 4)) {
			*w = (int)(1 + le24(b + 24));
			*h = (int)(1 + le24(b + 27));
			ok = true;
		} else if (!memcmp(b + 12, "VP8L", 4) && b[20] == 0x2F) {
			const unsigned long v = le32(b + 21);

			*w = (int)(1 + (v & 0x3FFF));
			*h = (int)(1 + (v >> 14 & 0x3FFF));
			ok = true;
		} else if (!memcmp(b + 12, "VP8 ", 4) && b[23] == 0x9D && b[24] == 0x01 && b[25] == 0x2A) {
			*w = (int)(le16(b + 26) & 0x3FFF);
			*h = (int)(le16(b + 28) & 0x3FFF);
			ok = true;
		}
	}
	fclose(f);
	return ok && *w > 0 && *h > 0;
}

int mp4art_image_fit(const char *path)
{
	unsigned char one;
	FILE *f = fopen(path, "rb");
	size_t got;
	int w, h;

	/* Not opened, or not read: nothing is known of the picture */
	if (!f) return -1;
	got = fread(&one, 1, 1, f);
	fclose(f);
	if (!got) return -1;
	return mp4art_image_size(path, &w, &h) && w <= MP4ART_MAX_SIDE && h <= MP4ART_MAX_SIDE ? 1 : 0;
}

bool mp4art_image_fits(const char *path) { return mp4art_image_fit(path) == 1; }

/* ---- the run ---------------------------------------------------------- */

enum { S_NEXT, S_SEARCH, S_COVER, S_DONE };

static mp4art_job   *g_jobs;
static int            g_n, g_i, g_state = S_DONE, g_retried, g_fails;
static int            g_try, g_ntries;       /* which search of this album's */
static char           g_try_artist[MP4ART_TRIES][128], g_try_album[MP4ART_TRIES][128];
static bool           g_asked;
static unsigned       g_last_ms, g_until;
static char           g_reply[LIB_PATH], g_rg[64], g_cover[LIB_PATH * 2 + 8];
static mp4art_status g_st = { .landed = -1 };

static void finish(void)
{
	free(g_jobs);
	g_jobs = NULL;
	g_state = S_DONE;
}

bool mp4art_begin(const mp4art_job *jobs, int n, const char *reply)
{
	mp4art_cancel();
	memset(&g_st, 0, sizeof g_st);
	g_st.landed = -1;
	if (n <= 0) return false;
	g_jobs = malloc(sizeof *g_jobs * (size_t)n);
	if (!g_jobs) return false;
	memcpy(g_jobs, jobs, sizeof *g_jobs * (size_t)n);
	g_n = g_st.n = n;
	g_i = 0;
	g_retried = g_fails = 0;
	g_asked = false;
	g_until = 0;
	g_state = S_NEXT;
	snprintf(g_reply, sizeof g_reply, "%s", reply);
	return true;
}

/* On to the next album, counting this one as `outcome` said. Three failures in
 * a row - not a miss, a failure - means the network has gone, and a run that
 * carried on would spend a minute a album discovering it again. */
static void next(int *outcome)
{
	if (outcome) (*outcome)++;
	g_fails = outcome == &g_st.failed ? g_fails + 1 : 0;
	g_i++;
	g_st.done = g_i;
	g_retried = 0;
	g_try = g_ntries = 0;
	g_state = S_NEXT;
	if (g_fails >= 3) {
		snprintf(g_st.problem, sizeof g_st.problem, "%s", T(S_MUSICLIB_ART_NO_NETWORK));
		finish();
	}
}

int mp4art_step(unsigned now)
{
	mp4art_job *j;
	char url[2400], dir[LIB_PATH * 2], *slash, *body;
	size_t len;
	int r, http;

	g_st.landed = -1;
	g_st.rg[0] = '\0';
	if (g_state == S_DONE) return 0;
	if (g_i >= g_n) { finish(); return 0; }
	j = &g_jobs[g_i];
	snprintf(g_st.now, sizeof g_st.now, "%s - %s", j->album, j->artist);

	switch (g_state) {
	case S_NEXT:
		if (g_asked && (int)(now - g_last_ms) < MB_GAP_MS) return 1;
		if (g_until && (int)(now - g_until) < 0) return 1;
		g_until = 0;
		if (!g_ntries)
			g_ntries = mp4art_tries(j->artist, j->album, g_try_artist, g_try_album);
		if (g_try >= g_ntries ||
		    !mp4art_search_url(g_try_artist[g_try], g_try_album[g_try], url, sizeof url) ||
		    !net_get_async(url, g_reply, 20)) {
			next(&g_st.failed);
			return g_state != S_DONE;
		}
		g_last_ms = now;
		g_asked = true;
		g_state = S_SEARCH;
		return 1;

	case S_SEARCH:
		if ((r = net_async_poll()) == 0) return 1;
		if (r < 0) {
			http = net_async_http();
			if (http == 503 && !g_retried) {
				g_retried = 1;
				g_until = now + MB_BUSY_MS;
				g_state = S_NEXT;
				return 1;
			}
			next(&g_st.failed);
			return g_state != S_DONE;
		}
		if (!(body = file_read(g_reply, 4L * 1024 * 1024 + 1, &len))) {
			next(&g_st.failed);
			return g_state != S_DONE;
		}
		remove(g_reply);
		r = mp4art_pick(body, len, j->tracks, g_rg, sizeof g_rg);
		free(body);
		if (!r) {
			/* The next way of asking, a second on, before calling it
			 * missing - see mp4art_tries. */
			if (++g_try < g_ntries) { g_retried = 0; g_state = S_NEXT; return 1; }
			fprintf(stderr, "album art: not found: %s - %s\n", j->album, j->artist);
			next(&g_st.missing);
			return 1;
		}
		if (g_try > 0)
			fprintf(stderr, "album art: %s - %s found as %s%s%s\n", j->album, j->artist,
			        g_try_album[g_try], g_try_artist[g_try][0] ? " - " : "",
			        g_try_artist[g_try]);

		/* The folder the cover goes in, which does not exist for an album
		 * whose files never carried one - there was nothing to extract. */
		snprintf(dir, sizeof dir, "%s", j->base);
		if ((slash = strrchr(dir, '/'))) { *slash = '\0'; mkdir(dir, 0755); }
		snprintf(g_cover, sizeof g_cover, "%s.jpg", j->base);
		snprintf(url, sizeof url,
		         "https://coverartarchive.org/release-group/%s/front-500", g_rg);
		if (!net_get_async(url, g_cover, 30)) { next(&g_st.failed); return g_state != S_DONE; }
		g_state = S_COVER;
		return 1;

	case S_COVER:
		if ((r = net_async_poll()) == 0) return 1;
		if (r < 0) {
			/* 404: MusicBrainz knows the record and nobody has given the
			 * archive its front cover - not found, not a failure. */
			next(net_async_http() == 404 ? &g_st.missing : &g_st.failed);
			return g_state != S_DONE;
		}
		/* The cover the files carried may have been a PNG. It is the old
		 * one now, and an album with two covers is one too many. */
		snprintf(dir, sizeof dir, "%s.png", j->base);
		remove(dir);
		g_st.landed = j->id;
		snprintf(g_st.rg, sizeof g_st.rg, "%s", g_rg);
		next(&g_st.found);
		return g_state != S_DONE;
	}
	return 1;
}

void mp4art_status_get(mp4art_status *st)
{
	*st = g_st;
}

void mp4art_cancel(void)
{
	if (g_state == S_SEARCH || g_state == S_COVER) net_async_abort();
	if (g_reply[0]) remove(g_reply);
	finish();
}
