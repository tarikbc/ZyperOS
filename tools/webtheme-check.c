/* SPDX-License-Identifier: GPL-3.0-only */
/* src/webtheme.h: the handheld's accent and corners as the play page's theme.css.
 *
 * The page looks the same with the file and without it when nothing is
 * customised, so the check reads res/web/play/frame.css (the generated token
 * blocks, which make check-design holds to DESIGN.md) and holds the file's
 * values to the ones the page already has, for every property the comment at
 * the top of frame.css says theme.css may set, for the light ground and for
 * the dark one, and for no other: never the color-scheme or a ground, which
 * are the phone's. Then another accent is that accent on both grounds with
 * the ink the launcher's own rule gives it for each, Square makes --corner
 * 0, a buffer too small is refused and webtheme_write leaves a whole file.
 *
 * `webtheme-check --emit PATH` writes a square file with a magenta accent
 * and does nothing else: tools/play-check.py serves it to
 * prove the page and the writer together.
 *
 * Run from the repository root. Links src/look.c and src/webtheme.c, no SDL. */
#include "../src/design.h"
#include "../src/look.h"
#include "../src/theme.h"
#include "../src/webtheme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* Every property frame.css lets theme.css set: the accent's three roles,
 * each also as -rgb, once for the light ground and once for the dark one */
static const char *const ROLES[] = { "accent", "on-accent", "accent-ink" };
#define NROLES ((int)(sizeof ROLES / sizeof ROLES[0]))
/* and the corners, once: 13 declarations in all */
#define NPROPS (NROLES * 2 * 2 + 1)

static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	long n;
	char *b;

	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	b = calloc(1, (size_t)n + 1);
	if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
	fclose(f);
	return b;
}

/* The value of `--name` (or `name`) in the text from `from` on, up to its ;
 * and no further than `to`; into out, true when it is there */
static bool prop_in(const char *from, const char *to, const char *name, char *out, size_t cap)
{
	size_t nl = strlen(name);
	const char *p = from;

	while ((p = strstr(p, name)) && (!to || p < to)) {
		const char *v = p + nl;

		if ((p == from || p[-1] == '\t' || p[-1] == ' ' || p[-1] == '\n') && *v == ':') {
			const char *e = strchr(v, ';');
			size_t n;

			v++;
			while (*v == ' ') v++;
			n = (size_t)(e - v);
			if (!e || n >= cap) return false;
			memcpy(out, v, n);
			out[n] = 0;
			return true;
		}
		p += nl;
	}
	return false;
}

static const char *g_css, *g_light, *g_dark, *g_end;

/* The text of the file's own value for `prop` (without the --) */
static bool file_value(const char *file, const char *prop, char *out, size_t cap)
{
	char key[64];

	snprintf(key, sizeof key, "%s", prop);
	return prop_in(file, NULL, key, out, cap);
}

static void locate(void)
{
	g_css = slurp("res/web/play/frame.css");
	if (!g_css) { printf("FAIL: res/web/play/frame.css is not here (run from the repository root)\n"); exit(1); }
	g_light = strstr(g_css, "/* generated:tokens */");
	g_dark = g_light ? strstr(g_light, "@media (prefers-color-scheme: dark)") : NULL;
	g_end = g_dark ? strstr(g_dark, "/* /generated:tokens */") : NULL;
	if (!g_end) { printf("FAIL: frame.css has no token blocks\n"); exit(1); }
}

/* The file's part for a ground: its :root, or what is inside its
 * prefers-color-scheme: dark block */
static void parts(const char *css, const char **light, const char **dark, const char **end)
{
	*light = css;
	*dark = strstr(css, "@media (prefers-color-scheme: dark)");
	*end = css + strlen(css);
}

/* The accent's roles in the file are what the page's own block has, for
 * each ground */
static void same_as_page(const char *css, bool dark, const char *what)
{
	char want[160], got[160], name[64];
	const char *fl, *fd, *fe;
	int i;

	parts(css, &fl, &fd, &fe);
	if (!fd) { printf("FAIL %s: the file has no dark block\n", what); fails++; return; }
	for (i = 0; i < NROLES * 2; i++) {
		snprintf(name, sizeof name, i % 2 ? "--%s-rgb" : "--%s", ROLES[i / 2]);
		if (!prop_in(dark ? g_dark : g_light, dark ? g_end : g_dark, name, want, sizeof want)) {
			printf("FAIL %s: frame.css has no %s\n", what, name);
			fails++;
			continue;
		}
		if (!prop_in(dark ? fd : fl, dark ? fe : fd, name, got, sizeof got) || strcmp(got, want)) {
			printf("FAIL %s: %s is '%s', the page has '%s'\n", what, name,
			       prop_in(dark ? fd : fl, dark ? fe : fd, name, got, sizeof got) ? got : "(missing)", want);
			fails++;
		}
	}
}

/* Which properties a file sets, counted by its declarations: the listed ones
 * and nothing else, and never the color-scheme, which is the phone's */
static void only_the_list(const char *css)
{
	char name[64];
	int seen = 0, i;
	const char *p = css;

	while ((p = strchr(p, '\n'))) {
		const char *a = ++p;
		const char *c;
		bool known = false;

		if (*a != '\t') continue;
		while (*a == '\t') a++;
		if (*a != '-') continue;            /* ":root {" and "}" inside the block */
		c = strchr(a, ':');
		if (!c || c - a >= (int)sizeof name) { CHECK(!"a declaration with no name"); continue; }
		memcpy(name, a, (size_t)(c - a));
		name[c - a] = 0;
		seen++;
		for (i = 0; i < NROLES * 2 && !known; i++) {
			char want[64];

			snprintf(want, sizeof want, i % 2 ? "--%s-rgb" : "--%s", ROLES[i / 2]);
			known = !strcmp(name, want);
		}
		if (!strcmp(name, "--corner")) known = true;
		if (!known) { printf("FAIL: the file sets %s, which frame.css does not list\n", name); fails++; }
	}
	CHECK(seen == NPROPS);
	CHECK(strstr(css, ":root"));
	CHECK(!strstr(css, "\tcolor-scheme:"));
	CHECK(!strstr(css, "--ground") && !strstr(css, "--text") && !strstr(css, "--surface"));
}

static void defaults_are_the_page(void)
{
	char css[4096], want[160], got[160];

	CHECK(webtheme_css(DS_THEME[DS_LIGHT].accent, false, css, sizeof css) > 0);
	same_as_page(css, false, "Beard");
	same_as_page(css, true, "Salt & Pepper");
	/* the corners are the page's own default, 1 */
	CHECK(prop_in(g_css, NULL, "--corner", want, sizeof want) && !strcmp(want, "1"));
	CHECK(file_value(css, "--corner", got, sizeof got) && !strcmp(got, "1"));
}

static void every_property_and_no_other(void)
{
	char css[4096];

	CHECK(webtheme_css(DS_THEME[DS_LIGHT].accent, false, css, sizeof css) > 0);
	only_the_list(css);
	CHECK(webtheme_css((ds_rgb){ 255, 0, 255 }, true, css, sizeof css) > 0);
	only_the_list(css);
}

static void length_is_returned(void)
{
	char css[4096];
	size_t n = webtheme_css(DS_THEME[DS_LIGHT].accent, false, css, sizeof css);

	CHECK(n > 0 && n == strlen(css));
}

/* Another accent: the accent itself on both grounds, and its ink for each
 * ground as the launcher's own rule makes it (src/look.c), so it reads on
 * Beard's ground and on Salt & Pepper's */
static void a_custom_accent_on_both_grounds(void)
{
	char base[4096], css[4096], got[160], want[160];
	const char *fl, *fd, *fe;
	ds_rgb magenta = { 255, 0, 255 };
	int ix;

	CHECK(webtheme_css(DS_THEME[DS_LIGHT].accent, false, base, sizeof base) > 0);
	CHECK(webtheme_css(magenta, false, css, sizeof css) > 0);
	CHECK(strcmp(base, css) != 0);
	parts(css, &fl, &fd, &fe);
	CHECK(fd != NULL);
	if (!fd) return;
	for (ix = 0; ix < DS_THEMES; ix++) {
		ds_theme t;
		const char *from = ix == DS_DARK ? fd : fl, *to = ix == DS_DARK ? fe : fd;

		look_theme(ix, DS_THEME[ix].ground, magenta, &t);
		CHECK(prop_in(from, to, "--accent", got, sizeof got) && !strcmp(got, "#ff00ff"));
		CHECK(prop_in(from, to, "--accent-rgb", got, sizeof got) && !strcmp(got, "255, 0, 255"));
		snprintf(want, sizeof want, "#%02x%02x%02x", t.accent_ink.r, t.accent_ink.g, t.accent_ink.b);
		CHECK(prop_in(from, to, "--accent-ink", got, sizeof got) && !strcmp(got, want));
		snprintf(want, sizeof want, "#%02x%02x%02x", t.on_accent.r, t.on_accent.g, t.on_accent.b);
		CHECK(prop_in(from, to, "--on-accent", got, sizeof got) && !strcmp(got, want));
		/* the ink is read on its ground, and the text on the accent */
		CHECK(look_ratio(t.accent_ink, DS_THEME[ix].ground) >= 3.0f);
		CHECK(look_ratio(t.on_accent, t.accent) >= 3.0f);
	}
}

static void square_corners(void)
{
	char css[4096], got[160];

	CHECK(webtheme_css(DS_THEME[DS_LIGHT].accent, true, css, sizeof css) > 0);
	CHECK(file_value(css, "--corner", got, sizeof got) && !strcmp(got, "0"));
	CHECK(webtheme_css(DS_THEME[DS_LIGHT].accent, false, css, sizeof css) > 0);
	CHECK(file_value(css, "--corner", got, sizeof got) && !strcmp(got, "1"));
}

static void a_small_buffer_is_refused(void)
{
	char css[4096], small[4096];
	ds_rgb a = DS_THEME[DS_LIGHT].accent;
	size_t n = webtheme_css(a, false, css, sizeof css), c;

	memset(small, 'x', sizeof small);
	CHECK(webtheme_css(a, false, small, 10) == 0);
	CHECK(webtheme_css(a, false, small, 0) == 0);
	CHECK(webtheme_css(a, false, NULL, 0) == 0);
	/* one byte short of the file and its NUL, and exactly enough */
	CHECK(webtheme_css(a, false, small, n) == 0);
	c = webtheme_css(a, false, small, n + 1);
	CHECK(c == n && small[n] == 0);
}

static void write_leaves_a_whole_file(void)
{
	char dir[] = "/tmp/webtheme-check-XXXXXX", path[256], tmp[300], css[4096];
	ds_rgb a = DS_THEME[DS_LIGHT].accent, magenta = { 255, 0, 255 };
	char *got;

	if (!mkdtemp(dir)) { CHECK(!"mkdtemp"); return; }
	snprintf(path, sizeof path, "%s/theme.css", dir);
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	CHECK(webtheme_write(path, a, false));
	got = slurp(path);
	CHECK(got && webtheme_css(a, false, css, sizeof css) > 0 && !strcmp(got, css));
	free(got);
	/* a second write replaces it whole, and no temporary is left */
	CHECK(webtheme_write(path, magenta, true));
	got = slurp(path);
	CHECK(got && webtheme_css(magenta, true, css, sizeof css) > 0 && !strcmp(got, css));
	free(got);
	CHECK(access(tmp, F_OK) != 0);
	/* a folder that is not there is a failure, not a crash */
	snprintf(tmp, sizeof tmp, "%s/none/theme.css", dir);
	CHECK(!webtheme_write(tmp, a, false));
	unlink(path);
	rmdir(dir);
}

int main(int argc, char **argv)
{
	/* --emit PATH: the writer's own file for a magenta accent and Square
	 * corners, which check-play serves to the page */
	if (argc == 3 && !strcmp(argv[1], "--emit"))
		return webtheme_write(argv[2], (ds_rgb){ 255, 0, 255 }, true) ? 0 : 1;
	locate();
	defaults_are_the_page();
	every_property_and_no_other();
	length_is_returned();
	a_custom_accent_on_both_grounds();
	square_corners();
	a_small_buffer_is_refused();
	write_leaves_a_whole_file();
	if (fails) {
		printf("webtheme: %d check(s) failed\n", fails);
		return 1;
	}
	printf("webtheme: ok\n");
	return 0;
}
