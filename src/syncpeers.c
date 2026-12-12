/* SPDX-License-Identifier: GPL-3.0-only */
/* Who Sync trusts, and the datagrams' word (src/syncpeers.h) */
#include <stdio.h>
#include <string.h>

#include "syncpair.h"
#include "syncpeers.h"

/* `id`'s place in the list, normalized, or -1 */
static bool listed(const char *csv, const char *id)
{
	char want[SYNCPAIR_ID_LEN + 1], one[SYNCPAIR_ID_LEN + 1], item[96];
	const char *p = csv;

	if (!csv || !id || !syncpair_id_norm(id, want, sizeof want)) return false;
	while (*p) {
		size_t l = strcspn(p, ",");

		snprintf(item, sizeof item, "%.*s", (int)(l < sizeof item - 1 ? l : sizeof item - 1), p);
		if (syncpair_id_norm(item, one, sizeof one) && !strcmp(one, want)) return true;
		p += l;
		if (*p == ',') p++;
	}
	return false;
}

bool syncpeers_trusted(const char *trusted, const char *id, const char *introduced_by)
{
	if (listed(trusted, id)) return true;
	return introduced_by && introduced_by[0] && listed(trusted, introduced_by);
}

bool syncpeers_trust_add(char *csv, size_t n, const char *id)
{
	char norm[SYNCPAIR_ID_LEN + 1];
	size_t l = strlen(csv);

	if (!syncpair_id_norm(id, norm, sizeof norm) || listed(csv, id)) return false;
	if (l + (l ? 1 : 0) + SYNCPAIR_ID_LEN + 1 > n) return false;
	snprintf(csv + l, n - l, "%s%s", l ? "," : "", norm);
	return true;
}

bool syncpeers_trust_del(char *csv, size_t n, const char *id)
{
	char out[SYNCPEERS_TRUST_MAX] = "", want[SYNCPAIR_ID_LEN + 1], one[SYNCPAIR_ID_LEN + 1], item[96];
	const char *p = csv;
	bool gone = false;

	if (!syncpair_id_norm(id, want, sizeof want)) return false;
	while (*p) {
		size_t l = strcspn(p, ",");

		snprintf(item, sizeof item, "%.*s", (int)(l < sizeof item - 1 ? l : sizeof item - 1), p);
		if (syncpair_id_norm(item, one, sizeof one)) {
			if (!strcmp(one, want)) gone = true;
			else snprintf(out + strlen(out), sizeof out - strlen(out), "%s%s", out[0] ? "," : "", one);
		}
		p += l;
		if (*p == ',') p++;
	}
	if (gone) snprintf(csv, n, "%s", out);
	return gone;
}

syncbeacon_kind syncbeacon_parse(char *msg, char *id, size_t in, char *name, size_t nn)
{
	static const struct { const char *word; syncbeacon_kind k; } WORDS[] = {
		{ "ASK", SB_ASK }, { "HERE", SB_HERE }, { "PAIR", SB_PAIR }, { "NO", SB_NO },
	};
	char *f[4], *p = msg, norm[SYNCPAIR_ID_LEN + 1];
	size_t i, k = 0, w;

	msg[strcspn(msg, "\r\n")] = '\0';
	while (k < 4) {
		char *t = strchr(p, '\t');

		f[k++] = p;
		if (!t) break;
		*t = '\0';
		p = t + 1;
	}
	if (k != 4 || strcmp(f[0], "ZSYNC1") || !syncpair_id_norm(f[2], norm, sizeof norm)) return SB_BAD;
	for (i = 0; i < sizeof WORDS / sizeof WORDS[0]; i++)
		if (!strcmp(f[1], WORDS[i].word)) break;
	if (i == sizeof WORDS / sizeof WORDS[0]) return SB_BAD;
	snprintf(id, in, "%s", f[2]);
	/* A name is shown: nothing that is not text in it */
	for (w = 0, p = f[3]; *p && w + 1 < nn; p++)
		if ((unsigned char)*p >= 0x20 && *p != 0x7f) name[w++] = *p;
	if (nn) name[w < nn ? w : nn - 1] = '\0';
	return WORDS[i].k;
}

bool syncbeacon_from_peer(const char *from, const char *peer_addr)
{
	return from && peer_addr && peer_addr[0] && !strcmp(from, peer_addr);
}
