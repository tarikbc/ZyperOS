/* SPDX-License-Identifier: GPL-3.0-only */
/* A signed test file, NAME.zytest: a header of one keyword a line, the
 * signature line, then a shell script that runs as root. Nothing of it is run
 * or shown before zt_parse, zt_verify and zt_script_ok have all passed on the
 * same bytes. */
#ifndef ZYTEST_H
#define ZYTEST_H

#include <stdbool.h>
#include <stddef.h>

#define ZT_HEADER_MAX  (16u << 10)   /* through the signature line */
#define ZT_SCRIPT_MAX  (256u << 10)
#define ZT_LIST_MAX    16            /* handheld and board lines, each */

typedef enum { ZT_TEST, ZT_FIX } zt_kind;

typedef struct {
	zt_kind kind;
	int item;                          /* 1 to 99999 */
	char id[41];                       /* a-z 0-9 and -, 1 to 40 */
	char name[41], says[201];          /* UTF-8, no control characters */
	char handheld[ZT_LIST_MAX][16]; int nhandheld;
	char board[ZT_LIST_MAX][97];    int nboard;
	char vmin[32], vmax[32];
	int ends;                          /* 20270120 */
	int limit;                         /* seconds, 1 to 900 */
	char sha[65]; size_t size;         /* the script's */
	char keyid[17]; unsigned char sig[64];
	size_t body_len;                   /* the signed part */
	size_t header_len;                 /* the script starts here */
} zt_header;

/* today: 20270120, or 0 while the clock is not known to be right */
typedef struct { const char *handheld, *board, *version; int today; } zt_here;

typedef enum { ZT_FITS, ZT_OTHER_HANDHELD, ZT_OLD_ZYPEROS, ZT_NEW_ZYPEROS, ZT_ENDED, ZT_IS_FIX } zt_fit;

/* The header of the file in data (all of it, or at least the header). False
 * leaves h empty and says why in err */
bool zt_parse(const char *data, size_t len, zt_header *h, char *err, size_t errn);
/* The header's signature; data is what h was read from */
bool zt_verify(const char *data, const zt_header *h, const char *keys_dir, char *err, size_t errn);
/* The SHA-256 of data in lowercase hex: a whole file's says which bytes the
 * launcher's list, its page and its run are of */
bool zt_sum(const char *data, size_t len, char hex[65]);
/* data is the whole file: the script has the header's size and SHA-256, and
 * nothing follows it */
bool zt_script_ok(const char *data, size_t len, const zt_header *h);
zt_fit zt_fits(const zt_header *h, const zt_here *here);

/* n bytes of words from outside: UTF-8, no control character (NUL and
 * newline with them) */
bool zt_text_ok(const char *text, size_t n);
/* 1 to max in plain digits, nothing else */
bool zt_number(const char *s, size_t max, size_t *out);

#endif
