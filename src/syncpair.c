/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's pairing code (src/syncpair.h) */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cableid.h"
#include "syncpair.h"

bool syncpair_id_norm(const char *id, char *out, size_t n)
{
	size_t k = 0;

	if (!id || !out || n < SYNCPAIR_ID_LEN + 1) return false;
	for (; *id; id++) {
		int c = toupper((unsigned char)*id);

		if (c == '-') continue;
		/* RFC 4648's base32: A to Z and 2 to 7 */
		if (!((c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7'))) return false;
		if (k >= SYNCPAIR_ID_LEN) return false;
		out[k++] = (char)c;
	}
	if (k != SYNCPAIR_ID_LEN) return false;
	out[k] = '\0';
	return true;
}

bool syncpair_same(const char *a, const char *b)
{
	char x[SYNCPAIR_ID_LEN + 1], y[SYNCPAIR_ID_LEN + 1];

	return syncpair_id_norm(a, x, sizeof x) && syncpair_id_norm(b, y, sizeof y) && !strcmp(x, y);
}

bool syncpair_short(const char *id, char *out, size_t n)
{
	char x[SYNCPAIR_ID_LEN + 1];

	if (!out || n < SYNCPAIR_SHORT_MAX || !syncpair_id_norm(id, x, sizeof x)) return false;
	snprintf(out, n, "%.7s", x);
	return true;
}

bool syncpair_code(const char *a, const char *b, char *out, size_t n)
{
	char x[SYNCPAIR_ID_LEN + 1], y[SYNCPAIR_ID_LEN + 1], msg[160];
	const char *lo, *hi;
	uint8_t d[32];
	uint64_t v = 0;
	unsigned code;
	int i, m;

	if (!out || n < SYNCPAIR_CODE_MAX) return false;
	if (!syncpair_id_norm(a, x, sizeof x) || !syncpair_id_norm(b, y, sizeof y)) return false;
	if (!strcmp(x, y)) return false;
	/* In order, so the one that asked and the one asked make the same */
	lo = strcmp(x, y) < 0 ? x : y;
	hi = lo == x ? y : x;
	m = snprintf(msg, sizeof msg, "ZyperOS Sync pair\n%s\n%s", lo, hi);
	if (m < 0 || (size_t)m >= sizeof msg) return false;
	cableid_sha256(msg, (size_t)m, d);
	for (i = 0; i < 8; i++) v = (v << 8) | d[i];
	code = (unsigned)(v % 1000000u);
	snprintf(out, n, "%03u %03u", code / 1000u, code % 1000u);
	return true;
}
