/* SPDX-License-Identifier: GPL-3.0-only */
/* See meshseal.h. */
#include "meshseal.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cableid.h"
#include "meshrule.h"

#define NONCE_HEX 32
#define TAG_HEX   64
#define MOST      200   /* a token's letters at most */

static void *(*const volatile wipe)(void *, int, size_t) = memset;

static void hmac(const uint8_t *key, size_t keyn, const char *msg, size_t n, uint8_t out[32])
{
	uint8_t in[64 + NONCE_HEX + 1 + 2 * MOST], pad[64 + 32];
	size_t i;

	memset(out, 0, 32);
	if (keyn > 64 || n > sizeof in - 64) return;
	for (i = 0; i < 64; i++) {
		const uint8_t k = i < keyn ? key[i] : 0;

		in[i] = k ^ 0x36;
		pad[i] = k ^ 0x5c;
	}
	memcpy(in + 64, msg, n);
	cableid_sha256(in, 64 + n, pad + 64);
	cableid_sha256(pad, sizeof pad, out);
	wipe(in, 0, sizeof in);
	wipe(pad, 0, sizeof pad);
}

static int digit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* How many hex letters `s` begins with */
static size_t hexes(const char *s)
{
	size_t n = 0;

	while (digit(s[n]) >= 0) n++;
	return n;
}

bool meshseal_open(const char *key, const char *body, char *out, size_t n)
{
	const char *nonce, *hid, *tag;
	char msg[NONCE_HEX + 1 + 2 * MOST + 1];
	uint8_t hide[32], seal[32], want[32], block[32], differ = 0;
	size_t len, i;

	if (n) out[0] = '\0';
	if (!key || strlen(key) != MESHSEAL_KEY || !meshseal_is(body)) return false;
	nonce = body + 2;
	if (hexes(nonce) != NONCE_HEX || nonce[NONCE_HEX] != '.') return false;
	hid = nonce + NONCE_HEX + 1;
	len = hexes(hid);
	if (!len || len % 2 || len > 2 * MOST || len / 2 >= n || hid[len] != '.') return false;
	tag = hid + len + 1;
	if (hexes(tag) != TAG_HEX || tag[TAG_HEX]) return false;

	hmac((const uint8_t *)key, MESHSEAL_KEY, "mesh token: hide", 16, hide);
	hmac((const uint8_t *)key, MESHSEAL_KEY, "mesh token: seal", 16, seal);
	i = (size_t)snprintf(msg, sizeof msg, "%.*s:%.*s", NONCE_HEX, nonce, (int)len, hid);
	hmac(seal, 32, msg, i, want);
	for (i = 0; i < 32; i++) differ |= want[i] ^ (uint8_t)(digit(tag[2 * i]) << 4 | digit(tag[2 * i + 1]));
	for (i = 0; !differ && i < len / 2; i++) {
		if (i % 32 == 0) {
			const int m = snprintf(msg, sizeof msg, "%.*s:%zu", NONCE_HEX, nonce, i / 32);

			hmac(hide, 32, msg, (size_t)m, block);
		}
		out[i] = (char)((digit(hid[2 * i]) << 4 | digit(hid[2 * i + 1])) ^ block[i % 32]);
		out[i + 1] = '\0';
	}
	wipe(hide, 0, sizeof hide);
	wipe(seal, 0, sizeof seal);
	wipe(block, 0, sizeof block);
	return !differ;
}

bool meshseal_key(char out[MESHSEAL_KEY + 1])
{
	static const char LETTER[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	uint8_t b[MESHSEAL_KEY];
	FILE *f = fopen("/dev/urandom", "rb");
	size_t got = f ? fread(b, 1, sizeof b, f) : 0, i;

	if (f) fclose(f);
	out[0] = '\0';
	if (got != sizeof b) return false;
	for (i = 0; i < MESHSEAL_KEY; i++) out[i] = LETTER[b[i] & 63];
	out[MESHSEAL_KEY] = '\0';
	wipe(b, 0, sizeof b);
	return true;
}

mesh_taken meshseal_take(const char *key, bool *only, const char *body, char *out, size_t n)
{
	const bool sealed = meshseal_is(body);
	char open[128];
	mesh_taken is = MT_BAD;

	if (n) out[0] = '\0';
	if (sealed ? !meshseal_open(key, body, open, sizeof open) : *only) return MT_OLD;
	if (sealed) *only = true;
	if (sealed && !strcmp(open, "hello")) is = MT_HELLO;
	else if (meshrule_token(sealed ? open : body, out, n)) is = MT_TOKEN;
	wipe(open, 0, sizeof open);
	return is;
}
