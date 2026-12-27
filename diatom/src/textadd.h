/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/textadd.h, which is where it is changed: Diatom
 * builds from its own folder alone. Copy it back here whole;
 * tools/check-copies.py compares. */
/* src/textadd.h: text added to what a buffer already holds, in the launcher
 * and in Diatom. tools/textadd-check.py holds both to it. */
#ifndef ZYPEROS_TEXTADD_H
#define ZYPEROS_TEXTADD_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Adds printf text at *at in out[cap] and moves *at to its end. A text that
 * does not fit is cut, ended by a 0, and the answer is false: *at then stays
 * at cap - 1, where the next call writes no more than that 0. */
static inline bool text_addf(char *out, size_t cap, size_t *at, const char *fmt, ...)
	__attribute__((format(printf, 4, 5)));

static inline bool text_addf(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
	va_list ap;
	int n;

	if (*at >= cap) return false;
	va_start(ap, fmt);
	n = vsnprintf(out + *at, cap - *at, fmt, ap);
	va_end(ap);
	if (n < 0) {
		out[*at] = '\0';
		return false;
	}
	if ((size_t)n >= cap - *at) {
		*at = cap - 1;
		return false;
	}
	*at += (size_t)n;
	return true;
}

#endif
