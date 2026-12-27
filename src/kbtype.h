/* SPDX-License-Identifier: GPL-3.0-only */
/* src/kbtype.h: the text a keyboard plugged into the handheld types while the
 * on-screen keyboard is open (platform.h's plat_text), kept until
 * src/keyboard.c takes it.
 *
 * Printable ASCII alone, what the on-screen keyboard's own keys type: the
 * field holds bytes and Backspace takes one off, so a character of two or
 * more bytes would be cut in half by it. Every byte of such a character is
 * 0x80 or over, so it is dropped whole, and nothing of it is left behind. */
#ifndef ZYPEROS_KBTYPE_H
#define ZYPEROS_KBTYPE_H

#include <stddef.h>
#include <string.h>

/* Adds text's printable ASCII (it is UTF-8) to q, which holds *n of cap - 1,
 * as long as it fits; q stays ended by a 0. The count added. */
static inline int kbtype_add(char *q, int cap, int *n, const char *text)
{
	const unsigned char *p;
	int added = 0;

	if (!q || cap < 1 || !n || *n < 0 || *n > cap - 1 || !text) return 0;
	for (p = (const unsigned char *)text; *p; p++) {
		if (*p < 0x20 || *p > 0x7e) continue;
		if (*n >= cap - 1) break;
		q[(*n)++] = (char)*p;
		added++;
	}
	q[*n] = '\0';
	return added;
}

/* Writes zeros over n bytes of p in a way the compiler keeps: the text can
 * be a password, and no copy of it outlives its use (src/keyboard.c's
 * kb_clear, the same way). */
static inline void kbtype_wipe(void *p, size_t n)
{
	volatile unsigned char *v = (volatile unsigned char *)p;

	while (p && n--) *v++ = 0;
}

/* Moves the oldest of q's text into out, as much as out's cap - 1 holds,
 * ended by a 0, and keeps the rest in q for the next take. The count moved. */
static inline int kbtype_take(char *q, int *n, char *out, int cap)
{
	int k;

	if (!out || cap < 1) return 0;
	out[0] = '\0';
	if (!q || !n || *n <= 0) return 0;
	k = *n < cap - 1 ? *n : cap - 1;
	memcpy(out, q, (size_t)k);
	out[k] = '\0';
	memmove(q, q + k, (size_t)(*n - k) + 1);
	*n -= k;
	kbtype_wipe(q + *n + 1, (size_t)k);   /* the moved text's old place */
	return k;
}

#endif
