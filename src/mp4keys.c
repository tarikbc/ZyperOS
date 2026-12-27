/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4keys.h. */
#include "mp4keys.h"

#include <stdio.h>
#include <string.h>

/* A pass's keys: far more than were ever written (four), and a pass that
 * fills it is followed by another */
#define PASS 32

typedef struct {
	char key[PASS][96];
	int  n;
} found;

static bool note(const char *key, const char *value, void *ctx)
{
	found *f = ctx;

	(void)value;
	if (strlen(key) >= sizeof f->key[0]) return true;
	snprintf(f->key[f->n++], sizeof f->key[0], "%s", key);
	return f->n < PASS;
}

int mp4keys_migrate(db *dev)
{
	static found f;
	char to[sizeof f.key[0] + sizeof MP4KEYS_NEW];
	int i, moved = 0, gone;

	if (!dev) return 0;
	/* The keys first, then the moves: no write while the walk is open */
	do {
		f.n = 0;
		gone = 0;
		db_each_prefix(dev, MP4KEYS_OLD, note, &f);
		for (i = 0; i < f.n; i++) {
			snprintf(to, sizeof to, MP4KEYS_NEW "%s", f.key[i] + strlen(MP4KEYS_OLD));
			if (db_has(dev, to)) gone += db_del(dev, f.key[i]);
			else if (db_key_move(dev, f.key[i], to)) gone++, moved++;
		}
	} while (f.n == PASS && gone > 0);
	return moved;
}

/* A setting keyed by MP4's old tag: the tag its whole second part, the key
 * going on after it with a dot or a tab (fav.<tag>\t<file>) or ending there */
static bool old_tag_key(const char *key)
{
	const char *t = strchr(key, '.');
	size_t n = strlen(MP4_TAG_OLD);

	if (!t || strncmp(t + 1, MP4_TAG_OLD, n)) return false;
	return t[1 + n] == '\0' || t[1 + n] == '.' || t[1 + n] == '\t';
}

static bool note_tag(const char *key, const char *value, void *ctx)
{
	found *f = ctx;

	(void)value;
	if (!old_tag_key(key) || strlen(key) >= sizeof f->key[0]) return true;
	snprintf(f->key[f->n++], sizeof f->key[0], "%s", key);
	return f->n < PASS;
}

int mp4keys_tag_migrate(db *d)
{
	static found f;
	char to[sizeof f.key[0] + sizeof MP4_TAG];
	int i, moved = 0, gone;

	if (!d) return 0;
	/* Of the keys in memory first, at a start: a card with none, nearly
	 * every one */
	if (db_in_memory(d) && !db_any_glob(d, "*." MP4_TAG_OLD "*")) return 0;
	do {
		f.n = 0;
		gone = 0;
		db_each_second(d, MP4_TAG_OLD, note_tag, &f);
		for (i = 0; i < f.n; i++) {
			const char *t = strchr(f.key[i], '.') + 1;

			snprintf(to, sizeof to, "%.*s" MP4_TAG "%s", (int)(t - f.key[i]), f.key[i],
			         t + strlen(MP4_TAG_OLD));
			if (db_has(d, to)) gone += db_del(d, f.key[i]);
			else if (db_key_move(d, f.key[i], to)) gone++, moved++;
		}
	} while (f.n == PASS && gone > 0);
	return moved;
}

bool mp4keys_last_migrate(const char *path)
{
	char buf[4096], tmp[1024];
	size_t n, old = strlen(MP4_TAG_OLD);
	FILE *f;
	bool ok;

	if (!path || !(f = fopen(path, "rb"))) return false;
	n = fread(buf, 1, sizeof buf - 1, f);
	ok = !ferror(f) && feof(f);
	fclose(f);
	buf[n] = '\0';
	if (!ok || strncmp(buf, MP4_TAG_OLD, old) || (buf[old] != '\n' && buf[old] != '\0')) return false;
	if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp || !(f = fopen(tmp, "wb"))) return false;
	ok = fputs(MP4_TAG, f) >= 0 && fwrite(buf + old, 1, n - old, f) == n - old;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path)) {
		remove(tmp);
		return false;
	}
	return true;
}
