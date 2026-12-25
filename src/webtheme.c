/* SPDX-License-Identifier: GPL-3.0-only */
/* The play page's theme.css. See src/webtheme.h. */
#include "webtheme.h"
#include "look.h"

#include <stdarg.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

/* Appends printf text at *at, false when it would not fit in cap */
static bool put(char *out, size_t cap, size_t *at, const char *fmt, ...) __attribute__((format(printf, 4, 5)));

static bool put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(out + *at, cap - *at, fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= cap - *at) return false;
	*at += (size_t)n;
	return true;
}

size_t webtheme_css(ds_rgb accent, bool square, char *out, size_t cap)
{
	ds_theme on[DS_THEMES];
	size_t at = 0;
	int ix;

	if (!out || !cap) return 0;
	/* The accent on each of the page's own grounds, Beard's and Salt &
	 * Pepper's: the accent itself, the text on it, and the accent's ink,
	 * which is the accent where it reads on that ground and a darker or
	 * lighter one where it does not (src/look.c, the launcher's own rule) */
	for (ix = 0; ix < DS_THEMES; ix++) look_theme(ix, DS_THEME[ix].ground, accent, &on[ix]);
	if (!put(out, cap, &at,
	         "/* SPDX-License-Identifier: GPL-3.0-only */\n"
	         "/* The handheld's accent and corners (src/webtheme.c), written by the\n"
	         " * launcher whenever they change: the properties res/web/play/frame.css says\n"
	         " * this may set. Light or dark is the phone's own, never set here. */\n"))
		return 0;
	for (ix = 0; ix < DS_THEMES; ix++) {
		const char *tab = ix == DS_DARK ? "\t\t" : "\t";
		const struct { const char *name; ds_rgb c; } role[] = {
			{ "accent", on[ix].accent }, { "on-accent", on[ix].on_accent }, { "accent-ink", on[ix].accent_ink },
		};
		size_t i;

		if (!put(out, cap, &at, ix == DS_DARK ? "@media (prefers-color-scheme: dark) {\n\t:root {\n" : ":root {\n"))
			return 0;
		for (i = 0; i < sizeof role / sizeof role[0]; i++) {
			ds_rgb c = role[i].c;

			if (!put(out, cap, &at, "%s--%s: #%02x%02x%02x;\n%s--%s-rgb: %d, %d, %d;\n",
			         tab, role[i].name, c.r, c.g, c.b, tab, role[i].name, c.r, c.g, c.b))
				return 0;
		}
		if (ix == DS_LIGHT && !put(out, cap, &at, "\t--corner: %d;\n", square ? 0 : 1)) return 0;
		if (!put(out, cap, &at, ix == DS_DARK ? "\t}\n}\n" : "}\n")) return 0;
	}
	return at;
}

bool webtheme_write(const char *path, ds_rgb accent, bool square)
{
	char css[2048], tmp[1024];
	size_t len = webtheme_css(accent, square, css, sizeof css);
	bool ok;
	int fd;

	if (!path || !len) return false;
	if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return false;
	/* As src/themefile.c: the temporary is ours alone (a link left at its
	 * name in /tmp must not be written through), then renamed over the file,
	 * and p2d reads the old one whole or the new one whole */
	unlink(tmp);
	fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
	if (fd < 0) return false;
	ok = write(fd, css, len) == (ssize_t)len;
	if (close(fd) != 0) ok = false;
	if (ok && rename(tmp, path) != 0) ok = false;
	if (!ok) unlink(tmp);
	return ok;
}
