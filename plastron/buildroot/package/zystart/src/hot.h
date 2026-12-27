/* SPDX-License-Identifier: GPL-3.0-only
 * Which parts of which files the start's home needs, in the order in which it
 * needs them: an empty table here, filled in the finished program as the
 * image is packed (scripts/start-hot.py), when the files that it names are
 * there. Left empty, the start reads each part when it comes to it. */
#ifndef ZYSTART_HOT_H
#define ZYSTART_HOT_H
#include <stdint.h>

#define HOT_BLOCK 262144        /* squashfs's own: two readers never unpack the same one */
#define HOT_FILES 40
#define HOT_RUNS 120
struct hot {
	char magic[8];
	uint16_t runs;          /* how many of run[] */
	uint16_t first;         /* of those, the launcher's own; then the graphics' */
	uint32_t spare;
	char file[HOT_FILES][72];
	struct { uint8_t file, blocks; uint16_t at; } run[HOT_RUNS];
};
static const volatile struct hot hot = { .magic = { 'Z', 'Y', 'H', 'O', 'T', '1', 0, 0 } };
#endif
