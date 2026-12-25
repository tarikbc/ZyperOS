/* SPDX-License-Identifier: GPL-3.0-only */
#include "vkstart.h"

#include <stdio.h>
#include <string.h>

#include "db.h"

static bool row(const char *tag, const char *file, char *key, size_t n)
{
	return tag && file && snprintf(key, n, "novulkan.%s.%s", tag, file) < (int)n;
}

void vkstart_note(const char *tag, const char *file, const char *version)
{
	char key[600];

	if (row(tag, file, key, sizeof key)) db_set_str(db_dev(), key, version);
}

void vkstart_forget(const char *tag, const char *file)
{
	char key[600];

	if (row(tag, file, key, sizeof key)) db_del(db_dev(), key);
}

bool vkstart_failed(const char *tag, const char *file, const char *version)
{
	char key[600], at[64];

	if (!row(tag, file, key, sizeof key)) return false;
	db_get_str(db_dev(), key, at, sizeof at, "");
	if (!at[0]) return false;
	if (!strcmp(at, version)) return true;
	db_del(db_dev(), key);
	return false;
}
