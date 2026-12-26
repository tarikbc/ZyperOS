/* SPDX-License-Identifier: GPL-3.0-only */
/* The reader of a signed test file:
 *
 *   zyperos-script 1
 *   kind test                      (or: fix)
 *   item 220                       (the Board's item)
 *   id 220-lights-1                (new for each change)
 *   name Which Light Is Which
 *   says It turns 5 lights on, one at a time, and asks what you see.
 *   handheld r36s                  (repeatable)
 *   board R36S clone: R36 Ultra    (repeatable; the start of the board's model; none: every board)
 *   version 1.1.3 1.2.0            (the first and last ZyperOS it runs on)
 *   ends 2027-01-20
 *   limit 300                      (seconds)
 *   changes light-rest blue        (a fix only, repeatable)
 *   at-start                       (a fix only)
 *   script <sha256> <bytes>
 *   end <number of lines above it>
 *   sign <key id> <base64 Ed25519 signature>
 *   ...the script
 *
 * The signature covers every byte up to and including the end line's newline,
 * as an update list's does (update/manifest.c), and the script is held by its
 * sum there. The first line and end have their places; the others come in any
 * order. Unlike an update list, a line this reader does not know is refused:
 * a script must never run with a limit the handheld did not understand. The
 * changes and at-start lines are only held to their shape: a fix is not run
 * (ZT_IS_FIX). */
#include <stdio.h>
#include <string.h>

#include <openssl/evp.h>

#include "../update/update.h"
#include "zytest.h"

#define LOWER_HEX "0123456789abcdef"
#define DIGITS    "0123456789"
/* A key's or a handheld's plain name */
#define PLAIN     "abcdefghijklmnopqrstuvwxyz" DIGITS "-"

static bool fail(char *err, size_t n, int line, const char *fmt, const char *a)
{
	if (err && n) {
		char what[160];
		snprintf(what, sizeof what, fmt, a ? a : "");
		if (line > 0) snprintf(err, n, "test: line %d: %s", line, what);
		else snprintf(err, n, "test: %s", what);
	}
	return false;
}

/* See zytest.h: well-formed UTF-8 with no control character, C0 (NUL, CR
 * and tab with them), DEL or C1, so nothing in the file's words can cut a
 * string short or reach a terminal or the screen as anything but text */
bool zt_text_ok(const char *text, size_t n)
{
	const unsigned char *s = (const unsigned char *)text;
	size_t i = 0;

	while (i < n) {
		unsigned c = s[i], cp, min;
		int more, k;

		if (c < 0x80) {
			if (c < 0x20 || c == 0x7f) return false;
			i++;
			continue;
		}
		if ((c & 0xe0) == 0xc0) { more = 1; cp = c & 0x1f; min = 0xa0; }   /* from 0xa0: under it is C1 */
		else if ((c & 0xf0) == 0xe0) { more = 2; cp = c & 0x0f; min = 0x800; }
		else if ((c & 0xf8) == 0xf0) { more = 3; cp = c & 0x07; min = 0x10000; }
		else return false;
		if ((size_t)more >= n - i) return false;
		for (k = 1; k <= more; k++) {
			if ((s[i + k] & 0xc0) != 0x80) return false;
			cp = cp << 6 | (s[i + k] & 0x3f);
		}
		if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return false;
		i += (size_t)more + 1;
	}
	return true;
}

/* 1 to max in plain digits: no sign, no space, no leading zero */
bool zt_number(const char *s, size_t max, size_t *out)
{
	size_t v = 0;

	if (*s < '1' || *s > '9') return false;
	for (; *s; s++) {
		if (*s < '0' || *s > '9') return false;
		v = v * 10 + (size_t)(*s - '0');
		if (v > max) return false;
	}
	*out = v;
	return true;
}

/* A value of 1 to cap - 1 bytes with no space at either end */
static bool words(char *dst, size_t cap, const char *s)
{
	size_t n = strlen(s);

	if (n == 0 || n >= cap || s[0] == ' ' || s[n - 1] == ' ') return false;
	memcpy(dst, s, n + 1);
	return true;
}

static bool plain(char *dst, size_t cap, const char *s)
{
	return s[strspn(s, PLAIN)] == 0 && words(dst, cap, s);
}

/* Two words with one space between them, cut in place */
static bool two(char *s, char **a, char **b)
{
	char *e = strchr(s, ' ');

	if (!e || e == s || !e[1] || strchr(e + 1, ' ')) return false;
	*e = 0;
	*a = s;
	*b = e + 1;
	return true;
}

/* Three numbers and an optional "-suffix". up_version_cmp reads three: with
 * two, the number after the dash of "1.2-5" would be taken for the third */
static bool version(char dst[32], const char *s)
{
	const char *p = s;
	size_t n;
	int i;

	for (i = 0; i < 3; i++) {
		if (!(n = strspn(p, DIGITS))) return false;
		p += n;
		if (i < 2 && *p++ != '.') return false;
	}
	if (*p == '-') {
		p++;
		if (!(n = strspn(p, PLAIN "ABCDEFGHIJKLMNOPQRSTUVWXYZ."))) return false;
		p += n;
	}
	return !*p && words(dst, 32, s);
}

/* YYYY-MM-DD, a day the calendar has, as 20270120 */
static bool date(const char *s, int *out)
{
	static const int days[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int i, v = 0, y, m, d;

	if (strlen(s) != 10) return false;
	for (i = 0; i < 10; i++) {
		if (i == 4 || i == 7) {
			if (s[i] != '-') return false;
		} else {
			if (s[i] < '0' || s[i] > '9') return false;
			v = v * 10 + (s[i] - '0');
		}
	}
	y = v / 10000;
	m = v / 100 % 100;
	d = v % 100;
	if (!y || m < 1 || m > 12 || d < 1 || d > days[m - 1]) return false;
	if (m == 2 && d == 29 && (y % 4 || (!(y % 100) && y % 400))) return false;
	*out = v;
	return true;
}

/* The lines that come once; all before AT_START must be there */
enum { KIND, ITEM, ID, NAME, SAYS, VERSION, ENDS, LIMIT, SCRIPT, AT_START, ONCE };
static const char *const once[ONCE] = {
	"kind", "item", "id", "name", "says", "version", "ends", "limit", "script", "at-start"
};

/* One header line but the first, end and sign: its keyword and value (NULL
 * when the line is one word) into h */
static bool field(zt_header *h, const char *kw, char *val, unsigned *seen, char *err, size_t errn, int line)
{
	const char *name = NULL; /* this file's own word for the line, never the test file's bytes */
	char *a, *b;
	size_t v;
	int k;
	bool ok = false;

	for (k = 0; k < ONCE && strcmp(kw, once[k]); k++)
		;
	if (k < ONCE) {
		name = once[k];
		if (*seen & 1u << k) return fail(err, errn, line, "a second %s line", name);
		*seen |= 1u << k;
	}
	if (k == AT_START)
		return val ? fail(err, errn, line, "bad at-start line", NULL) : true;
	if (!strcmp(kw, "handheld")) {
		name = "handheld";
		ok = val && h->nhandheld < ZT_LIST_MAX && plain(h->handheld[h->nhandheld], sizeof *h->handheld, val);
		if (ok) h->nhandheld++;
	} else if (!strcmp(kw, "board")) {
		name = "board";
		ok = val && h->nboard < ZT_LIST_MAX && words(h->board[h->nboard], sizeof *h->board, val);
		if (ok) h->nboard++;
	} else if (!strcmp(kw, "changes")) {
		name = "changes";
		ok = val && two(val, &a, &b);
	} else if (k == ONCE) {
		return fail(err, errn, line, "a line this ZyperOS does not know", NULL);
	} else if (val) {
		switch (k) {
		case KIND:
			h->kind = strcmp(val, "fix") ? ZT_TEST : ZT_FIX;
			ok = h->kind == ZT_FIX || !strcmp(val, "test");
			break;
		case ITEM:
			ok = zt_number(val, 99999, &v);
			if (ok) h->item = (int)v;
			break;
		case ID:
			ok = plain(h->id, sizeof h->id, val);
			break;
		case NAME:
			ok = words(h->name, sizeof h->name, val);
			break;
		case SAYS:
			ok = words(h->says, sizeof h->says, val);
			break;
		case VERSION:
			ok = two(val, &a, &b) && version(h->vmin, a) && version(h->vmax, b) &&
			     up_version_cmp(h->vmin, h->vmax) <= 0;
			break;
		case ENDS:
			ok = date(val, &h->ends);
			break;
		case LIMIT:
			ok = zt_number(val, 900, &v);
			if (ok) h->limit = (int)v;
			break;
		case SCRIPT:
			ok = two(val, &a, &b) && strspn(a, LOWER_HEX) == UP_SHA_HEX && !a[UP_SHA_HEX] &&
			     zt_number(b, ZT_SCRIPT_MAX, &h->size);
			if (ok) memcpy(h->sha, a, sizeof h->sha);
			break;
		}
	}
	return ok ? true : fail(err, errn, line, "bad %s line", name);
}

static bool parse(const char *data, size_t len, zt_header *h, char *err, size_t errn)
{
	char buf[ZT_HEADER_MAX];
	size_t pos = 0, max = len < ZT_HEADER_MAX ? len : ZT_HEADER_MAX;
	unsigned seen = 0;
	int line, fix_line = 0, k;
	bool ended = false;

	for (line = 1;; line++) {
		const char *nl = pos < max ? memchr(data + pos, '\n', max - pos) : NULL;
		char *val, *id, *sig;
		size_t n;

		if (!nl) {
			if (len > ZT_HEADER_MAX) return fail(err, errn, line, "the header is over 16 KB", NULL);
			if (line == 1) return fail(err, errn, line, "not a signed test file", NULL);
			return fail(err, errn, line, ended ? "the sign line is missing or cut short"
			                                   : "no end line (cut short?)", NULL);
		}
		n = (size_t)(nl - (data + pos));
		if (!zt_text_ok(data + pos, n))
			return fail(err, errn, line, "a control character, or not UTF-8", NULL);
		memcpy(buf, data + pos, n);
		buf[n] = 0;
		pos += n + 1;
		if (line == 1) {
			if (strcmp(buf, "zyperos-script 1"))
				return fail(err, errn, line, "not a format-1 ZyperOS test file", NULL);
			continue;
		}
		val = strchr(buf, ' ');
		if (val) *val++ = 0;
		if (ended) {
			if (strcmp(buf, "sign") || !val || !two(val, &id, &sig) || strspn(id, LOWER_HEX) != 16 || id[16] ||
			    !up_b64_sig(sig, h->sig))
				return fail(err, errn, line, "bad sign line", NULL);
			memcpy(h->keyid, id, sizeof h->keyid);
			h->header_len = pos;
			break;
		}
		if (!strcmp(buf, "end")) {
			size_t count;

			for (k = 0; k < AT_START; k++)
				if (!(seen & 1u << k)) return fail(err, errn, line, "no %s line before end", once[k]);
			if (!h->nhandheld) return fail(err, errn, line, "no handheld line before end", NULL);
			if (!val || !zt_number(val, ZT_HEADER_MAX, &count) || count != (size_t)line - 1)
				return fail(err, errn, line, "the end line's count is not the lines above it", NULL);
			ended = true;
			h->body_len = pos;
			continue;
		}
		if (!fix_line && (!strcmp(buf, "changes") || !strcmp(buf, "at-start"))) fix_line = line;
		if (!field(h, buf, val, &seen, err, errn, line)) return false;
	}
	if (h->kind != ZT_FIX && fix_line)
		return fail(err, errn, fix_line, "only a fix changes settings or runs at each start", NULL);
	return true;
}

bool zt_parse(const char *data, size_t len, zt_header *h, char *err, size_t errn)
{
	memset(h, 0, sizeof *h);
	if (parse(data, len, h, err, errn)) return true;
	/* Nothing of a refused file is left to be read by mistake */
	memset(h, 0, sizeof *h);
	return false;
}

bool zt_verify(const char *data, const zt_header *h, const char *keys_dir, char *err, size_t errn)
{
	char what[160];

	if (up_verify(data, h->body_len, h->sig, h->keyid, keys_dir, what, sizeof what)) return true;
	return fail(err, errn, 0, "%s", what);
}

bool zt_sum(const char *data, size_t len, char hex[65])
{
	unsigned char d[32];
	unsigned int dn = 0;

	if (EVP_Digest(data, len, d, &dn, EVP_sha256(), NULL) != 1) return false;
	up_sha256_hex(d, hex);
	return true;
}

bool zt_script_ok(const char *data, size_t len, const zt_header *h)
{
	char hex[UP_SHA_HEX + 1];

	if (!h->size || h->size > ZT_SCRIPT_MAX || len < h->header_len || len - h->header_len != h->size) return false;
	return zt_sum(data + h->header_len, h->size, hex) && !strcmp(hex, h->sha);
}

zt_fit zt_fits(const zt_header *h, const zt_here *here)
{
	const char *board = here->board ? here->board : "";
	bool handheld = false, model = !h->nboard;
	int i;

	for (i = 0; i < h->nhandheld; i++)
		if (here->handheld && !strcmp(h->handheld[i], here->handheld)) handheld = true;
	for (i = 0; i < h->nboard; i++)
		if (!strncmp(board, h->board[i], strlen(h->board[i]))) model = true;
	if (!handheld || !model) return ZT_OTHER_HANDHELD;
	/* A version that is not known is older than any */
	if (!here->version || !*here->version || up_version_cmp(here->version, h->vmin) < 0) return ZT_OLD_ZYPEROS;
	if (up_version_cmp(here->version, h->vmax) > 0) return ZT_NEW_ZYPEROS;
	if (here->today && here->today > h->ends) return ZT_ENDED;
	return h->kind == ZT_FIX ? ZT_IS_FIX : ZT_FITS;
}
