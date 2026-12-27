/* SPDX-License-Identifier: GPL-3.0-only */
/* tools/textadd-check.c: text_addf (src/textadd.h) stays inside its buffer,
 * run under the address sanitizer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/textadd.h"

static int failed;

#define CHECK(x) do { \
		if (!(x)) { fprintf(stderr, "textadd-check: line %d: %s\n", __LINE__, #x); failed = 1; } \
	} while (0)

int main(void)
{
	char *b = malloc(8);                /* on the heap, so a byte past it is seen */
	size_t at = 0;

	if (!b) return 1;
	CHECK(text_addf(b, 8, &at, "%s", "abc") && at == 3 && !strcmp(b, "abc"));
	CHECK(text_addf(b, 8, &at, "%d", 45) && at == 5 && !strcmp(b, "abc45"));
	/* two characters of room left: exactly them */
	CHECK(text_addf(b, 8, &at, "%s", "de") && at == 7 && !strcmp(b, "abc45de"));
	/* full: nothing more, and the position stays */
	CHECK(!text_addf(b, 8, &at, "%s", "f") && at == 7 && !strcmp(b, "abc45de"));
	CHECK(text_addf(b, 8, &at, "%s", "") && at == 7);

	/* a text far longer than the buffer: cut, ended, the position under the size */
	at = 0;
	CHECK(!text_addf(b, 8, &at, "%s", "0123456789012345678901234567890") && at == 7 && !strcmp(b, "0123456"));
	/* and the calls after it write nowhere else */
	for (int i = 0; i < 100; i++) CHECK(!text_addf(b, 8, &at, "%s", "more") && at == 7);
	CHECK(!strcmp(b, "0123456"));

	/* a buffer of one byte holds its end alone */
	at = 0;
	CHECK(!text_addf(b, 1, &at, "%s", "x") && at == 0 && b[0] == '\0');
	/* a buffer of none is not touched */
	at = 0;
	b[0] = 'k';
	CHECK(!text_addf(b, 0, &at, "%s", "x") && at == 0 && b[0] == 'k');
	/* a position at or past the size writes nothing */
	at = 8;
	CHECK(!text_addf(b, 8, &at, "%s", "x") && at == 8 && b[0] == 'k');

	free(b);
	if (!failed) printf("textadd-check: ok\n");
	return failed;
}
