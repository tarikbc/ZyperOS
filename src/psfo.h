/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PSFO_H
#define ZYPEROS_PSFO_H

/* A PARAM.SFO, the PSP's own file of names and values: a disc has one (its
 * number, its title), and every save (the files it is made of). Read from
 * memory, and never past `n`: the file is untrusted input. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t psfo_le32(const unsigned char *b)
{
	return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

/* `key`'s value and its length, NULL when there is none. `*bad` when the
 * bytes are no PARAM.SFO, or one that says more than it has. */
static inline const unsigned char *psfo_find(const unsigned char *b, size_t n, const char *key, size_t *len, bool *bad)
{
	size_t i, count, keys, data, at, l = strlen(key) + 1;

	*len = 0;
	*bad = true;
	if (n < 20 || memcmp(b, "\0PSF", 4)) return NULL;
	keys = psfo_le32(b + 8);
	data = psfo_le32(b + 12);
	count = psfo_le32(b + 16);
	if (keys > n || data > n || count > (n - 20) / 16) return NULL;
	*bad = false;
	for (i = 0; i < count; i++) {
		const unsigned char *e = b + 20 + 16 * i;

		at = keys + (e[0] | (size_t)e[1] << 8);
		if (at >= n || n - at < l || memcmp(b + at, key, l)) continue;
		*len = psfo_le32(e + 4);
		at = psfo_le32(e + 12);
		if (at <= n - data && *len <= n - data - at) return b + data + at;
		*len = 0;
		*bad = true;
		return NULL;
	}
	return NULL;
}

#endif
