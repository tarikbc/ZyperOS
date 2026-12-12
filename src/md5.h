/* SPDX-License-Identifier: GPL-3.0-only */
/* MD5, for naming a known dump of a file (src/biosfile.h). Not a defence
 * against anyone: it says a file is, byte for byte, the one a list names. */
#ifndef ZYPEROS_MD5_H
#define ZYPEROS_MD5_H

#include <stddef.h>

/* The lowercase hex MD5 of `n` bytes, written to `out` (33 bytes) */
void md5_hex_of(const void *data, size_t n, char *out);

#endif
