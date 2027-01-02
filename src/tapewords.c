/* SPDX-License-Identifier: GPL-3.0-only */
/* See tapewords.h */
#include "tapewords.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "i18n.h"
#include "safemove.h"
#include "ui.h"

/* A size its capitals are about 23 rows at: 28 on a picture of 480 rows and
 * 14 on one of 240 are both near it */
#define PT 32

typedef struct { FILE *f; bool ok; } out;

static void put(out *o, const void *p, size_t n) { if (o->ok && fwrite(p, 1, n, o->f) != n) o->ok = false; }
static void put8(out *o, unsigned v) { const uint8_t b = (uint8_t)v; put(o, &b, 1); }
static void put16(out *o, unsigned v) { put8(o, v & 255); put8(o, v >> 8 & 255); }

/* One line's alpha */
static void line(out *o, TTF_Font *f, const char *s)
{
	SDL_Surface *raw = ui_text_surface(f, s, (SDL_Color){ 255, 255, 255, 255 });
	SDL_Surface *a = raw ? SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
	int x, y, cap = ui_cap_height(f), top = TTF_FontAscent(f) - cap + ui_text_overhang(f, s);

	SDL_FreeSurface(raw);
	if (!a) {
		o->ok = false;
		return;
	}
	if (top < 0) top = 0;
	put16(o, (unsigned)a->w);
	put16(o, (unsigned)a->h);
	put16(o, (unsigned)top);
	put16(o, (unsigned)cap);
	for (y = 0; y < a->h; y++)
		for (x = 0; x < a->w; x++)
			put8(o, ((const uint32_t *)(const void *)((const uint8_t *)a->pixels + y * a->pitch))[x] >> 24);
	SDL_FreeSurface(a);
}

/* `key` as Diatom writes it, `said` in the language; both of one or two lines */
static void entry(out *o, TTF_Font *f, bool plain, const char *key, const char *said)
{
	const char *nl = strchr(said, '\n');
	char first[128];

	put8(o, plain);
	put8(o, (unsigned)strlen(key));
	put(o, key, strlen(key));
	put8(o, nl ? 2 : 1);
	snprintf(first, sizeof first, "%.*s", nl ? (int)(nl - said) : (int)strlen(said), said);
	line(o, f, first);
	if (nl) line(o, f, nl + 1);
}

bool tapewords_write(const char *path)
{
	static const str_id SAID[] = {
		S_TAPE_LOADED, S_TAPE_RESET, S_TAPE_HOLD_BACK, S_TAPE_GO_BACK,
		S_TAPE_BEFORE_LOAD, S_TAPE_BEFORE_RESET, S_TAPE_YOUR_SAVE, S_TAPE_YOUR_MARK,
		S_TAPE_PRESS_ANY, S_TAPE_LAST_TIME, S_TAPE_SKIPS,
		S_TAPE_NO_MARK, S_TAPE_NO_MARK_GAME, S_TAPE_MARK_SET, S_TAPE_NOT_LINKED, S_TAPE_SAVED_SINCE, S_TAPE_RETRY_FAILED,
		S_TAPE_NO_MORE, S_TAPE_START, S_TAPE_LET_GO, S_TAPE_REWIND_UNDONE,
		S_TAPE_LOAD_UNDONE, S_TAPE_RESET_UNDONE, S_TAPE_TRY, S_TAPE_LAST_TRY,
		S_TAPE_SAVING, S_TAPE_CLIP_SAVED, S_TAPE_CLIP_FAILED, S_TAPE_NO_CLIP,
		S_TAPE_NO_CLIP_CHEATS, S_TAPE_NO_CLIP_GAME, S_TAPE_ONE_AT, S_TAPE_NO_MORE_CLIPS, S_TAPE_SET_START,
		S_TAPE_SET_END, S_TAPE_TOO_SHORT, S_TAPE_SAVING_VIDEO,
		S_TAPE_B_CANCELS, S_TAPE_VIDEO_SAVED, S_TAPE_VIDEO_FAILED, S_TAPE_NO_VIDEO,
		S_TAPE_PRACTICE, S_TAPE_MENU_BACK
	};
	/* Words the launcher has for it elsewhere too, in the recorder's capitals
	 * in Diatom */
	static const struct { const char *key; str_id said; } TOO[] = { { "SAVE A CLIP", S_SPEED_G_CLIP } };
	/* With VHS Effect off a recorder's marks are words, and the numbers and
	 * keys beside them are drawn too */
	static const struct { const char *key; str_id said; } PLAIN[] = {
		{ "REW <<", S_HOTKEYS_REWIND }, { "FF >>", S_HOTKEYS_FFWD }, { "SLOW >", S_SPEED_G_SLOW }
	};
	static const char ONE[] = "0123456789:.-/+ABCDEFGHIJKLMNOPQRSTUVWXYZ";
	const int n = (int)(sizeof SAID / sizeof *SAID + sizeof TOO / sizeof *TOO + sizeof PLAIN / sizeof *PLAIN + sizeof ONE - 1 + 1);
	TTF_Font *f = ui_face_at(PT, true);
	char tmp[256];
	out o;
	size_t i;

	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	if (!f || !(o.f = fopen(tmp, "wb"))) return false;
	o.ok = true;
	put(&o, "DTTW", 4);
	put16(&o, 1);
	put16(&o, (unsigned)n);
	for (i = 0; i < sizeof SAID / sizeof *SAID; i++) entry(&o, f, false, T_en(SAID[i]), T(SAID[i]));
	for (i = 0; i < sizeof TOO / sizeof *TOO; i++) entry(&o, f, false, TOO[i].key, T(TOO[i].said));
	for (i = 0; i < sizeof PLAIN / sizeof *PLAIN; i++) entry(&o, f, true, PLAIN[i].key, T(PLAIN[i].said));
	for (i = 0; ONE[i]; i++) entry(&o, f, true, (char[]){ ONE[i], 0 }, (char[]){ ONE[i], 0 });
	entry(&o, f, true, "|", " \xc2\xb7 ");
	if (fclose(o.f)) o.ok = false;
	if (!o.ok || safe_rename(tmp, path)) {
		unlink(tmp);
		return false;
	}
	return true;
}

void tapewords_run_keys(char *keys, size_t n)
{
	static char path[64];
	static int  has = -1;          /* the language the file is in */
	const size_t at = strlen(keys);

	if (i18n_lang() == LANG_EN) return;
	if (!path[0]) snprintf(path, sizeof path, "/tmp/zyperos-tape-%d.dttw", (int)getpid());
	if (has != (int)i18n_lang()) {
		has = -1;
		if (!tapewords_write(path)) {
			fprintf(stderr, "tapewords: %s was not written, so the words over a game are English\n", path);
			return;
		}
		has = (int)i18n_lang();
	}
	if (at + strlen(path) + 12 <= n) snprintf(keys + at, n - at, "%stapewords=%s", at ? "\t" : "", path);
}
